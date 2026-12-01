/***************************************************************
	车体运动控制 + 闭环里程计模块 (z_car.c)

	保留: 通信(总线/蓝牙/USART)、驱动电机(四轮总线步进马达)、部分传感器
	删除: 舵机 / 体感遥控(本工程无独立代码) / PS2手柄遥控 / 动作组 / W25Q64

	$XXX! 命令(见 parse_cmd): 预设路径FSM + 记账式避障
	里程为闭环/PRAD真实读回: ODO行, path=总路径, net=前向净位移
	标定: ODO_NM_PER_POS=15715 (nm/位置单位) -> 显示值=真实mm

	[新增 2026-11-16] 预设路径 FSM(全部经 USART1 串口调试器预演,不碰蓝牙/USART3):
		$P,<mode>,<dist>,<wait>!  追加一段路径(mode 1..6 同 car_mode, wait 0/1)
		   dist: mode1前进=真实mm(自动补偿), mode5/6转向=角度度(自动补偿), 其余=轮行程mm
		$PL! 列出路径  $PC! 清空  $PS! 启动(自动清零里程)  $PG! 节点继续  $PX! 中止
		到点上报 ARRIVED,<段号>,<里程mm>,<wait>; wait=1 时发 WAIT_GO 等 $PG!
		ODO 帧末尾追加 |m:<car_mode> 供前端识别方向/转向/平移

	[新增 2026-11-19] 记账式超声波避障(演示版, $AVA!开 / $AVX!关 / $AVD!查):
		路径行驶中每150ms测距, <100mm急停 -> 转B侧(抵消侧)扫描 -> 空则横移B,不空扫A横移
		横移200mm后记账 av_offset, 退出时补偿 path_seg_start 续跑原路径
		到节点若 av_offset!=0, 先反向横移归零, 完成后才上报 ARRIVED
***************************************************************/
#include "z_car.h"
#include "z_global.h"
#include "z_type.h"		//u8/u16/u32 类型定义
#include "z_usart.h"	//zx_uart_send_str / uart3_send_str / uart1_send_str
#include "z_timer.h"	//millis
#include "z_delay.h"	//tb_delay_us
#include "z_sensor.h"	//get_adc_csb_middle 超声波测距(cm)
#include <stdio.h>
#include <string.h>


#define MOVE_SPEED        800    //默认移动速度(0~1000)
/* ---- 缓启动(2026-11-21) ----
   起步即给RAMP_START(定义在z_global.h),跳过低速异响区,再按步逼近target。
   停车不受影响(CAR_STOP立即归零),保证节点到位精准。*/
#define RAMP_STEP_MS      30     //缓启动步进周期(ms)
#define RAMP_STEP_SPD     100    //每步速度增量(300->800约150ms到全速)
static u32 ramp_t0 = 0;          //缓启动上次步进时刻
/* ---- 006停车延迟(2026-11-21): 停车时006比其他三轮晚停STOP006_MS ---- */
#define STOP006_MS        50     //006停车延迟时长(ms) ★改这个数字即可调整
static u8  stop006_pending = 0;  //1=停车延迟进行中,待补发006停止
static u32 stop006_t0 = 0;       //停车延迟起点
static int last006_dir = 0;      //停车前006方向(+1正/-1反/0未运动过)
#define MOTOR_ID_BASE     6      //四轮总线ID:6左前 7右前 8左后 9右后
#define WHEEL_NUM         4
#define ODO_NM_PER_POS    15715  //闭环标定(2026-11-03实测):直行3180mm对应net=202349u -> 0.015715mm/u=15715nm/u;显示值=真实mm
#define ODO_SAMPLE_MS     40     //里程采样周期(节流:每40ms启动一次四轮PRAD轮询;原200ms,降采样量化误差)
#define ODO_POLL_WAIT     8      //非阻塞轮询:每轮PRAD回包等待ms(原18ms;115200下回包约1ms,8ms留响应裕量)
#define ODO_REPORT_MS     200    //里程自动上报周期(200ms=5Hz,串口预演用;原500ms)

static int odo_last_pos[WHEEL_NUM] = {0,0,0,0}; //上帧四轮原始位置(位置单位)
static u8  odo_have_last = 0;                   //是否已建立基准(首帧只记录不累加)
static int odo_dist[WHEEL_NUM] = {0,0,0,0};     //各轮归一化累计位移(带符号:前进为正)
static int odo_path_sum = 0;                    //四轮|位移|累加(总路径长度 = odo_path_sum/4)
static int odo_net = 0;                         //前向净位移估计 = 四轮均值
//非阻塞里程轮询状态机
static int  odo_poll_idx   = -1;   //-1=空闲; 0..3=正在等第i轮回包
static u32  odo_poll_t     = 0;
static int  odo_poll_pos[WHEEL_NUM];
static u8   odo_poll_valid[WHEEL_NUM];
static u8   car_apply_pending = 0; //轮询中收到的运动指令,待轮询结束补发(防污染PRAD回包)

/* ---- 运动换挡暂停(防止惯性干扰 2026-11-19) ----
   方向改变时先停车静止500ms消惯性, 非阻塞等待后再下发新运动。
   仅作用于自主运动(路径FSM/避障), 手动按键保持即时响应。*/
#define SHIFT_PAUSE_MS  500
static u8  shift_pending = 0;
static u8  shift_target  = CAR_MODE_STOP;
static int shift_speed   = 0;
static u8  last_dir      = CAR_MODE_STOP;   //上一次实际下发的运动方向
static u32 shift_t0      = 0;
static int av_act_start  = 0;   //避障动作起点(2026-11-19前移:供shift_loop在起转瞬间重记)

/* ---- 蓝牙链路检测(软件握手心跳 2026-11-21) ----
   ESP32连上i6328a后每1s经USART3发$LINK!, 本模块据此在XCOM打印连接/掉线。
   纯检测, 不参与运动/路径/避障, 不影响任何现有功能。*/
#define BT_LINK_TIMEOUT_MS  3000   //超过此时间没收到心跳判掉线
static u8  bt_linked = 0;          //0=未连接/掉线 1=已连接
static u32 bt_last_hb = 0;         //最近一次收到$LINK!的millis

