/* =============================================================================
 *  actuators.cpp —— 三个执行器的实现
 * ============================================================================= */
#include "actuators.h"
#include "config.h"
#include "globals.h"
#include "mqtt_cmd.h"   /* ★ relaySet() 里要调 publishStatus()，必须声明它 */


#if MIST_ENABLE

/* ---------------------------------------------------------------------------
 *  mistSet —— 切换喷雾加湿器开关（喷雾唯一的底层控制入口）
 *
 *  【功能】
 *    写入 MIST_PIN（GPIO39）的电平，并同步所有相关状态变量。
 *    带 MIST_MIN_GAP_MS（3 秒）最小间隔保护，防止雾化片频繁启停损坏。
 *
 *  【参数】
 *    @param on    目标状态。true = 开始喷雾，false = 停止喷雾。
 *                实际电平由 MIST_ACTIVE_HIGH 决定：
 *                该宏为 1 时 on=true 输出高电平，为 0 时反之。
 *    @param force 是否跳过最小间隔保护。
 *                true  = 跳过，立刻响应。串口命令与前端指令都传 true，
 *                        因为用户点击必须马上有反应，
 *                        否则连点两次第二次被 3 秒间隔挡住会以为设备坏了。
 *                false = 保留保护。定时逻辑传 false。
 *
 *  【返回值】
 *    无（void）。执行结果通过全局变量传出：
 *      gSpraying   喷雾是否开启
 *      gSprayCount 累计喷雾次数（每次开启时 +1，用于判断雾化片寿命）
 *      gDevState[DEV_PUMP] 同步给前端的真实状态
 *
 *  ★ 副作用：写 MIST_PIN 引脚；修改 gSpraying gMistToggle
 *            gSprayCount gDevState[DEV_PUMP]
 *
 *  ★ 若当前状态与目标状态相同，直接返回：
 *    不重复写引脚、不重复计数，避免用户狂点时次数被刷高。
 * --------------------------------------------------------------------------- */
void mistSet(bool on, bool force) {
  if (on == gSpraying) return;

  uint32_t now = millis();
  if (!force && (now - gMistToggle < MIST_MIN_GAP_MS)) return;

  gSpraying = on;
  gMistToggle = now;
  digitalWrite(MIST_PIN, on ? HIGH : LOW);   /* MIST_ACTIVE_HIGH=1 时高电平喷雾 */
  if (on) gSprayCount++;
  gDevState[DEV_PUMP] = gSpraying;          /* pump 灌溉泵 = 喷雾开关 */
}

/* ---------------------------------------------------------------------------
 *  readMist —— 喷雾每轮循环的例行处理（喷雾功能已启用时）
 *
 *  【功能】
 *    ★【纯受控模式】本函数什么都不做，是空实现。
 *    已删除定时喷雾（开5秒/停5秒）与湿度联动自动启停，
 *    喷雾只由两种外部指令控制：
 *      ① 串口命令   p = 开 / o = 关
 *      ② 前端指令   {"device":"pump","state":1}
 *    保留这个空函数是为了让采集流程结构统一
 *    （readAllSensors 里统一调用三个执行器的 readXxx）。
 *
 *  【参数】
 *    无。喷雾状态只由 mistSet() 改变，本函数不读也不写。
 *
 *  【返回值】
 *    无（void）。空实现，不修改任何全局状态。
 * --------------------------------------------------------------------------- */
void readMist() {
}

#else   /* MIST_ENABLE = 0 时什么都不做 */

/* ---------------------------------------------------------------------------
 *  readMist —— 喷雾例行处理（喷雾功能已禁用时的空实现）
 *
 *  【功能】
 *    编译占位。config.h 里 MIST_ENABLE = 0 时本分支生效，
 *    不占用 GPIO39，函数体为空。
 *
 *  【参数】
 *    无。
 *
 *  【返回值】
 *    无（void）。空实现，不做任何操作。
 * --------------------------------------------------------------------------- */
void readMist() {
}

#endif

#if LED_ENABLE

/* 5 路继电器 IN 脚表，来自 config.h 的 OUT_PINS 宏 */
static const uint8_t kOutPins[OUT_COUNT] = OUT_PINS;
/* 继电器输出电平：OUT_ACTIVE_HIGH=1 时高电平吸合 */
static const uint8_t OUT_ON  = OUT_ACTIVE_HIGH ? HIGH : LOW;
static const uint8_t OUT_OFF = OUT_ACTIVE_HIGH ? LOW  : HIGH;

