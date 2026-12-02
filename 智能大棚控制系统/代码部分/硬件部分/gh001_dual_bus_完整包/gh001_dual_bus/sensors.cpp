/* =============================================================================
 *  sensors.cpp —— 传感器采集实现
 * ============================================================================= */

#include "sensors.h"
#include "serial_cmd.h"   /* 要先解析串口命令 */
#include "actuators.h"
#include "modbus.h"
#include "util.h"
#include "config.h"
#include "globals.h"

/* ---------------------------------------------------------------------------
 *  readGroup1 —— 采集总线1 上的三台传感器
 *
 *    地址1 光感   寄存器 2→直接就是读数（单位 lx）
 *    地址3 CO2    寄存器 0   单位 ppm
 *    地址4 风速   寄存器 0   风速×10（要除 WIND_SCALE）
 *                寄存器 1   风级（0~7）
 *
 *  结果写入：gLight / gCO2 / gWind / gWindLv
 *  成功标志：gLightOk / gCO2Ok / gWindOk / gWindLvOk
 *
 *  ★ 三台全成功才把 gFail1 清零；任一台失败就累加。
 *    连续多轮失败时 loop() 会打印排查建议。
 *
 *  ★ 每台之间 delay(60) 让总线稳定，避免连发导致设备来不及响应。
 *
 *  ★ 本函数静默执行，不做串口打印 —— 统一交给 report.cpp 输出。
 * --------------------------------------------------------------------------- */
/* ---------------------------------------------------------------------------
 *  readGroup1 —— 采集总线1 上的三台传感器
 *
 *  【功能】
 *    依次读取三台设备的寄存器，把结果换算后写入全局变量：
 *      地址1 光感  寄存器2 → gLight（lx），直接就是读数无需换算
 *      地址3 CO2   寄存器0 → gCO2（ppm），直接就是读数
 *      地址4 风速  寄存器0 → gWind = 原始值 / WIND_SCALE（m/s）
 *                   寄存器1 → gWindLv（风级 0~7）
 *    每台之间 delay(60) 让总线稳定，避免连发导致设备来不及响应。
 *    ★ 本函数「静默执行」不做串口打印，只更新全局变量与成功标志，
 *      统一由 report.cpp 输出，这样报表里数据与状态一一对应。
 *
 *  【参数】
 *    无。不接收任何输入，全部数据来自 485 总线。
 *
 *  【返回值】
 *    无（void）。结果通过全局变量传出：
 *      成功标志 gLightOk / gCO2Ok / gWindOk / gWindLvOk
 *      连续失败轮数 gFail1（三台全成功才清零，任一失败就累加）
 *
 *  ★ 副作用：修改 gLight gCO2 gWind gWindLv
 *            gLightOk gCO2Ok gWindOk gWindLvOk gFail1
 * --------------------------------------------------------------------------- */
void readGroup1() {
  uint16_t v = 0;
  uint8_t ok = 0;

  /* --- 光感 --- */
  if (readB1(LIGHT_ADDR, LIGHT_REG, v)) {
    gLight = (float)v;
    gLightOk = true;
    ok++;
  } else {
    gLight = 0;
    gLightOk = false;
  }
  delay(60);

  /* --- CO2 --- */
  if (readB1(CO2_ADDR, CO2_REG, v)) {
    gCO2 = v;
    gCO2Ok = true;
    ok++;
  } else {
    gCO2 = 0;
    gCO2Ok = false;
  }
  delay(60);

  /* --- 风速 --- */
  uint16_t ws = 0, wl = 0;
  bool wsOk = readB1(WIND_ADDR, WIND_SPEED_REG, ws);
  delay(60);
  bool wlOk = readB1(WIND_ADDR, WIND_LEVEL_REG, wl);
  if (wsOk) {
    gWind = (float)ws / WIND_SCALE;
    gWindLv = wl;
    gWindOk = true;
    ok++;
  } else {
    gWind = 0;
    gWindLv = 0;
    gWindOk = false;
  }
  gWindLvOk = wlOk;

  gFail1 = (ok == 3) ? 0 : (gFail1 + 1);
}

/* ---------------------------------------------------------------------------
 *  readGroup2 —— 采集总线2 上的温湿度
 *
 *    地址2 温湿度   寄存器 0 = 温度×10（TEMP_SCALE）
 *                  寄存器 1 = 湿度×10（HUMI_SCALE）
 *
 *  结果写入：gTemp（℃）/ gHumi（%RH）
 *  成功标志：gTempOk / gHumiOk
 *
 *  ★ 温湿度独占一条总线，这样即使它异常也不会影响总线1 的三台。
 * --------------------------------------------------------------------------- */