/* ---- 蓝牙双向通信(连通测试 2026-11-21): ESP32收得到STM32的协议帧 ---- */
/* 蓝牙发送: 仅发USART3(蓝牙),不镜像XCOM; 未连接或里程轮询中丢弃(协议帧都在停车时发) */
static void bt_send(u8 *str) {
	if(!bt_linked || prad_polling) return;
	uart3_send_str(str);
}
/* 【修复 11-23】遥测上行(ODO专用): PRAD轮询窗口内不占总线,先缓存;轮询间隙补发。
   原因: ODO|帧虽电机不认,但与PRAD回包同走USART3,轮询中插入会抢总线/污染回包缓冲。
   策略: 轮询中只存最新一帧到缓存,不发送; bt_telemetry_flush()在非轮询期补发。*/
static char bt_tele_buf[160];       //遥测缓存(只保留最新一帧)
static u8  bt_tele_pending = 0;     //1=有待补发的遥测帧
static void bt_send_telemetry(u8 *str) {
	if(!bt_linked) return;
	if(prad_polling) {                         //轮询中:只缓存,不发总线
		strcpy(bt_tele_buf, (const char *)str);
		bt_tele_pending = 1;
		return;
	}
	uart3_send_str(str);                       //非轮询:直接发
}
/* 轮询间隙补发缓存的遥测帧,由主循环odo_loop每圈调用 */
static void bt_telemetry_flush(void) {
	if(!bt_tele_pending) return;
	bt_tele_pending = 0;
	uart3_send_str((u8 *)bt_tele_buf);
}
/* 收到指令的ACK回执: ACK,<tag>,OK/FAIL */
static void bt_ack(const char *tag, u8 ok) {
	char b[32];
	sprintf(b, "ACK,%s,%s\r\n", tag, ok ? "OK" : "FAIL");
	bt_send((u8 *)b);
}
/* 双发: XCOM(调试) + 蓝牙(ESP32); 只用于协议帧,高频ODO帧仍走uart1_send_str */
#define REPORT(s)  do{ uart1_send_str((u8 *)(s)); bt_send((u8 *)(s)); }while(0)

//按当前模式+当前速度合成四轮指令并下发
//car_run内部已对右轮取反,故这里传参=四轮物理方向(正=向前转)
static void car_apply(void) {
	int s = car_cur;
	if(car_mode == CAR_MODE_STOP) {        //停车:其它三轮立即停,006延迟STOP006_MS
		if(last006_dir == 0) { car_run(0,0,0,0); return; }  //从未运动,直接全停
		sprintf((char *)cmd_return, "{#006P%04dT0000!#007P1500T0000!#008P1500T0000!#009P1500T0000!}",
		        1500 + last006_dir * RAMP_START);
		zx_uart_send_str(cmd_return);
		stop006_t0 = millis(); stop006_pending = 1;
		return;
	}
	if(s != 0)                              //记录006方向(与car_apply符号一致,供停车延迟用)
		last006_dir = (car_mode==CAR_MODE_FWD || car_mode==CAR_MODE_RIGHT || car_mode==CAR_MODE_TR) ? 1 : -1;
	switch(car_mode) {
		case CAR_MODE_FWD:   car_run( s,  s,  s,  s); break;
		case CAR_MODE_BWD:   car_run(-s, -s, -s, -s); break;
		case CAR_MODE_LEFT:  car_run(-s,  s,  s, -s); break; //2026-11-17实测对调:原右移参数实际为左移
		case CAR_MODE_RIGHT: car_run( s, -s, -s,  s); break; //对调后 m=3=左移 m=4=右移(与代码定义一致)
		case CAR_MODE_TL:    car_run(-s,  s, -s,  s); break; //转向方向如相反,同样交换符号
		case CAR_MODE_TR:    car_run( s, -s,  s, -s); break;
		default:             car_run( 0,  0,  0,  0); break;
	}
}

//设置指定模式+速度并立即下发(换挡暂停的统一出口)
static void motion_apply(u8 mode, int speed) {
	switch(mode) {
		case CAR_MODE_FWD:   CAR_FORWARD(speed);  break;
		case CAR_MODE_BWD:   CAR_BACKWARD(speed); break;
		case CAR_MODE_LEFT:  CAR_LEFT(speed);     break;
		case CAR_MODE_RIGHT: CAR_RIGHT(speed);    break;
		case CAR_MODE_TL:    CAR_TURN_L(speed);   break;
		case CAR_MODE_TR:    CAR_TURN_R(speed);   break;
		default:             CAR_STOP();          break;
	}
	stop006_pending = 0;                   //新指令:取消未完成的006停车延迟
	ramp_t0 = millis();                    //新运动:缓启动步进计时归零
	if(prad_polling) car_apply_pending = 1;
	else car_apply();
}

//请求一个运动状态: 方向改变时先停车并挂起500ms消惯性(非阻塞), 否则立即执行
static void motion_request(u8 mode, int speed) {
	if(mode == CAR_MODE_STOP || speed == 0) {   //停车:立即执行,取消挂起,不改last_dir
		shift_pending = 0;
		motion_apply(CAR_MODE_STOP, 0);
		return;
	}
	if(shift_pending) {                          //已有挂起:以最新请求为目标(后者覆盖)
		shift_target = mode; shift_speed = speed;
		return;
	}
	if(car_cur != 0) motion_apply(CAR_MODE_STOP, 0);   //运动中换状态:先停车
	if(mode != last_dir) {                             //换方向:挂起等待500ms
		shift_target = mode; shift_speed = speed;
		shift_t0 = millis(); shift_pending = 1;
		return;
	}
	motion_apply(mode, speed);                         //同方向:立即执行
	last_dir = mode;
}

//主循环调用: 推进换挡暂停, 到点后下发挂起的运动
void shift_loop(void) {
	if(!shift_pending) return;
	if(millis() - shift_t0 < SHIFT_PAUSE_MS) return;
	shift_pending = 0;
	motion_apply(shift_target, shift_speed);
	last_dir = shift_target;
	av_act_start = odo_path_sum / WHEEL_NUM;   //电机此刻才真正起转,重记起点(排除急停滑行+暂停)
}

