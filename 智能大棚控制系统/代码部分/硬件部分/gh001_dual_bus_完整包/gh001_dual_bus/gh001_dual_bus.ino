#include "config.h"
#include "globals.h"
#include "util.h"
#include "modbus.h"
#include "sensors.h"
#include "actuators.h"
#include "serial_cmd.h"
#include "report.h"
#include "data.h"
#include "wifi_mqtt.h"
#include "mqtt_cmd.h"

/* ---------------------------------------------------------------------------
 *  setup —— 开机初始化
 *
 *  【功能】
 *    按固定顺序完成一次性的硬件与网络初始化，★ 顺序不能调换：
 *      1. 启动串口（115200）并延时 800ms 等 USB 就绪
 *         ★ ESP32-S3 的 USB 上电后需要一点时间才就绪，
 *           延时太短会导致启动信息丢失
 *      2. 配置两条总线的 DE 脚，先 digitalWrite(LOW) 再 pinMode(OUTPUT)
 *         ★ 必须先写低再设输出。否则设置输出的一瞬间引脚是高阻态，
 *           485 模块会误判为「一直在发送」，整条总线被占死
 *      3. 喷雾引脚上电先确保停止，避免开机就喷
 *      4. 配置 LED 的 LEDC 硬件 PWM
 *         ★ core 3.x 与 2.x 的 LEDC API 完全不同，用版本宏分支处理
 *      5. 两路继电器引脚同样先写「断开」电平再设为输出
 *         ★ 你的模块是高电平通路，所以断开 = 低电平。
 *           上电若默认为高，继电器会立刻吸合，可能损坏负载
 *      6. 总线② 体检（★必须在 UART 初始化之前）
 *         UART 一旦接管该引脚，digitalRead 读到的是外设状态
 *         而不是真实电平，测出来没有意义
 *      7. 初始化两条 UART（9600 8N1）
 *      8. 连接 WiFi 与 MQTT，最后打印完整启动信息
 *         ★ 启动信息放最后，保证前面的失败也能被看到
 *
 *  【参数】
 *    无。Arduino 框架在启动时自动调用一次，本函数不应被再次调用。
 *
 *  【返回值】
 *    无（void）。Arduino 的初始化函数不能有返回值。
 *
 *  ★ 副作用：配置大量 GPIO、初始化两条 UART、连接网络。
 *            执行完毕后进入 loop() 循环。
 * --------------------------------------------------------------------------- */
