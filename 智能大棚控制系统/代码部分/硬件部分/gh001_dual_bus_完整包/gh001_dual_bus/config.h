
#ifndef GH001_CONFIG_H
#define GH001_CONFIG_H

#define BUS1_RX_PIN   18       /* 模块① TXD 接这里 */
#define BUS1_TX_PIN   17       /* 模块① RXD 接这里 */
#define BUS1_DE_PIN    2       /* 模块① DE  接这里 */

/* --- 总线2：温湿度（新加的一路） --- */
#define BUS2_RX_PIN   15       /* 模块② TXD 接这里 */
#define BUS2_TX_PIN   16       /* 模块② RXD 接这里 */
#define BUS2_DE_PIN    3       /* 模块② DE  接这里 */

/* --- 总线1 上的设备 --- */
#define LIGHT_ADDR     1
#define LIGHT_REG      2
#define CO2_ADDR       3
#define CO2_REG        0
#define WIND_ADDR      4
#define WIND_SPEED_REG 0
#define WIND_LEVEL_REG 1

/* --- 总线2 上的设备 --- */
#define TH_ADDR        2
#define TH_TEMP_REG    0
#define TH_HUMI_REG    1

#define RS485_BAUD        9600
#define SOIL_ADC_PIN      4          /* GPIO4 = ADC1_CH3 */

#define SOIL_CALIBRATE     0          /* 改 1 进入标定模式 */
#define SOIL_ADC_DRY      3150        /* 实测：探头悬空/ 最干 */
#define SOIL_ADC_WET      1250        /* 实测：完全泡水 ≈ 饱和 */

#define TEMP_SCALE        10.0f
#define HUMI_SCALE        10.0f
#define WIND_SCALE        10.0f
#define PH_PLACEHOLDER    6.8

#define SAMPLE_INTERVAL_MS 1000

/* MQTT 推送间隔（毫秒）
 * ★ 与 SAMPLE_INTERVAL_MS 是两回事：
 *   SAMPLE_INTERVAL_MS  = 整个 loop 的节奏（采集 + 串口报表），当前 1 秒
 *   MQTT_PUSH_INTERVAL_MS = 只控制「多久往 MQTT 推一次」，当前 2 秒
 *   两者关系：必须【大于或等于】SAMPLE_INTERVAL_MS，
 *             否则每轮都会满足推送条件，间隔会退化成采集间隔。
 *   好处：前端刷新慢一点能省流量，而传感器采样精度不受影响。 */
#define MQTT_PUSH_INTERVAL_MS 2000
#define REG_RETRY_TIMES   3

/* 时序 */
#define T_BEFORE_TX_US    500
#define T_AFTER_FLUSH_US  500
#define T_AFTER_DE_LOW_MS 1
#define RX_TIMEOUT        800UL

/* 网络 */
#define WIFI_SSID     "307"
#define WIFI_PASSWORD "1234567890"
#define MQTT_SERVER   "broker.emqx.io"
#define MQTT_PORT     1883
#define MQTT_USER     ""
#define MQTT_PASS     ""
#define MQTT_TOPIC    "greenhouse/gh001/data"

/* --- 前端联动：订阅指令 + 发布状态 --- */
#define MQTT_CMD_TOPIC   "greenhouse/gh001/cmd"   /* 订阅：前端下发指令 */
#define MQTT_STATUS_TOPIC "greenhouse/gh001/status" /* 发布：设备真实状态 */
#define MQTT_CLIENTID "gh001_esp32s3_"
#define DEVICE_ID     "gh001"

#define WIFI_ENABLED  1                /* 改 0 可关闭 WiFi 排查干扰 */

#define MIST_ENABLE       1           /* 改 0 关闭喷雾 */
#define MIST_PIN          39          /* 模块 SIG 接这里 */
#define MIST_ACTIVE_HIGH  1           /* 1=高电平喷雾，0=低电平喷雾 */

#define MIST_MIN_GAP_MS   3000UL      /* 两次喷雾最小间隔，防雾化片频繁启停 */

#define LED_ENABLE        1            /* 改 0 关闭补光灯功能 */

