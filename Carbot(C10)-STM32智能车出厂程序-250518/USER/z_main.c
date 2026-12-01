/***************************************************************
	*	@笔者	：	tacbo
	*	@日期	：	2020年08月23日(重构: 2026-11-03)
	*	@所属	：	杭州众灵科技
	*	@论坛	：	www.ZL-robot.com
	*	@功能	：	ZL-KPZ V3.4 控制板(C10 智能车)

	本文件仅保留 main(): 时钟/全局/IO/串口/定时器/看门狗 初始化,
	以及主循环对各个功能模块 loop_* 的调度。所有函数定义与主体均
	下放至各自模块文件:
		z_rcc.c     setup_rcc
		z_global.c  setup_global
		z_gpio.c    setup_gpio / setup_nled / setup_beep / setup_start / loop_nled
		z_usart.c   setup_uart1 / setup_uart3 / setup_interrupt / loop_uart
		z_timer.c   setup_systick
		z_sensor.c  setup_sensor (超声波初始化)
		z_car.c     car_run / parse_cmd / odo_loop

	已删除: 舵机(z_action) / 体感遥控(本工程无独立代码) / PS2手柄(z_ps2)
			/ 逆运动学(z_kinematics) / W25Q64存储(z_w25q64)
	保留: 通信(USART/总线/蓝牙) / 驱动电机(四轮总线步进) / 部分传感器(循迹+超声波)

	传感器引脚:
		循迹（S1-PA0 PA1）
		超声波(S3-PB0 PA2)
	蜂鸣器引脚： BEEP-PB5
	LED引脚：    NLED-PB13
	统一总线口： TX3 RX3
	主频：72M  单片机型号：STM32F103C8T6
***************************************************************/
#include "z_rcc.h"		//配置时钟文件
#include "z_gpio.h"		//配置IO口文件 / 工作指示灯 / 蜂鸣器
#include "z_global.h"	//存放全局变量
#include "z_usart.h"	//存放串口功能文件
#include "z_timer.h"	//存放定时器功能文件 / 看门狗
#include "z_sensor.h"	//传感器初始化 / 自主模式分发
#include "z_car.h"		//车体运动控制 + 闭环里程计
#include "stm32f10x_iwdg.h"

int main(void) {
	setup_rcc();		  //初始化时钟
	setup_global();		//初始化全局变量
	setup_gpio();		  //初始化IO口
	setup_nled();		  //初始化工作指示灯
	setup_beep();		  //初始化蜂鸣器
	setup_uart1();		//初始化串口1 用于下载动作组/PC通信(XCOM)
	setup_uart3();		//初始化串口3 用于底板总线、蓝牙、lora
	setup_systick();	//初始化滴答时钟，1ms增加一次millis()
	setup_interrupt();//初始化总中断
	IWDG_Init();       //初始化独立看门狗
	setup_start();		//初始化启动信号(蜂鸣器+LED闪烁)
	setup_sensor();		//初始化传感器(循迹/超声波)

	uart1_send_str((u8 *)"\r\n[Car] CMD ready: $P path / $AVA avoidance\r\n");
	uart1_send_str((u8 *)"[PATH] $P,m,d,w! add(m:1FWD 2BWD 3L 4R 5TL 6TR; w=waitGO) $PL list $PC clear $PS run $PG go $PX abort\r\n");
	uart1_send_str((u8 *)"[PATH] d: m1=real_mm(auto-comp), m5/6=ANGLE_deg(auto-comp), m2/3/4=wheel_mm\r\n");
	uart1_send_str((u8 *)"[AV] $AVA enable $AVX disable $AVD debug (demo: block<100mm, shift 200mm)\r\n");
	uart1_send_str((u8 *)"[SHIFT] 500ms pause on direction change (auto move only)\r\n");
	uart1_send_str((u8 *)"[BT] waiting for ESP32 heartbeat ($LINK!)\r\n");
	uart1_send_str((u8 *)"[BT] bidirectional: ESP32 send $XXX!, STM32 reply ACK/ARRIVED via BLE\r\n");

	while(1) {
		loop_nled();		//循环执行工作指示灯，约1s跳动一次
		loop_uart();		//串口命令解析($XXX! 路径/避障指令)
		bt_link_loop();		//蓝牙链路检测: 心跳超时掉线时XCOM打印offline
		odo_loop();			//闭环里程采样 + XCOM上报(须先于path_loop更新里程)
		shift_loop();		//运动换挡暂停: 方向改变时停车500ms消惯性(非阻塞)
		car_ramp_loop();	//缓启动: 速度斜坡逼近目标(须在shift_loop后)
		stop006_loop();		//006停车延迟: STOP006_MS到点后补发006停止
		av_loop();			//记账式超声波避障(须在odo_loop后、path_loop前; 内部会挂起路径)
		path_loop();		//预设路径FSM:自主行驶 + 节点停车握手(依赖上面刷新的里程)
	}
}