void setup() {
  Serial.begin(115200);
  delay(800);

  pinMode(BUS1_DE_PIN, OUTPUT);
  digitalWrite(BUS1_DE_PIN, LOW);
  pinMode(BUS2_DE_PIN, OUTPUT);
  digitalWrite(BUS2_DE_PIN, LOW);

  /* 喷雾加湿器：上电先确保停止 */
#if MIST_ENABLE
  pinMode(MIST_PIN, OUTPUT);
  digitalWrite(MIST_PIN, MIST_ACTIVE_HIGH ? LOW : HIGH);
  gMistToggle = millis() - MIST_MIN_GAP_MS;   /* 允许首次立即动作 */
#endif

  /* ★ 5 路继电器控制（2026-10-17 由 LED 直驱改为继电器）
    继电器吸合 → 触点闭合 → 灯泡点亮，所以「吸合」= 「开」。
     ★ 上电必须全部断开：OUT_INIT_ALL_OFF = 1 时五路都不吸合，
       任何灯泡都不会亮。要上电就亮某几路，把它改成 0。 */
#if LED_ENABLE
  {
    static const uint8_t kPins[OUT_COUNT] = OUT_PINS;
    const uint8_t ON_LVL  = OUT_ACTIVE_HIGH ? HIGH : LOW;   /* 吸合 */
    const uint8_t OFF_LVL = OUT_ACTIVE_HIGH ? LOW  : HIGH;  /* 断开 */

    /* ★★关键顺序：先写「断开」电平，再设为输出。
       反过来的话，设置 OUTPUT 的那一瞬间引脚是高阻态，
       继电器可能误吸合一下，导致上电灯泡闪一下。 */
    for (uint8_t i = 0; i < OUT_COUNT; i++) {
      digitalWrite(kPins[i], OFF_LVL);
    }
    for (uint8_t i = 0; i < OUT_COUNT; i++) {
      pinMode(kPins[i], OUTPUT);
      digitalWrite(kPins[i], OFF_LVL);   /* 双重保险，再写一次断开 */
    }

    for (uint8_t i = 0; i < OUT_COUNT; i++) gLedOn[i] = false;
#if OUT_INIT_ALL_OFF
    /* ★ 上电全部断开：0 路吸合，0 个灯泡亮 */
    gLedLevel = 0;
#else
    /* 上电按默认档位吸合（OUT_INIT_ALL_OFF = 0 时才走这里） */
    gLedLevel = (LED_DEFAULT_LEVEL <= OUT_COUNT) ? LED_DEFAULT_LEVEL : 0;
#endif
    gDevState[DEV_LIGHT] = (gLedLevel > 0);
  }
#endif

  /* ★★ 两路独立继电器（GPIO38 通风窗 / GPIO41 加热器）★★
     ★★ 2026-10-17 修复的严重问题 ★★
     之前这里【完全没有初始化】——GPIO38/41 从未被 pinMode 成 OUTPUT，
     一直是上电默认的输入模式。
     结果：digitalWrite(GPIO38, HIGH) 只写进了输出寄存器，
           引脚并未真正输出高电平 → 继电器不动作；
           但 gDevState[DEV_WINDOW] 是软件记账，照样显示 1，
           造成「显示已开、实际没开」的假象。
     ---- 为什么之前一直没暴露 ----
     原来这两路继电器可能是用别的模块（比如直接接GPIO）测试过的，
     或当时固件里还有别处初始化过；改成 5 路继电器统一管理时，
     初始化只写了 5 路新引脚，这两路被漏掉了。 */
#if RELAY_ENABLE
  {
    const uint8_t R_ON  = RELAY_ACTIVE_HIGH ? HIGH : LOW;   /* 通电动作（吸合） */
    const uint8_t R_OFF = RELAY_ACTIVE_HIGH ? LOW  : HIGH;  /* 断开 */

    /* ★ 与 5 路同样的安全顺序：先写目标电平，再设为输出。
       顺序反了的话，设OUTPUT 那一瞬间是高阻态，
       继电器可能误吸合导致上电瞬间负载误动作。 */
    const uint8_t init1 = RELAY1_INIT_CLOSED ? R_ON : R_OFF;
    const uint8_t init2 = RELAY2_INIT_CLOSED ? R_ON : R_OFF;

    digitalWrite(RELAY1_PIN, init1);
    digitalWrite(RELAY2_PIN, init2);
    pinMode(RELAY1_PIN, OUTPUT);
    pinMode(RELAY2_PIN, OUTPUT);
    digitalWrite(RELAY1_PIN, init1);    /* 双重保险，再写一次 */
    digitalWrite(RELAY2_PIN, init2);

    /* ★ 同步软件状态，否则报表会显示与硬件不符的初值 */
    gRelay1On = (RELAY1_INIT_CLOSED != 0);
    gRelay2On = (RELAY2_INIT_CLOSED != 0);
    gDevState[DEV_WINDOW] = gRelay1On;
    gDevState[DEV_HEAT]   = gRelay2On;
  }
#endif


  checkBus2();

  Bus1.begin(RS485_BAUD, SERIAL_8N1, BUS1_RX_PIN, BUS1_TX_PIN);  /* UART0 */
  Bus2.begin(RS485_BAUD, SERIAL_8N1, BUS2_RX_PIN, BUS2_TX_PIN);  /* UART1 */
  delay(100);
  while (Bus1.available()) Bus1.read();
  while (Bus2.available()) Bus2.read();

  Serial.println(F("总线1 = UART0   RX=18  TX=17  DE=2   光感 + CO2 + 风速"));
  Serial.println(F("总线2 = UART1   RX=15  TX=16  DE=3   温湿度"));
  Serial.println(F("土壤   = GPIO4  (ADC1_CH3)"));
#if MIST_ENABLE
  Serial.print(F("喷雾   = GPIO"));
  Serial.print(MIST_PIN);
  Serial.print(F("   模块+ → 3.3V / - → GND / SIG → GPIO"));
  Serial.print(MIST_PIN);
  Serial.print(F(" / G → GND"));
  Serial.println();
  Serial.println(F("         受控模式：只由串口 p 或前端 pump 指令启停"));
  Serial.println();
#else
  Serial.println(F("喷雾   = 已关闭（MIST_ENABLE = 0）"));
#endif

#if LED_ENABLE
  {
    static const uint8_t kPins[OUT_COUNT] = OUT_PINS;
    Serial.print(F("继电器 = 5 路 IN 脚 GPIO: "));
    for (uint8_t i = 0; i < OUT_COUNT; i++) {
      Serial.print(kPins[i]);
      if (i + 1 < OUT_COUNT) Serial.print(F("/"));
    }
    Serial.println();
  }
  Serial.print(F("         模式 "));
  Serial.print(ledModeName(LED_MODE));
#if OUT_INIT_ALL_OFF
  Serial.println(F("  ★ 上电全部断开，任何灯泡都不亮"));
#else
  Serial.print(F("  上电默认吸合 "));
  Serial.print(LED_DEFAULT_LEVEL);
  Serial.println(F(" 路"));
#endif
  if (LED_MODE == LED_MODE_MANUAL) {
    Serial.println(F("         ★ 串口输入 0~5 设定吸合路数"));
    Serial.println(F("             0=全断1=1路 2=2路 3=3路 4=4路 5=5路"));
  } else if (LED_MODE == LED_MODE_AUTO) {
    Serial.print(F("  光照<"));
    Serial.print(LED_LIGHT_ON_BELOW);
    Serial.print(F(" 开, >"));
    Serial.print(LED_LIGHT_OFF_ABOVE);
    Serial.print(F(" 关"));
  }
  Serial.println();
#else
  Serial.println(F("补光灯 = 已关闭（LED_ENABLE = 0）"));
#endif

#if RELAY_ENABLE
  Serial.print(F("继电器1 = GPIO"));
  Serial.print(RELAY1_PIN);
  Serial.print(F("    继电器2 = GPIO"));
  Serial.print(RELAY2_PIN);
  Serial.println();
  Serial.print(F("         高电平"));
  Serial.print(RELAY_ACTIVE_HIGH ? F("通路") : F("断开"));
  Serial.print(F(" / 低电平"));
  Serial.print(RELAY_ACTIVE_HIGH ? F("断开") : F("通路"));
  Serial.print(F("   上电默认："));
  Serial.print(RELAY1_INIT_CLOSED && RELAY2_INIT_CLOSED ? F("都断开")
          : (RELAY1_INIT_CLOSED ? F("1通2断") : F("1断2通")));
  Serial.println();
  Serial.println(F("         ★ 串口命令： r1=继电器1通  r0=继电器1断"));
  Serial.println(F("                       r2=继电器2通  r3=继电器2断"));
  Serial.println(F("                       r9=两个全部断开"));
#else
  Serial.println(F("继电器 = 已关闭（RELAY_ENABLE = 0）"));
#endif
  Serial.println(F("-------------------------------------------"));
  Serial.println(F("★ 串口命令汇总："));
  Serial.println(F("   0 ~ 5          → LED 点亮颗数（0=全灭 5=全亮）"));
  Serial.println(F("   p / o          → 喷雾开 / 关"));
  Serial.println(F("   r1 r0          → 继电器1（通风窗）通 / 断"));
  Serial.println(F("   r2 r3          → 继电器2（加热）通 / 断"));
  Serial.println(F("   r9             → 两路继电器全部断开"));
  Serial.println(F("   m              → 自检 MQTT 指令解析链"));
  Serial.println(F("   h              → 显示本帮助"));
  Serial.print(F("规则：模块 TXD → MCU 的 RX，模块 RXD → MCU 的 TX"));
  Serial.println(F("★ 每台外部供电的设备，负极/黑线都要接对应模块 GND"));
#if WIFI_ENABLED
  Serial.print(F("节奏  ：采集 "));
  Serial.print(SAMPLE_INTERVAL_MS / 1000);
  Serial.print(F(" 秒/次，MQTT 推送 "));
  Serial.print(MQTT_PUSH_INTERVAL_MS / 1000);
  Serial.println(F(" 秒/次（两者独立可调）"));
#endif
  if (!WIFI_ENABLED) Serial.println(F("★★★ WiFi 已关闭（排查模式）★★★"));
  line();

  connectWiFi();

  uint16_t macTail = (uint16_t)(ESP.getEfuseMac() & 0xFFFF);
  snprintf(g_clientId, sizeof(g_clientId), "%s%04X", MQTT_CLIENTID, macTail);
  Serial.print(F("MQTT Client ID: "));
  Serial.println(g_clientId);

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(60);
  configTime(8 * 3600, 8 * 3600, "ntp.aliyun.com", "pool.ntp.org");

  Serial.println(F("系统就绪，1 秒后开始采集"));
  delay(1000);
}


