/* =============================================================================
 *  mqtt_cmd.cpp —— 前端联动实现
 *
 *  订阅  greenhouse/gh001/cmd      {"device":"light","level":3}
 *                （light 的 level = 点亮几颗，0=全灭，5=全亮）
 *    ★ light 的值是「点亮的颗数」0~5：0=全灭，5=全亮
 *      其余设备（window/heat/pump）是 0关 / 1开
 *  发布  greenhouse/gh001/status   {"window":0,"heat":0,"light":3,"pump":0}
 *    ★ light 报的是「亮几颗」0~5，window/heat/pump 报 0关/1开
 *    ★ heat 是加热器（原遮阳帘），由继电器2 GPIO41 控制
 *
 *  ★ 状态上报时机：① 每次动作执行完  ② 上电连上服务器后
 * ============================================================================= */
#include "mqtt_cmd.h"
#include <ArduinoJson.h>
#include "config.h"
#include "globals.h"
#include "actuators.h"

/* 设备名 → 编号 映射 */
/* ---------------------------------------------------------------------------
 *  deviceIdByName —— 把前端发来的设备名翻译成内部编号
 *
 *  【功能】
 *    用 strcmp 依次比对四个固定名字，返回对应的 DEV_* 编号。
 *
 *  【参数】
 *    @param name  前端传来的设备名指针，例如 "window"。
 *                 ★ 必须是小写且无多余空格，
 *                   "Window"、"window " 都会匹配失败。
 *
 *  【返回值】
 *    @return 对应的设备编号：
 *              0 (DEV_WINDOW) ← "window"  通风窗
 *              1 (DEV_HEAT)  ← "heat"    加热器（继电器2）
 *                                ← "head"   兼容旧名
 *                                ← "shade"  兼容旧名，同一个设备
 *              2 (DEV_LIGHT)  ← "light"   补光灯
 *              3 (DEV_PUMP)   ← "pump"    灌溉泵
 *             -1 未知设备名（调用方应打印错误并忽略该指令）
 * --------------------------------------------------------------------------- */
int8_t deviceIdByName(const char *name) {
  if (strcmp(name, "window") == 0) return DEV_WINDOW;
  if (strcmp(name, "heat")   == 0) return DEV_HEAT;   /* ★加热器（原遮阳帘）*/
  if (strcmp(name, "light")  == 0) return DEV_LIGHT;
  if (strcmp(name, "pump")   == 0) return DEV_PUMP;
  /* ★ 兼容旧名：前端若还在发 shade 或 head，也映射到同一个继电器，
     避免改协议后旧代码直接失效。 */
  if (strcmp(name, "shade")  == 0) return DEV_HEAT;
  if (strcmp(name, "head")   == 0) return DEV_HEAT;
  return -1;                      /* 未知设备 */
}

/* ---------------------------------------------------------------------------
 *  execDeviceCmd —— 执行一条设备指令（硬件动作的唯一入口）
 *
 *  【功能】
 *    按设备编号分发到对应的执行器：
 *      DEV_WINDOW → relaySet(1, state)   通风窗   GPIO38
 *      DEV_HEAT  → relaySet(2, state)   加热器   GPIO41
 *      DEV_LIGHT  → ledSetLevel(state)   补光灯   GPIO40（挡位 0~5）
 *      DEV_PUMP   → mistSet(state, true) 灌溉泵   GPIO39（喷雾）
 *    成功后由调用方触发 publishStatus() 上报真实状态。
 *
 *    ★ 为什么四个设备收在一个函数里：
 *      串口命令与前端指令都走这里，保证两种控制入口的行为完全一致，
 *      不会出现「串口能开、前端开不了」这种不一致。
 *    ★ 每个分支都带条件编译保护（RELAY_ENABLE / LED_ENABLE / MIST_ENABLE），
 *      对应功能关闭时返回 false 并打印提示，而不是静默失败。
 *
 *  【参数】
 *    @param id    设备编号，来自 deviceIdByName()：
 *                0=window 1=heat 2=light 3=pump
 *    @param state 原始指令值，语义随设备而变：
 *                light → 挡位 0~5（0=关闭，1~5=各挡亮度），越界自动钳位
 *                其他   → 0 关 / 非 0 开
 *
 *  【返回值】
 *    @return true  指令已执行（对应功能的 ENABLE 宏为 1）
 *            false 该功能未启用（ENABLE=0），指令被拒绝并打印提示
 *
 *  ★ 副作用：会写GPIO 引脚、修改各执行器状态变量、
 *            喷雾被开启时 gSprayCount +1。
 * --------------------------------------------------------------------------- */