/* ---------------------------------------------------------------------------
 *  ledModeName —— 把 LED 模式编号翻译成中文名
 *
 *  【功能】
 *    把 LED_MODE_* 常量转换为串口报表与 JSON 里显示的中文名称。
 *
 *  【参数】
 *    @param m 模式编号：
 *             0 = LED_MODE_OFF    关闭
 *             1 = LED_MODE_MANUAL 手动（串口/前端输入 0~5 控制亮几颗）
 *             2 = LED_MODE_AUTO   自动（天黑全亮、天亮全灭）
 *             其他值返回 "?"
 *
 *  【返回值】
 *    @return 中文名称字符串指针（"关闭"/"手动"/"自动"/"?"）。
 *            ★ 返回的是字符串常量，不是动态分配，
 *              调用方只读不修改，不需要释放。
 * --------------------------------------------------------------------------- */
const char *ledModeName(uint8_t m) {
  switch (m) {
    case LED_MODE_OFF:    return "关闭";
    case LED_MODE_MANUAL: return "手动";
    case LED_MODE_AUTO:   return "自动";
    default:              return "?";
  }
}

/* ---------------------------------------------------------------------------
 *  ledApply —— 把每一路 LED 的输出真正写进GPIO
 *
 *  【功能】
 *    根据 gLedOn[0..4] 逐路写 HIGH（亮）或 LOW（灭）。
 *    所有写操作完成后一次性同步 gDevState[DEV_LIGHT]：
 *    只要有任意一颗亮着就报 1，全灭才报 0。
 *
 *  【参数】
 *    无。每一路的状态从 gLedOn[] 数组读取。
 *
 *  【返回值】
 *    无（void）。执行结果：
 *      5 个引脚的电平被写成对应状态
 *      gDevState[DEV_LIGHT] 被更新（供前端 status 读取）
 *
 *  ★ 副作用：写 kLedPins[] 里的全部 5 个 GPIO；
 *            修改 gDevState[DEV_LIGHT]。
 * --------------------------------------------------------------------------- */
static void ledApply(void) {
  bool anyOn = false;
  for (uint8_t i = 0; i < OUT_COUNT; i++) {
    if (gLedOn[i]) {
      digitalWrite(kOutPins[i], OUT_ON);   /* 高电平 → 继电器吸合 */
      anyOn = true;
    } else {
      digitalWrite(kOutPins[i], OUT_OFF);  /* 低电平 → 继电器断开 */
    }
  }
  gDevState[DEV_LIGHT] = anyOn;
}

/* ---------------------------------------------------------------------------
 *  ledSetLevel —— 设置亮几颗 LED（对外唯一入口）
 *
 *  【功能】
 *    把前 level 颗 LED 点亮、其余全部熄灭，然后调ledApply 输出。
 *    ★ 永远从第 1 颗开始顺序点亮：
 *        level=3 → LED1、LED2、LED3 亮，LED4、LED5 灭
 *      这样永远不会出现「中间亮、两头不亮」的怪现象。
 *
 *  【参数】
 *    @param level 要点亮的颗数，取值 0~OUT_COUNT（0~5）。
 *                 超过 5 会被钳位到 5，负数（uint8_t 不可能为负）也会被钳到 5。
 *                 0= 全灭，1= 只亮第 1 颗，5 = 全亮。
 *
 *  【返回值】
 *    无（void）。执行结果通过全局变量传出：
 *      gLedLevel    实际点亮的颗数（已钳位到 0~5）
 *      gLedOn[]     每一路的点亮状态
 *      gDevState[DEV_LIGHT] 只要有任意一颗亮就是 1
 *    同时在串口回显，例如：
 *      >>> LED 设为 3 颗（亮 LED1 LED2 LED3）
 *
 *  ★ 副作用：写5 个 GPIO 引脚；
 *            修改 gLedLevel、gLedUserSet、gLedOn[]、gDevState[DEV_LIGHT]
 *
 *  ★ 置 gLedUserSet = true 的作用：
 *    之后 LED_MODE_AUTO 的「天黑自动全亮」逻辑不再覆盖用户设定，
 *    避免用户设定后被自动逻辑抢走。
 *
 *  ★ 串口输入 0~5 与前端 light 指令都走本函数，
 *    保证两种控制入口行为完全一致。
 * --------------------------------------------------------------------------- */
void ledSetLevel(uint8_t level) {
  if (level > OUT_COUNT) level = OUT_COUNT;   /* 钳位到 0~5 */

  for (uint8_t i = 0; i < OUT_COUNT; i++) {
    gLedOn[i] = (i < level);                 /* 前 level 颗为 true */
  }
  gLedLevel    = level;
  gLedUserSet  = true;                       /* 标记用户已设定 */

  ledApply();

  /* 串口回显 */
  Serial.print(F("  >>> LED 设为 "));
  Serial.print(level);
  Serial.print(F(" 颗（"));
  for (uint8_t i = 0; i < OUT_COUNT; i++) {
    if (gLedOn[i]) {
      Serial.print(F("LED"));
      Serial.print(i + 1);
      if (i + 1 < level) Serial.print(F(" "));
    }
  }
  if (level == 0) Serial.print(F("全灭"));
  Serial.println(F("）"));
}

