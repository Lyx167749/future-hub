/* =============================================================================
 *  globals.cpp —— 全局变量的实体定义
 * ============================================================================= */
#include "globals.h"
#include <ArduinoJson.h>

/* ---------------- 串口对象 ----------------
   总线1 → UART0，总线2 → UART1（ESP32-S3 只有这两个）*/
HardwareSerial Bus1(0);
HardwareSerial Bus2(1);

/* ---------------- 485 接收缓冲 ---------------- */
uint8_t  buf1[128];
uint16_t len1 = 0;
uint8_t  buf2[128];
uint16_t len2 = 0;

/* ---------------- 采集结果 ---------------- */
float    gLight = 0, gTemp = 0, gHumi = 0, gWind = 0, gSoil = 0;
uint16_t gCO2 = 0, gWindLv = 0;
float    gPh = PH_PLACEHOLDER;

/* 每项读取是否成功 */
bool gLightOk = false, gCO2Ok = false, gWindOk = false;
bool gWindLvOk = false, gTempOk = false, gHumiOk = false;
bool gSoilOk = false, gSoilSat = false;
float gSoilAdc = 0, gSoilMv = 0;

uint8_t gFail1 = 0, gFail2 = 0;

/* ---------------- 网络 ---------------- */
WiFiClient net;
PubSubClient mqtt(net);
char     g_clientId[40] = MQTT_CLIENTID;
bool     gMqttSent = false;
bool     gCmdSubOk = false;

/* 上次推送的时刻。用 millis() 的差值判断是否该推送，
   ★ 不能用「每 N 轮」的方式 —— 采集间隔变了推送节奏就跟着乱。 */
uint32_t gLastPushMs = 0;
bool     gPushThisRound = false;

/* 四个设备的真实开关状态 */
bool gDevState[DEV_COUNT] = {false, false, false, false};

/* ---------------- 继电器状态 ---------------- */
#if RELAY_ENABLE
bool gRelay1On = false;
bool gRelay2On = false;
#endif

/* ---------------- LED 补光灯状态（5 路独立控制）---------------- */
#if LED_ENABLE
uint8_t gLedLevel   = 3;          /* 上电默认亮 3 颗 */
bool    gLedUserSet = false;
bool    gLedOn[OUT_COUNT] = {false, false, false, false, false};
#endif

/* ---------------- 喷雾状态 ---------------- */
#if MIST_ENABLE
bool     gSpraying   = false;
uint32_t gMistToggle = 0;
uint32_t gSprayCount = 0;
#endif