/* 缓启动: 每个主循环调用, 把car_cur按步逼近car_target(非阻塞)。
   CAR_*宏已把起步速度设为RAMP_START(避开低速异响区), 这里负责继续爬升到目标。
   停车(CAR_STOP)时cur=target=0, 本函数直接返回, 不影响即时停车/节点到位精度。
   PRAD轮询中则推迟下发, 避免运动指令污染里程回包。*/
void car_ramp_loop(void) {
	if(car_cur == car_target) return;                 //已到目标速度
	if(millis() - ramp_t0 < RAMP_STEP_MS) return;     //未到步进时刻
	ramp_t0 = millis();
	if(car_cur < car_target) {                        //加速
		car_cur += RAMP_STEP_SPD;
		if(car_cur > car_target) car_cur = car_target;
	} else {                                          //减速(换方向时target可能更小/反向)
		car_cur -= RAMP_STEP_SPD;
		if(car_cur < car_target) car_cur = car_target;
	}
	if(prad_polling) car_apply_pending = 1;
	else car_apply();
}

/* 006停车延迟推进: 其它三轮已停, STOP006_MS到点后补发006停止 */
void stop006_loop(void) {
	if(!stop006_pending) return;
	if(millis() - stop006_t0 < STOP006_MS) return;
	stop006_pending = 0;
	if(prad_polling) car_apply_pending = 1;
	else car_run(0,0,0,0);
}

//把一个完成的四轮位置帧累加进里程(位置单位->按ODO_NM_PER_POS换算成mm)
static void odo_accumulate(int pos[WHEEL_NUM]) {
	int w, raw_delta, norm_delta, d_pos;
	if(!odo_have_last) {                  //首帧:仅建立基准,不累加
		for(w = 0; w < WHEEL_NUM; w++) odo_last_pos[w] = pos[w];
		odo_have_last = 1; return;
	}
	for(w = 0; w < WHEEL_NUM; w++) {
		raw_delta = pos[w] - odo_last_pos[w];
		odo_last_pos[w] = pos[w];
		norm_delta = (((MOTOR_ID_BASE + w) % 2) == 0) ? -raw_delta : raw_delta; //左轮偶数ID报告为负,统一前进为正
		//nm->mm: 15715nm=0.015715mm/位置单位;溢出核算:全速单帧delta约6700u×15715≈1.05e8 < 2^31,安全
		d_pos = norm_delta * ODO_NM_PER_POS / 1000000;
		odo_dist[w] += d_pos;
		odo_path_sum += (d_pos < 0 ? -d_pos : d_pos);
	}
	odo_net = (odo_dist[0] + odo_dist[1] + odo_dist[2] + odo_dist[3]) / WHEEL_NUM;
}

//非阻塞PRAD轮询状态机:每次调用推进一轮(发PRAD->等回包->存结果),绝不阻塞主循环
//因此按键(W/S/A/D...)在主循环中始终能被及时响应。poll完成时返回1并填充pos[],否则返回0
static int odo_poll_step(int pos[WHEEL_NUM]) {
	char cmd[12]; int i, j, sign, val, found, id;
	if(odo_poll_idx < 0) {                 //启动新一轮:发0号轮PRAD
		odo_poll_idx = 0;
		prad_polling = 1;                   //回包只进uart3_raw,不进命令状态机(防丢包/防回发)
		uart3_raw_len = 0;
		sprintf(cmd, "#%03dPRAD!", MOTOR_ID_BASE);
		uart3_send_str((u8 *)cmd);
		odo_poll_t = millis();
		return 0;
	}
	if(millis() - odo_poll_t < ODO_POLL_WAIT) return 0;  //等待回包期间主循环照常运行
	//解析本轮回包:优先只认ID匹配本轮的"#DDDP<数值>"帧,防止别的轮残留回包/含P帧混入
	//格式依据(z_usart.c:300): 位置回包 = "#006Pxxxx!" (DDD=电机ID, xxxx=带符号位置)
	found = 0; val = 0;
	id = MOTOR_ID_BASE + odo_poll_idx;             //本轮期望的电机ID
	for(i = 0; i + 4 < (int)uart3_raw_len; i++) {
		if(uart3_raw[i] != '#') continue;
		if(uart3_raw[i+1] < '0' || uart3_raw[i+1] > '9' ||
		   uart3_raw[i+2] < '0' || uart3_raw[i+2] > '9' ||
		   uart3_raw[i+3] < '0' || uart3_raw[i+3] > '9') continue;
		//校验ID==本轮期望,且第5字符为'P'
		if(((uart3_raw[i+1]-'0')*100 + (uart3_raw[i+2]-'0')*10 + (uart3_raw[i+3]-'0')) != id) continue;
		if(uart3_raw[i+4] != 'P') continue;
		j = i + 5; sign = 1;
		if(j < (int)uart3_raw_len && uart3_raw[j] == '-') { sign = -1; j++; }
		if(j >= (int)uart3_raw_len || uart3_raw[j] < '0' || uart3_raw[j] > '9') continue;
		val = 0;
		while(j < (int)uart3_raw_len && uart3_raw[j] >= '0' && uart3_raw[j] <= '9') {
			val = val * 10 + (uart3_raw[j] - '0'); j++;
		}
		val *= sign; found = 1;
		break;
	}
	//兜底:严格匹配失败时退回"第一个P后的整数"(原逻辑),避免实机回包格式不符导致里程全丢
	if(!found) {
		for(i = 0; i < (int)uart3_raw_len; i++) {
			if(uart3_raw[i] == 'P') {
				j = i + 1; sign = 1;
				if(j < (int)uart3_raw_len && uart3_raw[j] == '-') { sign = -1; j++; }
				if(j < (int)uart3_raw_len && uart3_raw[j] >= '0' && uart3_raw[j] <= '9') {
					val = 0;
					while(j < (int)uart3_raw_len && uart3_raw[j] >= '0' && uart3_raw[j] <= '9') {
						val = val * 10 + (uart3_raw[j] - '0'); j++;
					}
					val *= sign; found = 1;
				}
				break;
			}
		}
	}
	odo_poll_valid[odo_poll_idx] = found ? 1 : 0;
	if(found) odo_poll_pos[odo_poll_idx] = val;
	odo_poll_idx++;
	if(odo_poll_idx >= WHEEL_NUM) {        //四轮全部读完
		int k;
		for(k = 0; k < WHEEL_NUM; k++) if(!odo_poll_valid[k]) { prad_polling = 0; odo_poll_idx = -1; return 0; }
		for(k = 0; k < WHEEL_NUM; k++) pos[k] = odo_poll_pos[k];
		prad_polling = 0; odo_poll_idx = -1;
		if(car_apply_pending) { car_apply_pending = 0; car_apply(); } //补发轮询期间被推迟的运动指令
		return 1;
	}
	uart3_raw_len = 0;                     //发下一轮PRAD
	sprintf(cmd, "#%03dPRAD!", MOTOR_ID_BASE + odo_poll_idx);
	uart3_send_str((u8 *)cmd);
	odo_poll_t = millis();
	return 0;
}

