#ifndef __Z_CAR_H__
#define __Z_CAR_H__

#include "z_global.h"	//车体宏/全局(CAR_*、car_*、prad_*、uart3_raw、cmd_return)

/* 车体运动控制(总线四轮步进马达) */
void car_run(int speedlq, int speedrq, int speedlh, int speedrh);

/* $XXX! 命令解析:预设路径FSM + 记账式避障 */
void parse_cmd(u8 *cmd);

/* 闭环里程:非阻塞PRAD轮询采样 + 定时上报 */
void odo_loop(void);

/* 预设路径 FSM: $P! 逐段输入路径, 自主行驶 + 节点等待握手(须在 odo_loop 之后调用) */
void path_loop(void);

/* 记账式超声波避障: $AVA!/$AVX!/$AVD! (须在 odo_loop 之后、path_loop 之前调用) */
void av_loop(void);

/* 运动换挡暂停: 方向改变时停车500ms消惯性(非阻塞), 须在 av_loop/path_loop 之前调用 */
void shift_loop(void);

/* 缓启动: 每周期把当前速度逼近目标速度(非阻塞), 须在 shift_loop 之后调用 */
void car_ramp_loop(void);

/* 006停车延迟: STOP006_MS到点后补发006停止(须在主循环调用) */
void stop006_loop(void);

/* 蓝牙链路检测: 须在主循环调用, 心跳超时在XCOM打印ESP32掉线 */
void bt_link_loop(void);

#endif