bool execDeviceCmd(int8_t id, int state) {
  bool on = (state != 0);          /* 继电器/喷雾按 0/1 判断 */
  switch (id) {
#if RELAY_ENABLE
    case DEV_WINDOW: relaySet(1, on); return true;    /* 通风窗 = 继电器1 */
    case DEV_HEAT:  relaySet(2, on); return true;    /* 加热器 = 继电器2 */
#else
    case DEV_WINDOW:
    case DEV_HEAT:  return false;                    /* 继电器未启用 */
#endif

#if LED_ENABLE
    case DEV_LIGHT:
      /* ★ state 本身就是「点亮的颗数」0~5：
         0 = 全灭，1 = 只亮第 1 颗，...，5 = 5 颗全亮。
         ledSetLevel 内部会自动钳位到 0~5，这里只需处理负数。 */
      if (state <= 0) {
        ledSetLevel(0);
      } else {
        ledSetLevel((uint8_t)state);   /* 超过 5 会被钳位到 5 */
      }
      return true;
#else
    case DEV_LIGHT:  return false;
#endif

#if MIST_ENABLE
    case DEV_PUMP:
      /* force=true：跳过 3 秒最小间隔，保证前端点击立即响应 */
      /* force=true：跳过最小间隔，保证前端点击立即响应。
         纯受控模式，不会再被定时逻辑自动改回去。 */
      mistSet(on, true);
      return true;
#else
    case DEV_PUMP:   return false;
#endif

    default:         return false;
  }
}

/* 发布设备真实状态（严格 JSON） */
/* ---------------------------------------------------------------------------
 *  publishStatus —— 发布四个设备的真实状态给前端
 *
 *  【功能】
 *    把 gDevState 数组与 LED 挡位拼成严格 JSON，
 *    发布到 MQTT_STATUS_TOPIC（greenhouse/gh001/status）。
 *    前置条件：WIFI_ENABLED 为 1 且 mqtt.connected() 为真。
 *
 *    ★ light 报的是「挡位 0~5」而不是 0/1，
 *      这样前端能直接显示当前亮度档位。
 *      window / heat / pump 仍报 0关/1开。
 *
 *  【参数】
 *    无。数据全部来自 gDevState[] 与 gLedLevel 全局变量。
 *
 *  【返回值】
 *    无（void）。发布成功时串口会打印一行：
 *      [状态上报] greenhouse/gh001/status  {"window":1,...}
 *
 *  ★ 副作用：可能发起一次 MQTT 网络发送。
 *
 *  【上报时机】
 *    ① 每次动作执行完onMqttCmd 里调用
 *    ② 上电连上服务器后 connectMqtt 里调用
 *    ③ 继电器状态变化时 relaySet 里调用
 * --------------------------------------------------------------------------- */