//闭环里程:非阻塞推进PRAD轮询状态机,完成一帧四轮读回后累加(位置单位)
//符号归一化:左轮ID偶数(6,8)报告为负,右轮ID奇数(7,9)为正 -> 统一为前进为正
static void odo_update(void) {
	int pos[WHEEL_NUM];
	if(!odo_poll_step(pos)) return;        //本帧未读完则跳过(不阻塞主循环)
	odo_accumulate(pos);
}

//清零里程基准(供规定路线测试前归零):XCOM发 C
static void odo_reset(void) {
	int w;
	for(w = 0; w < WHEEL_NUM; w++) { odo_dist[w] = 0; odo_last_pos[w] = 0; }
	odo_path_sum = 0; odo_net = 0; odo_have_last = 0;
}

//里程上报到XCOM(USART1)  [闭环/PRAD真实读回;ODO_NM_PER_POS=15715已标定,显示=真实mm]
static void odo_report(void) {
	char buf[160];
	int path = odo_path_sum / WHEEL_NUM;
	//末尾追加 m:<car_mode> = 0停 1前 2后 3左平移 4右平移 5左转 6右转(供前端识别方向)
	sprintf(buf, "ODO|FL:%dmm FR:%dmm RL:%dmm RR:%dmm|path:%dmm|net:%dmm|m:%d\r\n",
			odo_dist[0], odo_dist[1], odo_dist[2], odo_dist[3], path, odo_net, (int)car_mode);
	uart1_send_str((u8 *)buf);          // XCOM 调试照旧
	bt_send_telemetry((u8 *)buf);       // 【新增 11-22】蓝牙上行: 行驶中也发(不受PRAD轮询门控)
}

/*************************************************************
预设路径 FSM (串口预演版)
  路径段通过 USART1 的 $P,<mode>,<dist>,<wait>! 指令逐段输入(最多16段)
  段进度用闭环里程 odo_path_sum/WHEEL_NUM(四轮平均行程, mm)判定
  该量对前进/后退/横移/转向都单调增长, 适合做"本段走了多少"的进度尺
  到点停车 -> 上报 ARRIVED -> wait=1 时进入等待, 收到 $PG! 才续行
  停车时 prad_polling 归零, USART1 收指令不受里程轮询影响(可靠握手)
  前进段距离补偿(2026-11-17满电重标定): 实际=1.014*参数-42mm
    用户填的是"想跑的真实距离", 内部换算成里程计目标再判定; 仅 mode=1
    实测(满电): 参数500->360 1000->895 1500->1415 2000->1935 (R2=0.99995)
  平移段距离补偿(2026-11-17满电标定): 实际=参数+50mm
    用户填的是"想横移的真实距离", 内部目标=d-50; 仅 mode=3/4
  转向段角度补偿(2026-11-17实车标定): 角度=0.314*轮行程+12.5度(R2=0.9965)
    用户填的是"想转的角度(度)", 内部换算成轮行程目标再判定; 仅 mode=5/6
    实测: 参数250->90度 500->175度 750->240度 1000->330度
*************************************************************/
#define PATH_FWD_BIAS_MM  42     //前进固定超程(mm) 满电重标定(原193)
#define PATH_FWD_SCALE    1014   //前进比例系数*1000 (1.014, 原967)
#define PATH_LAT_BIAS_MM  50     //平移固定超程(mm) 满电标定
#define PATH_TURN_BIAS_MILLI 12500//角度拟合截距 12.5度 *1000
#define PATH_TURN_SCALE    314   //角度拟合斜率 0.314 *1000 (角度=(314*行程+12500)/1000)
#define PATH_MAX_STEPS  16
#define PATH_IDLE  0
#define PATH_RUN   1
#define PATH_WAIT  2
#define PATH_DONE  3

/* ---- 记账式超声波避障(演示版 2026-11-19) ---- */
#define AV_IDLE     0
#define AV_HALT     1
#define AV_SCAN_B   2
#define AV_BACK_B   3
#define AV_SCAN_A   4
#define AV_BACK_A   5
#define AV_SHIFT    6
#define AV_HOME     7
#define AV_PEND_NONE    0
#define AV_PEND_SHIFT_B 1
#define AV_PEND_SCAN_A  2

#define AV_SAMPLE_MS  150   //行驶中测距周期(ms)
#define AV_AVOID_CM   10    //触发避障距离(cm)=100mm (2026-11-21用户要求,原20cm)
#define AV_CLEAR_CM   40    //判定"该侧净空足够"(cm)
#define AV_SCAN_DEG   90    //左右扫描转角(度) — 探头朝前,需转满90度对准正侧方
#define AV_SHIFT_MM   200   //每次避让横移量(mm)
//角度->轮行程目标, 复用转向标定 角度=(314*行程+12500)/1000
#define AV_TURN_GOAL(deg)  (((deg)*1000 - PATH_TURN_BIAS_MILLI)/PATH_TURN_SCALE)

