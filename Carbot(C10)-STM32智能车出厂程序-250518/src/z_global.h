#ifndef __TB_GLOBAL_H__
#define __TB_GLOBAL_H__

#include "stm32f10x_conf.h"


/* 通用命令/缓冲(通信模块使用) */
#define CMD_RETURN_SIZE 1024
extern u8 cmd_return[CMD_RETURN_SIZE];
#define UART_BUF_SIZE 1024
extern u8 uart_receive_buf[UART_BUF_SIZE], uart1_get_ok, uart1_mode;


/* ============ 车体宏控制 + 里程计(闭环) ============ */
//运动模式编号
#define CAR_MODE_STOP   0
#define CAR_MODE_FWD    1     //前进
#define CAR_MODE_BWD    2     //后退
#define CAR_MODE_LEFT   3     //左平移
#define CAR_MODE_RIGHT  4     //右平移
#define CAR_MODE_TL     5     //左转(原地逆时针)
#define CAR_MODE_TR     6     //右转(原地顺时针)

extern volatile u8  car_mode;             //当前运动模式
extern volatile int car_target;           //目标速度(0~1000)
extern volatile int car_cur;              //当前速度(缓启动:起步RAMP_START,由car_ramp_loop逼近target)

//PRAD读位置回包捕获:USART3中断抓"#xxxPxxxx!"到专用缓冲,主循环读取
#define PRAD_BUF_SIZE 16
extern volatile u8  prad_capture_en;      //1=允许捕获总线回包
extern volatile u8  prad_ok;              //1=已收到完整回包
extern volatile u8  prad_buf[PRAD_BUF_SIZE];

//原始回包嗅探缓冲:USART3中断把"非回声"的总线字节原样存下,供调试/闭环里程读取
//四轮PRAD回包约 4×13=52 字节,扩到128留余量
#define UART3_RAW_SIZE 128
extern u8  uart3_raw[UART3_RAW_SIZE];     //最近一次总线回包的字节(十六进制打印)
extern u16 uart3_raw_len;                 //有效长度
extern volatile u8 prad_polling;          //1=PRAD轮询中:总线回包只进uart3_raw,不进命令解析状态机

/* 运动宏: 设置目标模式+速度; 起步速度=RAMP_START(跳过低速异响区), 再由car_ramp_loop逼近target
   CAR_STOP保持立即归零(停车不缓, 保证节点到位精准) */
#define RAMP_START   300
#define RAMP_BEGIN(s) ((s) > RAMP_START ? RAMP_START : ((s) < -RAMP_START ? -RAMP_START : (s)))
#define CAR_STOP()        do{ car_mode=CAR_MODE_STOP;  car_target=0; car_cur=0;   }while(0)
#define CAR_FORWARD(s)    do{ car_mode=CAR_MODE_FWD;   car_target=(s); car_cur=RAMP_BEGIN(s); }while(0)
#define CAR_BACKWARD(s)   do{ car_mode=CAR_MODE_BWD;   car_target=(s); car_cur=RAMP_BEGIN(s); }while(0)
#define CAR_LEFT(s)       do{ car_mode=CAR_MODE_LEFT;  car_target=(s); car_cur=RAMP_BEGIN(s); }while(0)
#define CAR_RIGHT(s)      do{ car_mode=CAR_MODE_RIGHT; car_target=(s); car_cur=RAMP_BEGIN(s); }while(0)
#define CAR_TURN_L(s)     do{ car_mode=CAR_MODE_TL;    car_target=(s); car_cur=RAMP_BEGIN(s); }while(0)
#define CAR_TURN_R(s)     do{ car_mode=CAR_MODE_TR;    car_target=(s); car_cur=RAMP_BEGIN(s); }while(0)


void tb_global_init(void);
void setup_global(void);
uint16_t str_contain_str(unsigned char *str, unsigned char *str2);
int abs_int(int int1);
void selection_sort(int *a, int len);

#endif