void publishStatus() {
  if (!WIFI_ENABLED) return;
  if (!mqtt.connected()) return;

  char payload[128];
  /* ★ light 报点亮颗数 0~5（0=全灭，5=全亮），
     window/heat/pump 报 0关/1开。 */
  int n = snprintf(payload, sizeof(payload),
    "{\"window\":%d,\"heat\":%d,\"light\":%u,\"pump\":%d}",
    gDevState[DEV_WINDOW] ? 1 : 0,
    gDevState[DEV_HEAT]  ? 1 : 0,
    (unsigned int)(gDevState[DEV_LIGHT] ? gLedLevel : 0),
    gDevState[DEV_PUMP]? 1 : 0);

  if (n > 0) {
    mqtt.publish(MQTT_STATUS_TOPIC, payload);
    Serial.print(F("  [状态上报] "));
    Serial.print(MQTT_STATUS_TOPIC);
    Serial.print(F("  "));
    Serial.println(payload);
  }
}

/* MQTT 回调：解析并执行前端指令 */
/* ---------------------------------------------------------------------------
 *  onMqttCmd —— MQTT 消息回调：解析并执行前端指令
 *
 *  【功能】
 *    分六步处理，每步都打印详细诊断信息：
 *      [报文] 打印 topic、payload 长度、十六进制字节、字符视图
 *      [1] JSON 语法校验，失败则打印错误并逐字节重打原文
 *      [2] 字段检查：device 是否字符串、挡位字段是哪种类型
 *      [3] 取挡位值（兼容字符串/布尔/整数三种类型）
 *      [4] 设备名转编号，未知则列出合法值
 *      [5] 执行前记录 LED 当前状态
 *      [6] 调execDeviceCmd 执行，然后上报真实状态
 *
 *    ★ 挡位字段名做多名字兼容：state / level / value / on
 *      （前端实测用的是 level，与其反复改前端，固件侧兼容更省事）
 *    ★ 严格容错：JSON 非法/ 字段缺失 / 设备未知，一律拒绝并打印原因，
 *      不做任何猜测性的兜底。
 *
 *  【参数】
 *    @param topic    消息主题指针（以\0 结尾）。
 *                   本函数不校验主题名，因为只有订阅的 cmd 主题会触发回调。
 *    @param payload  消息正文的字节数组指针，★不保证以 \0 结尾，
 *                   函数内部会 memcpy 到 buf 并手动补结束符。
 *    @param len      正文字节数，超过 199 会被截断（防缓冲区溢出）。
 *
 *  【返回值】
 *    无（void）。这是 MQTT 回调，返回值无意义。
 *    处理结果通过串口诊断输出 + 硬件引脚状态体现。
 *
 *  ★ 副作用：会执行硬件动作（写 GPIO）、发起 MQTT 状态上报。
 *
 *  ★ 串口输入 m 也会调用本函数（绕过 MQTT 自检指令链）。
 * --------------------------------------------------------------------------- */