typedef struct {
	u8  mode;   // CAR_MODE_*
	int dist;   // 前进/后退/平移=目标行程(mm); 转向段=目标角度(度)
	u8  wait;   // 1=到点停车等 $PG!
} PathStep_t;

static PathStep_t path_steps[PATH_MAX_STEPS];
static int path_count = 0;
static int path_idx = 0;
static u8  path_state = PATH_IDLE;
static int path_seg_start = 0;   // 本段起始四轮平均行程(mm)
static int path_seg_goal = 0;    // 本段里程计目标(经距离补偿),供path_loop判定

/* ---- 记账式避障状态 ---- */
static u8  av_en = 0;             //$AVA!/$AVX! 总开关(默认关,不影响原行为)
static u8  av_state = AV_IDLE;
static int av_offset = 0;         //净横向偏移(mm) 正=右 负=左 —— 这就是"账"
static int av_enter_odo = 0;      //进入避障时的段行程读数(退出时补偿基准用)
static int av_act_goal  = 0;      //当前动作目标行程增量
static int av_b_dist = 0, av_a_dist = 0;  //B/A侧扫描净空(cm)
static int av_last_dist = 0;      //最近一次测距(cm)
static u32 av_last_sample = 0;
static u8  av_b_lat = CAR_MODE_RIGHT, av_a_lat = CAR_MODE_LEFT; //本次B/A侧横移方向
static u8  av_b_turn = CAR_MODE_TR, av_a_turn = CAR_MODE_TL;    //本次B/A侧扫描转向
static u8  av_shift_dir = CAR_MODE_RIGHT;  //本次横移方向(记账用)
static u8  av_home_dir  = CAR_MODE_LEFT;   //节点归位方向
static u8  av_pending = AV_PEND_NONE;      //回正后要做的事

//中止路径并停车(手动运动键/清表/中止指令都会调用)
static void path_abort(void) {
	path_state = PATH_IDLE;
	path_idx = 0;
	av_state = AV_IDLE; av_offset = 0; av_en = 0;  //中止路径时一并清掉避障现场
	shift_pending = 0;                             //中止路径时取消挂起的换挡
	CAR_STOP();
	if(prad_polling) car_apply_pending = 1;
	else car_apply();
}