/*================================================================================
 * ★★ LED 补光灯：5 路独立控制（GPIO 数字输出，不再用 PWM 调光）★★
 *
 *  【控制逻辑】
 *    串口输入 0~5，或前端下发 {"device":"light","state":x}：
 *      x = 0 → 5 颗全灭
 *      x = 1 → 只亮第 1 颗
 *      x = 2 → 亮前 2 颗
 *      ...
 *      x = 5 → 5 颗全亮
 *    ★ 永远从第 1 颗开始顺序点亮，不会出现中间亮两头不亮。
 *    ★ 超过 5 钳位到 5，负数钳位到 0。
 *
 *  【接线：每一路都是：GPIO → 限流电阻 → LED 阳极 → LED 阴极 → GND】
 *    GPIO40 ──[220Ω]── LED1 阳极    LED1 阴极 ── GND
 *    GPIO7  ──[220Ω]── LED2 阳极    LED2 阴极 ── GND
 *    GPIO8  ──[220Ω]── LED3 阳极    LED3 阴极 ── GND
 *    GPIO9  ──[220Ω]── LED4 阳极    LED4 阴极 ── GND
 *    GPIO10 ──[220Ω]── LED5 阳极    LED5 阴极 ── GND
 *
 *  【★★ 限流电阻绝对不能省略 ★★】
 *    不接电阻时电流由 GPIO 内部输出电阻（约 0.3Ω）决定：
 *      白光 LED（Vf≈3.0V）在 3.3V 下只剩 0.3V 压差
 *      → 电流 ≈ 1000mA，是绝对上限 40mA 的 25 倍
 *      → ★ 芯片瞬间发热、PWM 一开就可能永久损坏★
 *
 *  【电阻怎么选】电流 = (3.3V - LED的Vf) / 电阻
 *    红色/黄绿 Vf≈2.0V → 220Ω 约 6mA（够亮，推荐）
 *    白色/蓝色 Vf≈3.0V → 100Ω 约 3mA（偏暗）
 *    ★ 白光在 3.3V 下偏暗是物理限制（3.3V 只比 Vf 高 0.3V），
 *      不是代码问题。想要白光够亮必须用外部电源 + MOS 管。
 *
 *  【★ 若要用外部电源带更多 LED ★】
 *    GPIO 绝对不能接 4.8V/5V 或 LED 灯串（最高只耐 3.3V）。
 *    必须加 MOS 管做低边开关：
 *      外部电源正 → LED 阳极（可串联多颗）
 *      LED 阴极 → MOS 管漏极 D；MOS 管源极 S → GND
 *      GPIO ──[100Ω]── MOS 管栅极 G；栅极再并[10kΩ] 到 GND
 *    ★ 外部电源负极必须与 ESP32 的 GND 共地。
 *    代码无需改动：数字输出与 MOS 管通断完全等价。
 *
 *  【引脚选择说明】
 *    GPIO40 保留（你原来接好的那根线不用动），新增 7/8/9/10。
 *    ★ N16R8 的 GPIO35/36/37 被内部 PSRAM 占用，绝对不能用；
 *      GPIO19/20 是原生 USB；GPIO0/45/46 是启动 strapping 脚。
 * ========================================================================== */

/* ★★ 5 路继电器控制输出（2026-10-17 由 LED 直驱改为继电器控制）★★
 *
 *  【为什么几乎不用改逻辑】
 *    上一版这 5 路就已经是【纯数字输出】而不是 PWM，
 *    所以 ledApply() 里 digitalWrite(HIGH/LOW) 对继电器同样成立。
 *
 *  【与原来直接接 LED 的差别】
 *    - 原来是「高电平点亮灯泡」，现在是「高电平继电器吸合 → 触点带灯泡」
 *      语义一致，所以 OUT_ACTIVE_HIGH = 1
 *    - ★ 初始化必须全部断开：继电器一吸合灯泡立刻亮，
 *      上电绝不能让任何一路吸合 → OUT_INIT_ALL_OFF = 1
 *
 *  【接线提醒】
 *    - GPIO → 继电器模块 IN 脚（★ 不要直接接线圈）
 *    - 继电器模块 GND 必须与 ESP32 的 GND 接通（共地）
 *    - 负载请接 NO（常开）触点，避免上电瞬间误通
 */
#define OUT_PINS        { 40, 7, 8, 9, 10 }   /* 5 路继电器 IN 脚 */
#define OUT_COUNT       5                      /* 继电器总路数 */
#define OUT_ACTIVE_HIGH 1                      /* 1=高电平吸合 */
#define OUT_INIT_ALL_OFF 1                     /* ★ 1=上电全部断开，任何灯泡都不亮 */

/* 控制模式 */
#define LED_MODE_OFF      0            /* 关闭 */
#define LED_MODE_MANUAL   1            /* ★ 手动：串口/前端输入 0~5 控制前 N 路吸合 */
#define LED_MODE_AUTO     2            /* 自动：天暗时全吸合，天亮时全断开 */
#define LED_MODE          LED_MODE_MANUAL   /* ★ 当前模式，改这里切换 */

/* 自动模式的光照阈值（只有把 LED_MODE 改成 LED_MODE_AUTO 时才会用到）
 *  光照 < LED_LIGHT_ON_BELOW  →  5 颗全亮
 *  光照 > LED_LIGHT_OFF_ABOVE →  全部熄灭（两值之间为回差区，不动作） */
#define LED_LIGHT_ON_BELOW    500.0f     /* 光照低于此值开灯 */
#define LED_LIGHT_OFF_ABOVE   800.0f     /* 光照高于此值关灯 */

/* 上电默认亮几颗（0~5），0 = 上电全灭 */
#define LED_DEFAULT_LEVEL   3

#define RELAY_ENABLE       1            /* 改 0 关闭继电器功能 */
#define RELAY1_PIN         38           /* 继电器1 控制脚 */
#define RELAY2_PIN         41           /* 继电器2 控制脚 */
#define RELAY_ACTIVE_HIGH  1            /* ★ 1=高电平通路(你的模块)
                                              0=低电平通路(常见光耦模块) */

/* 上电默认状态 */
#define RELAY1_INIT_CLOSED 0            /* 0 = 上电断开(通电动作) */
#define RELAY2_INIT_CLOSED 0

/* 设备编号（与前端 MQTT 协议一一对应）
 *   window 通风窗  → 继电器1 GPIO38
 *   heat   加热器  → 继电器2 GPIO41   ← 原shade 遮阳帘，已改为加热
 *   light  补光灯  → 5 路 GPIO40/7/8/9/10
 *   pump   灌溉泵  → 喷雾开关 GPIO39                */
#define DEV_WINDOW  0
#define DEV_HEAT    1                /* ★ 原 DEV_SHADE，遮阳帘改为加热器 */
#define DEV_LIGHT   2
#define DEV_PUMP    3
#define DEV_COUNT   4

#endif  /* GH001_CONFIG_H */