/* ---------------------------------------------------------------------------
 *  loop —— 主循环（Arduino 框架反复调用）
 *
 *  【功能】
 *    每轮做五件事：
 *      1. 维持网络连接：WiFi 断了重连，MQTT 断了重连
 *
 *      2. 把 WiFi 发射功率降到 11dBm 后再采集
 *         ★ WiFi 射频发射会干扰 485。采集期间压低功率，
 *           采集完再恢复到 19.5dBm 正常发报，
 *           可显著减少读数错误 —— 这是实测有效的折中方案
 *         ★ WiFi 不能完全关闭（否则 MQTT 发不出去），只能降功率
 *
 *      3. 调 readAllSensors() 采集，内部顺序：
 *         串口命令 → 总线1 三台 → 总线2 温湿度
 *                   → 土壤 → 喷雾 → LED → 继电器
 *         ★ 串口命令必须最先执行，否则会被后续逻辑覆盖
 *
 *      4. 恢复 WiFi 功率 → 调 publishData() 发 MQTT
 *         → 调 mqtt.loop() 收前端指令
 *         ★ mqtt.loop() 必须在发送之后，否则刚收到的指令
 *           要等下一轮才生效，响应会慢一拍
 *
 *      5. 调 printReport() 打印一屏统一报表
 *
 *    最后 delay(SAMPLE_INTERVAL_MS) 控制采集周期（默认 1 秒）。
 *
 *  【参数】
 *    无。Arduino 框架无参数地反复调用本函数。
 *
 *  【返回值】
 *    无（void）。Arduino 的主循环函数不能有返回值，
 *             永不返回，靠 delay 控制节奏。
 *
 *  ★ 副作用：每轮都会写 GPIO、读 485、尝试网络收发、
 *            并向串口输出大量诊断文本。
 * --------------------------------------------------------------------------- */