//简易 atoi(避免引入 stdlib)
static int path_atoi(u8 *s) {
	int v = 0, neg = 0;
	if(*s == '-') { neg = 1; s++; }
	while(*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
	return neg ? -v : v;
}

//解析 $P,<mode>,<dist>,<wait>! -> 追加一段路径
static void path_cmd_add(u8 *cmd) {
	u8 *p = cmd;
	int f[3] = {0,0,0}, n;
	char buf[80];
	while(*p && *p != ',') p++;
	if(*p != ',') { REPORT("PATH|ERR:fmt (use $P,m,d,w!)\r\n"); return; }
	p++;
	for(n = 0; n < 3; n++) {
		f[n] = path_atoi(p);
		while(*p && *p != ',' && *p != '!') p++;
		if(*p == ',') p++;
	}
	if(f[0] < 1 || f[0] > 6 || f[1] <= 0 || (f[2] != 0 && f[2] != 1)) {
		REPORT("PATH|ERR:arg (mode=1..6, dist>0, wait=0/1)\r\n");
		return;
	}
	if(path_count >= PATH_MAX_STEPS) {
		REPORT("PATH|ERR:full\r\n");
		return;
	}
	path_steps[path_count].mode = (u8)f[0];
	path_steps[path_count].dist = f[1];
	path_steps[path_count].wait = (u8)f[2];
	sprintf(buf, "PATH|add#%d m:%d d:%dmm w:%d\r\n", path_count, f[0], f[1], f[2]);
	REPORT(buf);
	path_count++;
}

//列出路径表
static void path_cmd_list(void) {
	char buf[96]; int i;
	if(path_count == 0) { REPORT("PATH|empty\r\n"); return; }
	for(i = 0; i < path_count; i++) {
		sprintf(buf, "PATH|#%d m:%d d:%dmm w:%d\r\n", i,
			path_steps[i].mode, path_steps[i].dist, path_steps[i].wait);
		REPORT(buf);
	}
}

//启动当前段(按 mode 设置运动并下发)
static void path_start_seg(void) {
	char buf[96]; u8 m; int d;
	m = path_steps[path_idx].mode;
	d = path_steps[path_idx].dist;
	path_state = PATH_RUN;
	path_seg_start = odo_path_sum / WHEEL_NUM;
	//转向段角度补偿: 用户填角度d(度) -> 里程计目标=(d*1000-12500)/314
	//拟合: 角度=(314*行程+12500)/1000, 反解行程=(角度*1000-12500)/314
	if(m == CAR_MODE_TL || m == CAR_MODE_TR) {
		path_seg_goal = (d * 1000 - PATH_TURN_BIAS_MILLI) / PATH_TURN_SCALE;
		if(path_seg_goal < 1) path_seg_goal = 1;   //防极小角度取到非正值
		sprintf(buf, "START,%d,m:%d,ang:%ddeg,goal:%dmm\r\n", path_idx, m, d, path_seg_goal);
	}
	//前进段距离补偿: 用户填真实距离d -> 里程计目标=(d-42)*1000/1014 (满电重标定)
	//d<=42时补偿值非正,不补偿并标注NOCOMP
	else if(m == CAR_MODE_FWD && d > PATH_FWD_BIAS_MM) {
		path_seg_goal = (d - PATH_FWD_BIAS_MM) * 1000 / PATH_FWD_SCALE;
		sprintf(buf, "START,%d,m:%d,d:%dmm,goal:%dmm\r\n", path_idx, m, d, path_seg_goal);
	}
	//平移段距离补偿: 实测 实际=参数+50mm(比例=1) -> 里程计目标=d-50
	else if(m == CAR_MODE_LEFT || m == CAR_MODE_RIGHT) {
		path_seg_goal = d - PATH_LAT_BIAS_MM;
		if(path_seg_goal < 1) path_seg_goal = 1;
		sprintf(buf, "START,%d,m:%d,d:%dmm,goal:%dmm\r\n", path_idx, m, d, path_seg_goal);
	} else {
		path_seg_goal = d;
		sprintf(buf, "START,%d,m:%d,d:%dmm,goal:%dmm,NOCOMP\r\n", path_idx, m, d, path_seg_goal);
	}
	motion_request(m, MOVE_SPEED);   //换方向时自动插入500ms消惯性暂停
	REPORT(buf);
}

//切到下一段(或整条路径结束)
static void path_next_seg(void) {
	char buf[80];
	path_idx++;
	if(path_idx >= path_count) {
		path_state = PATH_DONE;
		CAR_STOP();
		if(prad_polling) car_apply_pending = 1;
		else car_apply();
		sprintf(buf, "PATH_DONE,%dmm\r\n", odo_path_sum / WHEEL_NUM);
		REPORT(buf);
		return;
	}
	path_start_seg();
}

//$PS! 启动整条路径(自动清零里程基准,使各段 dist 从0起算)
static void path_cmd_start(void) {
	char buf[80];
	if(path_count == 0) { REPORT("PATH|ERR:empty\r\n"); return; }
	if(path_state == PATH_RUN || path_state == PATH_WAIT) {
		REPORT("PATH|ERR:busy (use $PX! first)\r\n"); return;
	}
	odo_reset();
	path_idx = 0;
	last_dir = CAR_MODE_STOP;      //复位方向记忆:每次$PS!首段统一走500ms换挡,起转条件一致
	shift_pending = 0;             //清除上次残留的换挡挂起
	sprintf(buf, "PATH|start %d steps\r\n", path_count);
	REPORT(buf);
	path_start_seg();
}

//$PG! 节点继续
static void path_cmd_go(void) {
	if(path_state != PATH_WAIT) {
		REPORT("PATH|ERR:not waiting\r\n"); return;
	}
	REPORT("GO\r\n");
	path_next_seg();
}

/*************************************************************
记账式超声波避障 (串口预演版)
  触发: $AVA! 开启后, 路径行驶中每 AV_SAMPLE_MS 测距; <20cm 急停并冻结段基准
  选边: 先扫B侧(抵消侧=与 av_offset 反向), B空走B, 否则扫A走A
  扫描: 转45度 -> 测距 -> 转回; 横移200mm(经平移补偿)
  记账: 右移 offset+=200, 左移 -=200; 退出时补偿基准续跑
  归位: 到节点 offset!=0 时先反向横移归零, 完成后才上报 ARRIVED
*************************************************************/
static u8 av_opp_turn(u8 t) { return (t == CAR_MODE_TL) ? CAR_MODE_TR : CAR_MODE_TL; }

//按模式设置运动并下发(避障各动作共用); 换方向时经motion_request插入500ms暂停
static void av_apply_mode(u8 mode) {
	motion_request(mode, (mode == CAR_MODE_STOP) ? 0 : MOVE_SPEED);
}

//启动一个动作(转向/横移):记录行程起点与目标后下发运动
static void av_move(u8 mode, int goal_mm) {
	av_act_start = odo_path_sum / WHEEL_NUM;
	av_act_goal = goal_mm;
	if(av_act_goal < 1) av_act_goal = 1;
	av_apply_mode(mode);
}

//节点归位:由 path_loop 到点时调用; 完成后 av_loop 会接着上报 ARRIVED
static void av_start_home(void) {
	char buf[72]; int d;
	d = (av_offset > 0) ? av_offset : -av_offset;
	av_home_dir = (av_offset > 0) ? CAR_MODE_LEFT : CAR_MODE_RIGHT; //偏右->左移归零
	av_move(av_home_dir, d - PATH_LAT_BIAS_MM);
	av_state = AV_HOME;
	sprintf(buf, "AV|homing off:%dmm dir:%d\r\n", av_offset, (int)av_home_dir);
	REPORT(buf);
}

//到点停车 + ARRIVED上报 + 后续(wait/next)。供 path_loop 与归位完成共用
static void path_arrive_report(void) {
	int now_path, moved, real_est, ang_est; char buf[96];
	now_path = odo_path_sum / WHEEL_NUM;
	moved = now_path - path_seg_start;
	CAR_STOP();
	if(prad_polling) car_apply_pending = 1;
	else car_apply();
	if(path_steps[path_idx].mode == CAR_MODE_TL || path_steps[path_idx].mode == CAR_MODE_TR) {
		ang_est = (moved * PATH_TURN_SCALE + PATH_TURN_BIAS_MILLI) / 1000;
		sprintf(buf, "ARRIVED,%d,%dmm,%d,ang~%ddeg\r\n", path_idx, now_path, path_steps[path_idx].wait, ang_est);
	} else if(path_steps[path_idx].mode == CAR_MODE_FWD && path_steps[path_idx].dist > PATH_FWD_BIAS_MM) {
		real_est = path_seg_goal * PATH_FWD_SCALE / 1000 + PATH_FWD_BIAS_MM;
		sprintf(buf, "ARRIVED,%d,%dmm,%d,real~%dmm\r\n", path_idx, now_path, path_steps[path_idx].wait, real_est);
	} else {
		sprintf(buf, "ARRIVED,%d,%dmm,%d\r\n", path_idx, now_path, path_steps[path_idx].wait);
	}
	REPORT(buf);
	if(path_steps[path_idx].wait) {
		path_state = PATH_WAIT;
		REPORT("WAIT_GO\r\n");
	} else {
		path_next_seg();
	}
}

//主循环调用:推进记账式避障(须在 odo_loop 之后、path_loop 之前)
void av_loop(void) {
	int now_path, d; char buf[96]; u8 opp;
	if(shift_pending) return;          //换挡暂停期间挂起避障状态机
	now_path = odo_path_sum / WHEEL_NUM;

	/* 节点归位: 不受 av_en 影响; 归位完成后才上报 ARRIVED(先归位再上报) */
	if(av_state == AV_HOME) {
		if(now_path - av_act_start < av_act_goal) return;
		av_apply_mode(CAR_MODE_STOP);
		av_offset = 0;
		av_state = AV_IDLE;
		REPORT("AV|home done\r\n");
		path_arrive_report();
		return;
	}
	if(!av_en) return;

	/* 空闲: 仅路径行驶中定时测距 */
	if(av_state == AV_IDLE) {
		if(path_state != PATH_RUN) return;
		if(millis() - av_last_sample < AV_SAMPLE_MS) return;
		av_last_sample = millis();
		d = get_adc_csb_middle();          //阻塞测距, 返回cm; 0=无回波视为空
		av_last_dist = d;
		if(d <= 0 || d >= AV_AVOID_CM) return;
		av_apply_mode(CAR_MODE_STOP);      //急停
		av_enter_odo = now_path;           //冻结当前段基准读数
		av_state = AV_HALT;
		sprintf(buf, "AV|HIT d:%dcm off:%dmm\r\n", d, av_offset);
		REPORT(buf);
		return;
	}

	/* HALT: 定选边(B=抵消侧)并起转B侧扫描 */
	if(av_state == AV_HALT) {
		if(av_offset > 0) { av_b_lat = CAR_MODE_LEFT;  av_a_lat = CAR_MODE_RIGHT; }
		else              { av_b_lat = CAR_MODE_RIGHT; av_a_lat = CAR_MODE_LEFT;  }
		av_b_turn = (av_b_lat == CAR_MODE_LEFT) ? CAR_MODE_TL : CAR_MODE_TR;
		av_a_turn = (av_a_lat == CAR_MODE_LEFT) ? CAR_MODE_TL : CAR_MODE_TR;
		av_pending = AV_PEND_NONE;
		av_move(av_b_turn, AV_TURN_GOAL(AV_SCAN_DEG));
		av_state = AV_SCAN_B;
		sprintf(buf, "AV|scan B turn:%d\r\n", (int)av_b_turn);
		REPORT(buf);
		return;
	}

	/* 动作态: 统一等到位 -> 停车 -> 分派 */
	if(now_path - av_act_start < av_act_goal) return;
	av_apply_mode(CAR_MODE_STOP);

	switch(av_state) {
		case AV_SCAN_B:
			av_b_dist = get_adc_csb_middle();
			av_pending = (av_b_dist <= 0 || av_b_dist >= AV_CLEAR_CM)
			             ? AV_PEND_SHIFT_B : AV_PEND_SCAN_A;
			opp = av_opp_turn(av_b_turn);
			av_move(opp, AV_TURN_GOAL(AV_SCAN_DEG));   //转回正前方
			av_state = AV_BACK_B;
			sprintf(buf, "AV|B d:%dcm %s\r\n", av_b_dist,
			        (av_pending == AV_PEND_SHIFT_B) ? "clear" : "blocked");
			REPORT(buf);
			break;
		case AV_BACK_B:
			if(av_pending == AV_PEND_SHIFT_B) {
				av_shift_dir = av_b_lat;
				av_move(av_shift_dir, AV_SHIFT_MM - PATH_LAT_BIAS_MM);
				av_state = AV_SHIFT;
			} else {
				av_move(av_a_turn, AV_TURN_GOAL(AV_SCAN_DEG));
				av_state = AV_SCAN_A;
				REPORT("AV|scan A\r\n");
			}
			break;
		case AV_SCAN_A:
			av_a_dist = get_adc_csb_middle();
			opp = av_opp_turn(av_a_turn);
			av_move(opp, AV_TURN_GOAL(AV_SCAN_DEG));
			av_state = AV_BACK_A;
			sprintf(buf, "AV|A d:%dcm\r\n", av_a_dist);
			REPORT(buf);
			break;
		case AV_BACK_A:
			av_shift_dir = av_a_lat;
			av_move(av_shift_dir, AV_SHIFT_MM - PATH_LAT_BIAS_MM);
			av_state = AV_SHIFT;
			break;
		case AV_SHIFT:
			if(av_shift_dir == CAR_MODE_RIGHT) av_offset += AV_SHIFT_MM;
			else                               av_offset -= AV_SHIFT_MM;
			path_seg_start += (now_path - av_enter_odo);   //恢复冻结基准(抵消避障期间行程)
			av_apply_mode(path_steps[path_idx].mode);       //续跑原段运动
			av_state = AV_IDLE;
			sprintf(buf, "AV|shift done off:%dmm resume seg:%d\r\n", av_offset, path_idx);
			REPORT(buf);
			break;
		default:
			av_state = AV_IDLE;
			break;
	}
}

//主循环调用:推进路径 FSM (须放在 odo_loop() 之后)
void path_loop(void) {
	int now_path, moved;
	if(shift_pending) return;          //换挡暂停期间挂起路径推进
	if(path_state != PATH_RUN) return;
	if(av_en && av_state != AV_IDLE) return;   //避障/归位期间挂起路径推进
	now_path = odo_path_sum / WHEEL_NUM;
	moved = now_path - path_seg_start;
	if(moved < path_seg_goal) return;          //未到本段目标,继续跑
	//到点:若启用了避障且有净偏移,先归位横移; 归位完成后由 av_loop 上报 ARRIVED
	if(av_offset != 0) { av_start_home(); return; }
	path_arrive_report();
}

//里程调度:运动中按ODO_SAMPLE_MS节奏启动非阻塞四轮PRAD轮询(轮询期间主循环照常跑,按键不卡)
//收到R命令立即阻塞读一次并上报;数据变化才自动上报(避免刷屏)
void odo_loop(void) {
	static u32 last_sample = 0, last_report = 0;
	static int reported_path = -1;
	u32 now = millis();
	if(!prad_polling) bt_telemetry_flush();      //轮询间隙:补发缓存的遥测帧(避免抢总线)
	if(car_cur != 0 || car_target != 0) {        //运动中:推进/启动非阻塞里程轮询
		if(prad_polling) {
			odo_update();                        //轮询进行中:每圈推进一轮(不阻塞)
		} else if(now - last_sample >= ODO_SAMPLE_MS) {
			last_sample = now;
			odo_update();                        //启动新一轮轮询
		}
	} else {                                     //停车:若轮询未完成,收尾一次;否则保持
		if(prad_polling) odo_update();
		last_sample = now;
	}
	if(odo_path_sum != reported_path && (now - last_report >= ODO_REPORT_MS)) {
		odo_report();                            //数据有变化才自动上报,避免刷屏
		last_report = now;
		reported_path = odo_path_sum;
	}
}

/*************************************************************
功能介绍：发送串口指令控制电机转动
函数参数：左前轮速度，右前轮速度，左后轮速度，右后轮速度，范围：-1000~1000， 负值反转，正值正转
返回值：  无
*************************************************************/
void car_run(int speedlq, int speedrq, int speedlh, int speedrh) {
	sprintf((char *)cmd_return, "{#006P%04dT0000!#007P%04dT0000!#008P%04dT0000!#009P%04dT0000!}", (int)(1500+speedlq), (int)(1500-speedrq), (int)(1500+speedlh), (int)(1500-speedrh));
	zx_uart_send_str(cmd_return);
	return;
}

/* 蓝牙链路检测: 主循环调用。心跳超时打印掉线, 只打印一次 */
void bt_link_loop(void) {
	if(bt_linked && (millis() - bt_last_hb > BT_LINK_TIMEOUT_MS)) {
		bt_linked = 0;
		uart1_send_str((u8 *)"BT: ESP32 offline\r\n");
	}
}

/*************************************************************
命令解析: $XXX! 控制车体运动 + 切换传感器自主模式
(随舵机/动作组删除, 仅保留车体运动与循迹/避障模式切换)
*************************************************************/
void parse_cmd(u8 *cmd) {
	int pos;
	int mt_id, mt_pw, pw[WHEEL_NUM];   /* $MT 单轮点动调试 */
	u8 *p;
	char buf[48];
	/* ---- 预设路径 FSM 串口指令(预演版) ---- */
	if(pos = str_contain_str(cmd, (u8 *)"$PC!"), pos){
		path_abort(); path_count = 0;
		REPORT("PATH|cleared\r\n");
		bt_ack("PC", 1);
	}else if(pos = str_contain_str(cmd, (u8 *)"$PL!"), pos){
		path_cmd_list();
		bt_ack("PL", 1);
	}else if(pos = str_contain_str(cmd, (u8 *)"$PS!"), pos){
		path_cmd_start();
		bt_ack("PS", 1);
	}else if(pos = str_contain_str(cmd, (u8 *)"$PG!"), pos){
		path_cmd_go();
		bt_ack("PG", 1);
	}else if(pos = str_contain_str(cmd, (u8 *)"$PX!"), pos){
		path_abort();
		REPORT("PATH|aborted\r\n");
		bt_ack("PX", 1);
	/* ---- 记账式超声波避障指令(演示版) ---- */
	}else if(pos = str_contain_str(cmd, (u8 *)"$AVA!"), pos){
		if(av_state != AV_IDLE){ REPORT("AV|ERR:busy\r\n"); bt_ack("AVA", 0); }
		else { av_en = 1; av_last_sample = millis();
		       sprintf((char *)cmd_return, "AV|on off:%dmm\r\n", av_offset);
		       REPORT(cmd_return); bt_ack("AVA", 1); }
	}else if(pos = str_contain_str(cmd, (u8 *)"$AVX!"), pos){
		if(av_state != AV_IDLE){ REPORT("AV|ERR:busy\r\n"); bt_ack("AVX", 0); }
		else { av_en = 0; REPORT("AV|off\r\n"); bt_ack("AVX", 1); }
	}else if(pos = str_contain_str(cmd, (u8 *)"$AVD!"), pos){
		sprintf((char *)cmd_return, "AV|st:%d en:%d off:%dmm B:%dcm A:%dcm last:%dcm\r\n",
		        (int)av_state, (int)av_en, av_offset, av_b_dist, av_a_dist, av_last_dist);
		REPORT(cmd_return);
		bt_ack("AVD", 1);
	}else if(pos = str_contain_str(cmd, (u8 *)"$MT,"), pos){
		/* 单轮点动: $MT,<id>,<pw>!  id=6..9, pw=1000(反满)..2000(正满), 1500=停
		   先中止路径FSM避免打架, 再仅驱动目标轮; 用于隔离测试轮子物理转向是否稳定 */
		path_abort();
		p = cmd + 4;
		mt_id = path_atoi(p);
		while(*p && *p != ',' && *p != '!') p++;
		if(*p == ',') p++;
		mt_pw = path_atoi(p);
		if(mt_id < 6 || mt_id > 9 || mt_pw < 1000 || mt_pw > 2000) {
			REPORT("MT|ERR:arg (id=6..9 pw=1000..2000)\r\n");
			bt_ack("MT", 0);
		} else {
			pw[0] = pw[1] = pw[2] = pw[3] = 1500;
			pw[mt_id - MOTOR_ID_BASE] = mt_pw;  // 只驱动目标轮
			sprintf((char *)cmd_return, "{#006P%04dT0000!#007P%04dT0000!#008P%04dT0000!#009P%04dT0000!}",
			        pw[0], pw[1], pw[2], pw[3]);
			zx_uart_send_str(cmd_return);
			car_apply_pending = 0;    // 阻止里程轮询结束时补发全停帧覆盖点动
			stop006_pending   = 0;    // 阻止006延迟停车帧覆盖点动
			sprintf(buf, "MT|id:%d pw:%d\r\n", mt_id, mt_pw);
			REPORT(buf);
			bt_ack("MT", 1);
		}
	}else if(pos = str_contain_str(cmd, (u8 *)"$P,"), pos){
		path_cmd_add(cmd);
		bt_ack("P", 1);
	}else if(pos = str_contain_str(cmd, (u8 *)"$LINK!"), pos){   //蓝牙链路心跳: ESP32已连上(不回ACK避免刷屏)
		bt_last_hb = millis();
		if(!bt_linked) {
			bt_linked = 1;
			uart1_send_str((u8 *)"BT: ESP32 connected\r\n");
		}
	}
}
