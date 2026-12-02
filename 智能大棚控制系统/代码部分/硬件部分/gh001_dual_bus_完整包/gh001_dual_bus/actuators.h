
#ifndef GH001_ACTUATORS_H
#define GH001_ACTUATORS_H

#include <Arduino.h>
#include "config.h"     /* ★ 需要 LED_ENABLE / MIST_ENABLE / RELAY_ENABLE 做条件编译 */

/* ---------------- 喷雾加湿器 ---------------- */
/* on=true 喷雾；force=true 跳过最小间隔（前端/串口指令用）*/
void mistSet(bool on, bool force);
void readMist();

/* ---------------- LED 补光灯（5 路独立）---------------- */
void ledSetLevel(uint8_t level);     /* 设置亮几颗：0=全灭，5=全亮 */
void readLed();

#if LED_ENABLE
/* 模式编号 → 中文名（"关闭"/"手动"/"自动"），报表与启动信息里显示 */
const char *ledModeName(uint8_t m);
#endif

/* ---------------- 双路继电器 ---------------- */
/* idx: 1=继电器1(window 通风窗) 2=继电器2(heat 加热器) */
void relaySet(uint8_t idx, bool on);
void relayPrint(uint8_t idx);
void readRelay();

#endif  /* GH001_ACTUATORS_H */