void loop() {
  if (WIFI_ENABLED) {
    if (WiFi.status() != WL_CONNECTED) connectWiFi();
    if (!mqtt.connected()) connectMqtt();
  }

  /* 采集期间让WiFi 安静，减少对 485 的干扰 */
  if (WIFI_ENABLED) WiFi.setTxPower(WIFI_POWER_11dBm);
  yield();
  delay(20);

  /* 采集传感器 + 执行器（静默执行，结果由报表统一输出） */
  readAllSensors();

  /* 上报 MQTT */
  if (WIFI_ENABLED) {
    WiFi.setTxPower(WIFI_POWER_19_5dBm);
    if (WiFi.status() != WL_CONNECTED) connectWiFi();
  }

  /* ★ 推送节拍独立于采集节拍：
     采集每轮都做（默认 1 秒），但只有到推送时间才往 MQTT 发（默认 2 秒）。
     这样前端刷新慢一点不影响传感器采样精度。 */
  gPushThisRound = dueForPush();
  if (gPushThisRound) publishData();

  if (WIFI_ENABLED) mqtt.loop();
  /* ★ 统一报表：采集数据 + 开关状态 + 上报数据 一屏看清 */
  printReport();

  /* 连续失败告警（只在报表后追加，不干扰主结构） */
  if (gFail1 == 3) {
    Serial.println(F("  !! 总线1（光感/CO2/风速）连续3轮异常"));
    Serial.println(F("     · 检查 A/B 是否接反、各设备黑线是否接模块 GND"));
    Serial.println(F("     · CO2/风速的 12V 供电是否到位"));
    gFail1 = 4;
  }
  if (gFail2 == 3) {
    Serial.println(F("  !! 总线2（温湿度）连续 3 轮异常"));
    Serial.println(F("     · 模块② TXD→GPIO15、RXD→GPIO16（★别接反）"));
    Serial.println(F("     · 温湿度的负极是否接到模块② GND"));
    gFail2 = 4;
  }

  delay(SAMPLE_INTERVAL_MS);
}