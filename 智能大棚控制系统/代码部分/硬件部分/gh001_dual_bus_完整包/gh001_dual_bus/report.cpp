/* =============================================================================
 *  report.cpp —— 串口统一报表实现
 * ============================================================================= */
#include "report.h"
#include "config.h"
#include "globals.h"
#include "data.h"
#include "util.h"
#include "mqtt_cmd.h"
#include "actuators.h"   /* ★ ledModeName() 声明在这里，必须包含 */

/* =============================================================================
 *  串口统一报表：采集数据 + 开关状态 + 上报数据
 *  用「表项结构体 + 循环」输出，比逐行手写省一半代码
 * ============================================================================= */

/* ---------------------------------------------------------------------------
 *  printReport —— 打印一整屏统一报表
 *
 *  【功能】
 *    每轮采集结束时调用一次，分四段输出：
 *      一、采集数据   分总线1 / 总线2 / 模拟量三组，
 *                   每项带 [OK] 或 [X] 标记，失败时给出排查方向
 *      二、开关状态   喷雾 / LED / 继电器1 / 继电器2 四项，
 *                   含GPIO 实际电平、模式、累计次数、PWM 值
 *      三、上报数据   Topic + JSON 全文 + MQTT 发送成功/失败
 *      四、可用命令   列出全部串口命令提示
 *
 *    ★ 各采集与控制函数都设计为「静默执行」，只更新全局变量，
 *      所有打印集中在这里，保证数据与显示一一对应，不会错位。
 *
 *  【参数】
 *    无。全部数据来自各采集函数写入的全局变量。
 *
 *  【返回值】
 *    无（void）。纯输出函数，不修改任何全局状态。
 *
 *  ★ 副作用：只写串口输出，不改变硬件状态。
 * --------------------------------------------------------------------------- */
