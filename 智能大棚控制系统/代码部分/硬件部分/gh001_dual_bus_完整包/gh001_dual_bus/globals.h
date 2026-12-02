/* =============================================================================
 *  globals.h —— 全部全局变量
 *
 *  采集结果、执行器状态、设备状态、网络对象。
 *  只声明（extern），实体定义在 globals.cpp。
 * ============================================================================= */
#ifndef GH001_GLOBALS_H
#define GH001_GLOBALS_H

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "config.h"

/* ---------------- 串口对象 ----------------
   ESP32-S3 只有 UART0 / UART1，UART0 走原生 USB时
   调试 Serial 仍走 USB Serial/JTAG，不受影响。       */
extern HardwareSerial Bus1;   /* UART0 → 总线1 */
extern HardwareSerial Bus2;   /* UART1 → 总线2 */

/* ---------------- 485 接收缓冲 ----------------
   ★ 只在 globals.cpp 里写实体定义（uint8_t buf1[128]; 等），
     本头文件只做 extern 声明。
     ★ modbus.cpp / sensors.cpp 等使用者【绝不能】再定义一份，
       否则链接期报 multiple definition of `buf1'。 */
extern uint8_t  buf1[128];
extern uint16_t len1;
extern uint8_t  buf2[128];
extern uint16_t len2;

/* ---------------- 采集结果 ---------------- */
extern float    gLight, gTemp, gHumi, gWind, gSoil, gPh;
extern uint16_t gCO2, gWindLv;

/* 每项读取是否成功（串口报表显示 [OK]/[X]）*/
extern bool gLightOk, gCO2Ok, gWindOk, gWindLvOk;
extern bool gTempOk, gHumiOk, gSoilOk, gSoilSat;
extern float gSoilAdc, gSoilMv;

extern uint8_t gFail1, gFail2;

/* ---------------- 网络 ---------------- */
extern WiFiClient net;
extern PubSubClient mqtt;
extern char     g_clientId[40];
extern bool     gMqttSent;      /* 本轮 MQTT 是否发送成功 */
extern bool     gCmdSubOk;      /* 是否成功订阅前端指令主题 */
extern uint32_t gLastPushMs;    /* 上次推送的 millis() 值，用于独立控制推送节奏 */
extern bool     gPushThisRound; /* 本轮 loop 是否真的执行了推送（报表用来区分"未到推送时间"）*/

/* ---------------- 设备真实状态（前端 status 用）---------------- */
extern bool gDevState[DEV_COUNT];

/* ---------------- 继电器状态 ---------------- */
#if RELAY_ENABLE
extern bool gRelay1On;         /* true = 通路导通 */
extern bool gRelay2On;
#endif

/* ---------------- LED 补光灯状态（5 路独立控制）---------------- */
#if LED_ENABLE
extern uint8_t gLedLevel;    /* 当前亮几颗 0~5（0=全灭）*/
extern bool    gLedUserSet;   /* 用户是否手动/前端指定过亮几颗 */
extern bool    gLedOn[OUT_COUNT]; /* 每路是否吸合，下标 0~4 对应第1~5 路继电器 */
#endif

/* ---------------- 喷雾状态 ---------------- */
#if MIST_ENABLE
extern bool     gSpraying;
extern uint32_t gMistToggle;   /* 上次状态切换时间 */
extern uint32_t gSprayCount;   /* 累计喷雾次数 */
#endif

#endif  /* GH001_GLOBALS_H */