/* ---------------------------------------------------------------------------
 *  readLed —— LED 每轮循环的例行处理（补光灯功能已启用时）
 *
 *  【功能】
 *    按 config.h 的 LED_MODE 维持当前灯光状态：
 *      LED_MODE_OFF关闭 —— 强制全部熄灭
 *      LED_MODE_MANUAL   手动 —— 以用户设定的颗数为准，程序不改动。
 *                         ★ 仅在 gLedUserSet == false（用户还没设定过）时
 *                           才按 LED_DEFAULT_LEVEL 点亮过，否则保持现状。
 *      LED_MODE_AUTO    自动 —— 天黑时 5 颗全亮，天亮时全灭，
 *                         用总线1 的光感数据判断。
 *                         ★ 仅在 gLedUserSet == false 时生效，
 *                           用户设定后自动逻辑不再抢控制权。
 *
 *  【参数】
 *    无。颗数来自 gLedLevel，光照来自 gLight（总线1 光感）。
 *
 *  【返回值】
 *    无（void）。灯光状态由 ledApply() 写入：
 *      5 个 GPIO 电平 + gLedOn[] + gDevState[DEV_LIGHT]
 *
 *  ★ 副作用：可能改变 5 个 GPIO 的输出与上述状态变量。
 * --------------------------------------------------------------------------- */
void readLed() {
  switch (LED_MODE) {
    case LED_MODE_OFF:
      for (uint8_t i = 0; i < OUT_COUNT; i++) gLedOn[i] = false;
      gLedLevel = 0;
      ledApply();
      break;

    case LED_MODE_MANUAL:
      /* 手动模式：以用户设的颗数为准，程序不改动。
         ★★ 2026-10-17 改继电器后新增判断：
           上电时 OUT_INIT_ALL_OFF = 1 要求全部断开，
           这里原本会在第一轮「发现档位为 0 就自动点亮默认档」，
           正好违反「上电一个灯泡都不亮」的要求。
           所以只有【允许上电吸合】时才走自动点亮逻辑。 */
#if OUT_INIT_ALL_OFF
      /* 上电必须全断 → 什么都不做，等用户或前端下指令 */
      break;
#else
      /* 上电还没设定过时（gLedUserSet==false），
         按 LED_DEFAULT_LEVEL 点亮，让用户一上电就能看到效果。 */
      if (!gLedUserSet && gLedLevel == 0) {
        uint8_t lv = LED_DEFAULT_LEVEL;
        if (lv > OUT_COUNT) lv = OUT_COUNT;
        for (uint8_t i = 0; i < OUT_COUNT; i++) gLedOn[i] = (i < lv);
        gLedLevel = lv;
        ledApply();
      }
      break;
#endif

    case LED_MODE_AUTO:
      /* ★ 自动模式只在「用户没有手动指定过」时才生效，
           手动输入 0~5 或前端下发 light 指令后，
           以用户设定为准，自动逻辑不再覆盖，避免抢控制权。 */
      if (!gLedUserSet && gLight > 0.0f) {
        uint8_t want = (gLight < LED_LIGHT_ON_BELOW) ? OUT_COUNT : 0;
        if (want != gLedLevel) {
          for (uint8_t i = 0; i < OUT_COUNT; i++) gLedOn[i] = (i < want);
          gLedLevel = want;
          ledApply();
        }
      }
      break;
  }
}

#else   /* LED_ENABLE = 0 时什么都不做 */

/* ---------------------------------------------------------------------------
 *  readLed —— LED 例行处理（补光灯功能已禁用时的空实现）
 *
 *  【功能】
 *    编译占位。config.h 里 LED_ENABLE = 0 时本分支生效，
 *    不占用任何 GPIO，函数体为空。
 *
 *  【参数】
 *    无。
 *
 *  【返回值】
 *    无（void）。空实现，不做任何操作。
 * --------------------------------------------------------------------------- */
void readLed() {
}

#endif

#if RELAY_ENABLE