/* ---------------------------------------------------------------------------
 *  readGroup2 —— 采集总线2 上的温湿度传感器
 *
 *  【功能】
 *    读取同一台温湿度设备的两个寄存器：
 *      寄存器0 → gTemp = 原始值 / TEMP_SCALE（℃）
 *      寄存器1 → gHumi = 原始值 / HUMI_SCALE（%RH）
 *    两项之间 delay(60) 让总线稳定。
 *
 *  【参数】
 *    无。数据来自总线2（TXD→GPIO15、RXD→GPIO16、DE→GPIO3）。
 *
 *  【返回值】
 *    无（void）。结果通过全局变量传出：
 *      成功标志 gTempOk / gHumiOk
 *      连续失败轮数 gFail2（两项全成功才清零）
 *
 *  ★ 副作用：修改 gTemp gHumi gTempOk gHumiOk gFail2
 *
 *  ★ 温湿度独占一条总线，这样即使它异常也不会影响总线1 的三台。
 * --------------------------------------------------------------------------- */
void readGroup2() {
  uint16_t v = 0;
  uint8_t ok = 0;

  /* --- 温度 --- */
  if (readB2(TH_ADDR, TH_TEMP_REG, v)) {
    gTemp = (float)v / TEMP_SCALE;
    gTempOk = true;
    ok++;
  } else {
    gTemp = 0;
    gTempOk = false;
  }
  delay(60);

  /* --- 湿度 --- */
  if (readB2(TH_ADDR, TH_HUMI_REG, v)) {
    gHumi = (float)v / HUMI_SCALE;
    gHumiOk = true;
    ok++;
  } else {
    gHumi = 0;
    gHumiOk = false;
  }

  gFail2 = (ok == 2) ? 0 : (gFail2 + 1);
}


/* ---------------------------------------------------------------------------
 *  readSoil —— 采集土壤湿度（模拟量，与 485 无关）
 *
 *  硬件：电容式探头接GPIO4（ADC1_CH3），输出电压随含水量变化。
 *  ★ 必须接 ADC1（GPIO1~GPIO10）：
 *    ESP32-S3 的 ADC2（GPIO11~20）与 WiFi 共用，开WiFi 后不可用。
 *
 *  换算：pct = (SOIL_ADC_DRY - adc) * 100 / (SOIL_ADC_DRY - SOIL_ADC_WET)
 *    ★ DRY < WET 时公式自动得到「越湿读数越大」的结果，
 *      所以不用管传感器是哪种方向，只需填对两个标定值。
 *
 *  三种结果：
 *    正常     → gSoil = 百分比，gSoilOk = true
 *    饱和     → pct > 100 截到 100，gSoilSat = true（泡水时正常）
 *    异常     → pct < 0（比干燥点还高，多半探头悬空/引线断）
 *               gSoil = -1，gSoilOk = false
 *
 *  采样 32 次取平均，间隔 200µs，降低随机噪声。
 *
 *  标定方法：把 SOIL_CALIBRATE 改成 1 烧录，会持续打印实时 ADC/mV，
 *            探头擦干记 DRY、泡水记 WET，填回 config.h 再改回 0。
 * --------------------------------------------------------------------------- */
/* ---------------------------------------------------------------------------
 *  readSoil —— 采集土壤湿度（模拟量，与 485 无关）
 *
 *  【功能】
 *    1. 对 GPIO4（ADC1_CH3）连续采样 32 次取平均，间隔 200µs，降低噪声
 *    2. 按标定值换算成百分比
 *       公式：pct = (SOIL_ADC_DRY - adc) * 100 / (SOIL_ADC_DRY - SOIL_ADC_WET)
 *    3. 判断结果属于「正常/饱和/异常」三种情况
 *
 *    ★ 必须接 ADC1（GPIO1~GPIO10）：
 *      ESP32-S3 的 ADC2（GPIO11~20）与 WiFi 共用，开WiFi 后不可用。
 *    ★ 极性自动适应：当 DRY < WET 时公式自动得到「越湿读数越大」的结果，
 *      所以不用管传感器是哪种方向，只需填对两个标定值。
 *
 *  【参数】
 *    无。输入来自 analogRead(SOIL_ADC_PIN) 读取的 ADC 值。
 *
 *  【返回值】
 *    无（void）。三种结果都通过全局变量传出：
 *
 *      正常   gSoil = 百分比(0~100)，gSoilOk = true
 *      饱和   超过 100% 被截到 100，gSoilSat = true
 *             （泡水时属正常现象，不是故障）
 *      异常   低于 0%（比干燥点还高，多半探头悬空或引线断）
 *             gSoil = -1，gSoilOk = false
 *
 *  ★ 副作用：修改 gSoil gSoilOk gSoilSat gSoilAdc gSoilMv
 *
 *  标定方法：把 config.h 的 SOIL_CALIBRATE 改成 1 重新烧录，
 *            会持续打印实时 ADC/mV。探头擦干记下 DRY、
 *            完全泡水记下 WET，填回 config.h 后改回 0。
 * --------------------------------------------------------------------------- */