void printReport(void) {
  char ts[24];
  char t1[24], t2[32];
  getBeijingTime(ts, sizeof(ts));

  Serial.println();
  Serial.println(F("================================================================"));
  Serial.print(F("  温室采集报表   "));
  Serial.println(ts);
  Serial.println(F("================================================================"));

  /* ---------- 一、采集数据 ---------- */
  Serial.println(F("  一、采集数据"));
  Serial.println(F("  ------------------------------------------------------------"));
  Serial.println(F("  [485总线1]  RX=18 TX=17 DE=2"));

  /* 光照 */
  Serial.print(F("  光照      "));
  if (gLightOk) {
    snprintf(t1, sizeof(t1), "%-7.0f", gLight);
    Serial.print(F("[OK] "));
    Serial.print(t1);
    Serial.println(F(" lx"));
  } else {
    Serial.println(F("[ X ] 读取失败 → 检查地址1 / A-B / 共地"));
  }

  /* CO2 */
  Serial.print(F("  CO2       "));
  if (gCO2Ok) {
    snprintf(t1, sizeof(t1), "%u", (unsigned)gCO2);
    Serial.print(F("[OK] "));
    Serial.print(t1);
    Serial.println(F(" ppm"));
  } else {
    Serial.println(F("[ X ] 读取失败 → 检查地址3 / 12V供电 / 黑线共地"));
  }

  /* 风速 */
  Serial.print(F("  风速      "));
  if (gWindOk) {
    snprintf(t1, sizeof(t1), "%.1f", gWind);
    Serial.print(F("[OK] "));
    Serial.print(t1);
    if (gWindLvOk) {
      snprintf(t2, sizeof(t2), "  风级 %u 级", (unsigned)gWindLv);
      Serial.print(t2);
    }
    Serial.println(F(" m/s"));
  } else {
    Serial.println(F("[ X ] 读取失败 → 检查地址4 / 12V供电 / 黑线共地"));
  }

  Serial.println(F("  [485总线2]  RX=15 TX=16 DE=3"));
  Serial.print(F("  温度      "));
  if (gTempOk) {
    snprintf(t1, sizeof(t1), "%.1f", gTemp);
    Serial.print(F("[OK] "));
    Serial.print(t1);
    Serial.println(F(" ℃"));
  } else {
    Serial.println(F("[ X ] 读取失败 → 检查地址2 / TXD-RXD是否接反"));
  }
  Serial.print(F("  湿度      "));
  if (gHumiOk) {
    snprintf(t1, sizeof(t1), "%.1f", gHumi);
    Serial.print(F("[OK] "));
    Serial.print(t1);
    Serial.println(F(" %RH"));
  } else {
    Serial.println(F("[ X ] 读取失败"));
  }

  Serial.println(F("  [模拟量] ADC1  GPIO4"));
  Serial.print(F("  土壤湿度  "));
  if (gSoilOk) {
    snprintf(t1, sizeof(t1), "%.1f", gSoil);
    Serial.print(F("[OK] "));
    Serial.print(t1);
    Serial.print(F(" %"));
    if (gSoilSat) Serial.print(F(" (饱和)"));
    Serial.print(F("   ADC="));
    Serial.print(gSoilAdc, 0);
    Serial.print(F(" ("));
    Serial.print(gSoilMv, 0);
    Serial.println(F("mV)"));
  } else {
    Serial.println(F("[ X ] 读数异常偏高 → 检查探头是否悬空/引线"));
  }

  /* ---------- 二、四个开关状态 ---------- */
  Serial.println(F("  ------------------------------------------------------------"));
  Serial.println(F("  二、开关状态"));

  Serial.print(F("  喷雾加湿  "));
#if MIST_ENABLE
  Serial.print(gSpraying ? F("[开]") : F("[关]"));
  Serial.print(F("  GPIO39="));
  Serial.print(digitalRead(MIST_PIN));
  Serial.print(F("  受控  累计 "));
  Serial.print(gSprayCount);
  Serial.println(F(" 次"));
  Serial.print(F("  累计 "));
  Serial.print(gSprayCount);
  Serial.println(F(" 次"));
#else
  Serial.println(F("[已禁用] MIST_ENABLE=0"));
#endif

  Serial.print(F("  补光灯    "));
#if LED_ENABLE
  {
    static const uint8_t kPins[OUT_COUNT] = OUT_PINS;
    Serial.print(F("亮 "));
    Serial.print(gLedLevel);
    Serial.print(F("/"));
    Serial.print(OUT_COUNT);
    Serial.print(F(" 颗   ["));
    for (uint8_t i = 0; i < OUT_COUNT; i++) {
      Serial.print(gLedOn[i] ? F("■") : F("□"));   /* ■=亮 □=灭 */
      Serial.print(F("GPIO"));
      Serial.print(kPins[i]);
      Serial.print(digitalRead(kPins[i]) ? F("=1 ") : F("=0 "));
    }
    Serial.print(F("]  模式 "));
    Serial.println(ledModeName(LED_MODE));
  }
#else
  Serial.println(F("[已禁用] LED_ENABLE=0"));
#endif

  Serial.print(F("  继电器1   "));
#if RELAY_ENABLE
  Serial.print(gRelay1On ? F("[通]") : F("[断]"));
  Serial.print(F("  GPIO38="));
  Serial.print(digitalRead(RELAY1_PIN));
  Serial.println(F("  (高电平通路)"));
#else
  Serial.println(F("[已禁用] RELAY_ENABLE=0"));
#endif

  Serial.print(F("  继电器2   "));
#if RELAY_ENABLE
  Serial.print(gRelay2On ? F("[通]") : F("[断]"));
  Serial.print(F("  GPIO41="));
  Serial.print(digitalRead(RELAY2_PIN));
  Serial.println(F("  (高电平通路)"));
#else
  Serial.println(F("[已禁用] RELAY_ENABLE=0"));
#endif

  /* ---------- 三、上报数据 ---------- */
  Serial.println(F("  ------------------------------------------------------------"));
  Serial.println(F("  三、上报数据"));
  char payload[320];
  buildJson(payload, sizeof(payload));
  Serial.print(F("  Topic : "));
  Serial.println(MQTT_TOPIC);
  Serial.print(F("  JSON  : "));
  Serial.println(payload);
#if WIFI_ENABLED
  if (mqtt.connected()) {
    Serial.print(F("  状态 : MQTT 已连接 "));
    /* ★ 推送间隔是 2 秒，而报表每秒打印一次。
       所以必须区分「本轮没到推送时间」和「到点了但发送失败」——
       否则非推送轮会一直显示上一次的 [发送成功]，让人误以为每秒都在发。 */
    if (gPushThisRound) {
      Serial.print(gMqttSent ? F("[本轮发送成功]") : F("[本轮发送失败]"));
    } else {
      Serial.print(F("[本轮未到推送时间]"));
    }
    Serial.print(F("   服务器 "));
    Serial.print(MQTT_SERVER);
    Serial.print(F(":"));
    Serial.print(MQTT_PORT);
    Serial.print(F("   推送间隔 "));
    Serial.print(MQTT_PUSH_INTERVAL_MS / 1000);
    Serial.println(F(" 秒"));
  } else {
    Serial.println(F("  状态 : MQTT 未连接 → 检查 WiFi 信号或服务器地址"));
  }
#else
  Serial.println(F("  状态 : WiFi 已关闭（WIFI_ENABLED=0），仅本地采集不上报"));
#endif

  /* ---------- 四、串口命令 ---------- */
  Serial.println(F("  ------------------------------------------------------------"));
  Serial.println(F("  四、可用命令"));
  Serial.println(F("    0关闭 1~5=LED 亮度档位  20/40/60/80/100%"));
  Serial.println(F("    r1 r0          继电器1 通 / 断"));
  Serial.println(F("    r2 r3          继电器2 通 / 断"));
  Serial.println(F("    p / o          喷雾 开 / 关"));
  Serial.println(F("    r9             两个继电器全部断开"));
  /* 与 status 主题一致：light 报档位 0~5，其余报 0/1 */
  Serial.print(F("    device 状态: window="));
  Serial.print(gDevState[DEV_WINDOW] ? 1 : 0);
  Serial.print(F(" heat="));
  Serial.print(gDevState[DEV_HEAT] ? 1 : 0);
  Serial.print(F(" light="));
  Serial.print(gDevState[DEV_LIGHT] ? gLedLevel : 0);
  Serial.print(F("(档位0~5)"));
  Serial.print(F(" pump="));
  Serial.println(gDevState[DEV_PUMP] ? 1 : 0);
  Serial.println(F("================================================================"));
}