/* 设置某一路：on = true 导通，false 断开 */
/* ---------------------------------------------------------------------------
 *  relaySet —— 设置某一路继电器的通断
 *
 *  【功能】
 *    写对应引脚的高低电平，并同步全局状态。
 *    状态发生变化时会自动调用 publishStatus() 上报给前端，
 *    这样串口手动控制也能实时反映到前端显示。
 *
 *  【参数】
 *    @param idx  继电器编号：
 *                1 = 继电器1 → window 通风窗（GPIO38）
 *                2 = 继电器2 → heat   加热器（GPIO41）
 *                其他值按 2 处理。
 *    @param on   目标状态。true = 通路导通，false = 断开。
 *                ★ 实际电平由 RELAY_ACTIVE_HIGH 决定：
 *                  该宏为 1（你的模块，高电平通路）时 on=true 输出高电平；
 *                  改成 0 则on=true 输出低电平。
 *
 *  【返回值】
 *    无（void）。执行结果通过全局变量传出：
 *      gRelay1On / gRelay2On   对应继电器是否通路
 *      gDevState[DEV_WINDOW] 或 [DEV_HEAT]  同步给前端的真实状态
 *
 *  ★ 副作用：写 RELAY1_PIN 或 RELAY2_PIN；
 *            修改 gRelay1On / gRelay2On / gDevState[];
 *            状态变化时额外触发一次 MQTT 上报
 * --------------------------------------------------------------------------- */
void relaySet(uint8_t idx, bool on) {
  bool changed = false;
  if (idx == 1) {
    if (gRelay1On != on) changed = true;
    digitalWrite(RELAY1_PIN, (on == (RELAY_ACTIVE_HIGH != 0))
                            ? HIGH : LOW);
    gRelay1On = on;
    gDevState[DEV_WINDOW] = on;      /* window通风窗 = 继电器1 */
  } else {
    if (gRelay2On != on) changed = true;
    digitalWrite(RELAY2_PIN, (on == (RELAY_ACTIVE_HIGH != 0))
                            ? HIGH : LOW);
    gRelay2On = on;
    gDevState[DEV_HEAT] = on;       /* heat 加热器 = 继电器2 */
  }
  /* 状态变化时上报一次（串口手动控制也会同步到前端） */
  if (changed) publishStatus();
}

/* 打印某一路当前状态 */
/* ---------------------------------------------------------------------------
 *  relayPrint —— 打印某一路继电器的当前状态
 *
 *  【功能】
 *    把 idx 对应继电器的通断状态与实际引脚电平打印到串口，
 *    并显示设备名（window 通风窗 / heat 加热器）。
 *
 *  【参数】
 *    @param idx 继电器编号：1 = 继电器1（window），2 = 继电器2（heat）
 *
 *  【返回值】
 *    无（void）。纯输出函数，不修改任何全局状态。
 * --------------------------------------------------------------------------- */
void relayPrint(uint8_t idx) {
  Serial.print(F("    继电器"));
  Serial.print(idx);
  Serial.print(F(" = "));
  Serial.print((idx == 1 ? gRelay1On : gRelay2On) ? F("通路(导通)")
                                                   : F("断开"));
  Serial.print(F("   GPIO"));
  Serial.print(idx == 1 ? RELAY1_PIN : RELAY2_PIN);
  Serial.print(F("="));
  Serial.print(digitalRead(idx == 1 ? RELAY1_PIN : RELAY2_PIN));
  Serial.println(F(""));
}


/* ---------------------------------------------------------------------------
 *  readRelay —— 继电器每轮循环的例行处理（继电器功能已启用时）
 *
 *  【功能】
 *    ★ 本函数是空实现。继电器是「纯受控」设备，
 *    没有自动逻辑：串口的 r1/r0/r2/r3/r9 命令与
 *    前端的 {"device":"window","state":x} 指令
 *    都在 serial_cmd / mqtt_cmd 里直接调用 relaySet()完成，
 *    不需要每轮做任何维持动作。
 *
 *  【参数】
 *    无。
 *
 *  【返回值】
 *    无（void）。空实现，不修改任何全局状态。
 *    继电器状态由 relaySet() 写入 gRelay1On / gRelay2On / gDevState[]。
 * --------------------------------------------------------------------------- */
void readRelay() {
}

#else   /* RELAY_ENABLE = 0 时什么都不做 */

/* ---------------------------------------------------------------------------
 *  readRelay —— 继电器例行处理（继电器功能已禁用时的空实现）
 *
 *  【功能】
 *    编译占位。config.h 里 RELAY_ENABLE = 0 时本分支生效，
 *    不占用 GPIO38/GPIO41，函数体为空。
 *    串口的 r1/r0/r2/r3 命令会被 serial_cmd 的条件编译跳过。
 *
 *  【参数】
 *    无。
 *
 *  【返回值】
 *    无（void）。空实现，不做任何操作。
 * --------------------------------------------------------------------------- */
void readRelay() {
}

#endif