void onMqttCmd(char *topic, byte *payload, unsigned int len) {
  /* ================= MQTT 原始报文诊断 =================
     把收到的每一个字节都以 16进制 + ASCII 两种形式打印，
     这样能一眼看出：到底有没有收到消息、字节是否完整、
     有没有被截断、是不是空消息。                        */

  Serial.println();
  Serial.println(F("================== MQTT 报文 =================="));
  Serial.print(F("  topic长度="));
  Serial.print((int)strlen(topic));
  Serial.print(F("  topic=["));
  Serial.print(topic);
  Serial.println(F("]"));
  Serial.print(F("  payload长度="));
  Serial.println(len);

  if (len == 0) {
    Serial.println(F("  [X] 收到空消息（长度为0）—— 订阅本身是通的，"
                     "但发布方发的是空内容"));
    Serial.println(F("=============================================="));
    return;
  }

  /* 十六进制原始字节 */
  Serial.print(F("  原始HEX :"));
  for (unsigned int i = 0; i < len && i < 120; i++) {
    if ((payload[i] < 0x20) || (payload[i] > 0x7E)) {
      Serial.print(' ');
      Serial.print(payload[i], HEX);
    } else {
      Serial.print(payload[i], HEX);
    }
  }
  Serial.println();

  /* 复制并补字符串结束符（PubSubClient 不保证补） */
  unsigned int n = len;
  if (n >= 300) n = 299;
  char buf[301];
  memcpy(buf, payload, n);
  buf[n] = '\0';

  /* 可打印字符视图：不可见字符用 .代替，一眼看出多余引号/逗号/换行 */
  Serial.print(F("  字符视图: "));
  for (unsigned int i = 0; i < n && i < 120; i++) {
    char c = (char)payload[i];
    Serial.print((c >= 0x20 && c <= 0x7E) ? c : '.');
  }
  Serial.println();

  Serial.print(F("  解析用串: ["));
  Serial.print(buf);
  Serial.println(F("]"));
  Serial.println(F("=============================================="));

  /* ★ 挡位字段的兼容名：前端可能叫 state / level / value / on
     （用户实测前端用的是 level）*/
  static const char *kKeys[] = {"state", "level", "value", "on"};

  /* ---------------------- JSON 解析 ---------------------- */
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, buf);
  if (err) {
    Serial.print(F("  [X] JSON 解析失败: "));
    Serial.println(err.c_str());
    /* 逐字节重打一遍，非可打印字符显示为 .，便于找出语法错在哪 */
    Serial.print(F(" 定位:"));
    for (unsigned int i = 0; i < n && i < 60; i++) {
      if ((i % 16) == 0) Serial.print(F(" "));
      uint8_t c = (uint8_t)buf[i];
      if (c < 0x20 || c > 0x7E) { Serial.print('.'); }
      else {
        Serial.print((char)c);
      }
    }
    Serial.println();
    Serial.println(F("  ★ 常见原因：中文引号、多余逗号、单引号、state 传成了字符串"));
    Serial.println(F("    正确格式：{\"device\":\"light\",\"state\":3}"));
    return;
  }
  Serial.println(F("  [1] JSON 语法正确"));

  /* ---------------------- 字段提取 ---------------------- */
  Serial.print(F("  [2] 字段检查: device="));
  if (doc["device"].is<const char*>()) {
    Serial.print(F("\""));
    Serial.print(doc["device"].as<const char*>());
    Serial.print(F("\" (字符串✓)"));
  } else if (doc["device"].is<int>()) {
    Serial.print(F("数字"));
    Serial.print(doc["device"].as<int>());
    Serial.print(F(" ★是数字不是字符串！应为\"light\""));
  } else {
    Serial.print(F("不存在或类型错误"));
  }

  /* 挡位字段可能是 state / level / value / on，逐个报出来 */
  Serial.print(F("  挡位字段:"));
  bool anyKey = false;
  for (uint8_t k = 0; k < 4; k++) {
    JsonVariant v = doc[kKeys[k]];
    if (v.isNull()) continue;
    anyKey = true;
    Serial.print(F(" "));
    Serial.print(kKeys[k]);
    Serial.print(F("="));
    if (v.is<int>()) {
      Serial.print(v.as<int>());
      Serial.print(F("(整数)"));
    } else if (v.is<const char*>()) {
      Serial.print(F("\""));
      Serial.print(v.as<const char*>());
      Serial.print(F("\"  ★是字符串，应直接传数字"));
    } else if (v.is<bool>()) {
      Serial.print(v.as<bool>() ? "true" : "false");
      Serial.print(F("  ★是布尔，应传数字"));
    } else {
      Serial.print(F("(类型无法识别)"));
    }
  }
  if (!anyKey) Serial.print(F(" 未找到（可用: state / level / value / on）"));
  Serial.println();

  if (!doc["device"].is<const char*>()) {
    Serial.println(F("  [X] device 字段缺失或不是字符串 → 指令忽略"));
    return;
  }

  const char *dev = doc["device"].as<const char*>();

  /* ★ 字段名兼容：前端可能用 state / level / value / on 中任意一个。
     依次尝试，找到即用，并打印实际用的是哪个字段。 */
  JsonVariant vIn = doc["state"];
  const char *usedKey = "state";
  bool gotKey = !doc["state"].isNull();

  if (!gotKey) {
    for (uint8_t k = 0; k < 4; k++) {
      if (!doc[kKeys[k]].isNull()) {
        vIn = doc[kKeys[k]];
        usedKey = kKeys[k];
        gotKey = true;
        break;
      }
    }
  }

  if (usedKey != kKeys[0]) {
    Serial.print(F("  ★ 用了 \""));
    Serial.print(usedKey);
    Serial.println(F("\" 作为挡位字段（已兼容 state）"));
  }

  if (!gotKey) {
    Serial.println(F("  [X] 找不到挡位字段 → 指令忽略"));
    Serial.println(F("    可用字段名：state / level / value / on"));
    Serial.println(F("    例：{\"device\":\"light\",\"state\":3}"));
    return;
  }

  /* 宽松取值：整数优先，字符串转数字，布尔转 0/1 */
  int state = 0;
  if (vIn.is<int>()) {
    state = vIn.as<int>();
  } else if (vIn.is<const char*>()) {
    state = atoi(vIn.as<const char*>());
    Serial.println(F("  ★ 挡位原为字符串，已按数字解析"));
  } else if (vIn.is<bool>()) {
    state = vIn.as<bool>() ? 1 : 0;
  } else {
    Serial.println(F("  [X] 挡位字段类型无法识别 → 指令忽略"));
    return;
  }

  Serial.print(F("  [3] 解析结果: device="));
  Serial.print(dev);
  Serial.print(F("  state="));
  Serial.print(state);
  Serial.print(F("  (来自字段 "));
  Serial.print(usedKey);
  Serial.println(F(")"));

  int8_t id = deviceIdByName(dev);
  if (id < 0) {
    Serial.print(F("  [X] 未知设备名 ["));
    Serial.print(dev);
    Serial.println(F("]"));
    Serial.println(F("    只接受: window / heat / light / pump"));
    Serial.println(F("    （head、shade 仍可用，都是 heat 的旧名）"));
    Serial.println(F("    ★注意全部必须小写，且不能有多余空格"));
    return;
  }
  Serial.print(F("  [4] 设备编号 = "));
  Serial.println(id);

  /* ---------------------- 执行 ---------------------- */
  if (id == DEV_LIGHT) {
    Serial.println(F("  [5] 执行: 设置 LED 点亮颗数..."));
    Serial.print(F("      执行前: gLedLevel="));
    Serial.print(gLedLevel);
    Serial.print(F("颗   各路状态 ["));
    for (uint8_t i = 0; i < OUT_COUNT; i++) {
      Serial.print(gLedOn[i] ? F("■") : F("□"));
    }
    Serial.println(F("]"));
  }

  if (!execDeviceCmd(id, state)) {
    Serial.println(F("  [X] execDeviceCmd 返回 false → 该功能未启用"));
    Serial.println(F("    检查代码里的 LED_ENABLE / RELAY_ENABLE / MIST_ENABLE 是否为 1"));
    return;
  }

  Serial.print(F("  [6] 执行完成: "));
  Serial.print(dev);
  Serial.print(F(" -> "));
  if (id == DEV_LIGHT) {
    static const uint8_t kPins[OUT_COUNT] = OUT_PINS;
    Serial.print(F("点亮 "));
    Serial.print(gLedLevel);
    Serial.print(F("/"));
    Serial.print(OUT_COUNT);
    Serial.print(F(" 颗   ["));
    for (uint8_t i = 0; i < OUT_COUNT; i++) {
      Serial.print(gLedOn[i] ? F("■") : F("□"));
      Serial.print(F("GPIO"));
      Serial.print(kPins[i]);
      Serial.print(digitalRead(kPins[i]) ? F("=1 ") : F("=0 "));
    }
    Serial.println(F("]"));
  } else {
    Serial.println(state != 0 ? F("开") : F("关"));
  }

  /* 动作执行完立刻上报一次真实状态 */
  publishStatus();
}