void readSoil() {
  /*多次采样求平均，降低随机噪声 */
#if SOIL_CALIBRATE
  /* ===== 标定模式：持续打印原始 ADC ===== */
  while (true) {
    uint32_t cs = 0;
    for (int i = 0; i < 16; i++) {
      cs += analogRead(SOIL_ADC_PIN);
      delayMicroseconds(200);
    }
    float ca = (float)cs / 16;
    Serial.print(F("  [标定] ADC = "));
    Serial.print(ca, 0);
    Serial.print(F("   ("));
    Serial.print(ca * 3300.0f / 4095.0f, 0);
    Serial.println(F(" mV)"));
    delay(500);
  }
#endif
  uint32_t sum = 0;
  const int N = 32;
  for (int i = 0; i < N; i++) {
    sum += analogRead(SOIL_ADC_PIN);
    delayMicroseconds(200);
  }
  float adc = (float)sum / N;
  float mv = adc * 3300.0f / 4095.0f;

  float span = (float)(SOIL_ADC_DRY - SOIL_ADC_WET);
  if (span == 0) span = 1;
  float pct = (float)(SOIL_ADC_DRY - adc) * 100.0f / span;

  bool saturated = false;
  if (pct > 100.0f) { pct = 100.0f; saturated = true; }

  if (pct < 0.0f) {
    /* 读数比干燥点还高 → 线路异常 */
    gSoil = -1.0f;
    gSoilOk = false;
    gSoilSat = false;
    return;
  }

  gSoil = pct;
  gSoilOk = true;
  gSoilSat = saturated;
  gSoilAdc = adc;
  gSoilMv = mv;
}

/* =============================================================================
 *  一次性采集全部：串口命令 → 各传感器 → 各执行器
 * ============================================================================= */
/* ---------------------------------------------------------------------------
 *  readAllSensors —— 一次采完全部传感器与执行器
 *
 *  【功能】
 *    按固定顺序调度所有采集与控制函数：
 *      1. readSerialCmd()串口命令（★必须最先执行）
 *      2. readGroup1()   总线1：光感 + CO2 + 风速
 *      3. readGroup2()   总线2：温湿度
 *      4. readSoil()     模拟量：土壤湿度
 *      5. readMist()     执行器：喷雾加湿器
 *      6. readLed()      执行器：LED 补光灯
 *      7. readRelay()    执行器：双路继电器
 *
 *    ★ 串口命令必须放最前面：用户在串口刚输入的 0~5 / r1 等指令，
 *      若排在后面执行就会被后续逻辑覆盖掉。
 *
 *  【参数】
 *    无。
 *
 *  【返回值】
 *    无（void）。所有结果通过全局变量传出，由 report.cpp 统一显示。
 * --------------------------------------------------------------------------- */
void readAllSensors() {
  readSerialCmd();   /* ★ 统一读串口命令（必须最先调用）*/
  readGroup1();      /* 总线1：光感 + CO2 + 风速 */
  readGroup2();      /* 总线2：温湿度 */
  readSoil();        /* 模拟量：土壤湿度 */
  readMist();        /* 执行器：喷雾加湿器 */
  readLed();         /* 执行器：LED 补光灯 */
  readRelay();       /* 执行器：双路继电器 */
}

/* =============================================================================
 *  总线体检（可选，只测电压不影响收发）
 *  测模块 RX 脚空闲电平：接近 100% 说明 485 芯片在工作
 * ============================================================================= */
/* ---------------------------------------------------------------------------
 *  checkBus2 —— 总线② 硬件体检（开机自检）
 *
 *  【功能】
 *    把模块② 的 RX 脚配成普通输入，采样 60 次统计空闲高电平比例，
 *    据此判断 485 芯片是否正常工作。★ 必须在 Bus2.begin() 之前调用：
 *    UART 一旦接管该引脚，digitalRead 读到的是外设状态而非真实电平，
 *    测出来的结果没有意义。
 *
 *  【参数】
 *    无。只检测 BUS2_RX_PIN（GPIO15）这一路。
 *
 *  【返回值】
 *    无（void）。检测结论直接打印到串口：
 *      ≥90%  485 芯片在工作 → 模块接线正常
 *      ≤20%  模块没把 RX 拉高 → 查 VCC / A-B 接反 / 模块损坏
 *      中间值  可能是干扰或接触不良
 * --------------------------------------------------------------------------- */
void checkBus2() {
  pinMode(BUS2_RX_PIN, INPUT);
  uint8_t high = 0;
  for (uint8_t i = 0; i < 60; i++) {
    if (digitalRead(BUS2_RX_PIN)) high++;
    delayMicroseconds(200);
  }
  uint16_t pct = (uint16_t)high * 100 / 60;
  Serial.print(F("[总线2体检] 模块② RX(GPIO15) 空闲高电平 = "));
  Serial.print(pct);
  Serial.println(F(" %"));
  if (pct >= 90)      Serial.println(F("     [OK] 模块② 的 485 芯片在工作"));
  else if (pct <= 20) Serial.println(F("     [X] 没供电 / A-B接反 / 模块损坏 / TXD-RXD接反"));
  else                Serial.println(F("     [?] 电平跳变，干扰或接触不良"));
}
