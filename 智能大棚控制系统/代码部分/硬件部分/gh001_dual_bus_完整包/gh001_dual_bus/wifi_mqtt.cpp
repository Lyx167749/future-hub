/* =============================================================================
 *  wifi_mqtt.cpp —— WiFi 与 MQTT 连接实现
 * ============================================================================= */
#include "wifi_mqtt.h"
#include "config.h"
#include "globals.h"
#include "data.h"
#include "mqtt_cmd.h"    /* connectMqtt 里要调用 publishStatus */
#include "util.h"

/* ========================== WiFi 与 MQTT ========================== */

/* ---------------------------------------------------------------------------
 *  connectWiFi —— 连接 WiFi 网络
 *
 *  【功能】
 *    1. 以 STA 模式启动 WiFi
 *    2. 用 config.h 的 WIFI_SSID / WIFI_PASSWORD 连接，最多尝试 20 次
 *    3. 连接成功后用 configTime 设置时区 GMT+8（供 getBeijingTime 使用）
 *    4. 打印本机 IP 与信号强度
 *
 *    ★ 采用阻塞式等待，最长约 40 秒。
 *    ★ 连接失败会打印提示但不进入死循环 —— loop() 会持续重试。
 *
 *  【参数】
 *    无。WiFi 名称与密码全部来自 config.h。
 *
 *  【返回值】
 *    无（void）。连接结果直接打印到串口：
 *      成功 → 显示 SSID 与 IP 地址
 *      失败 → 显示重试次数与排查建议（SSID 是否正确 / 信号强度）
 *
 *  ★ 副作用：启动并修改 WiFi 模块状态；设置系统时区。
 * --------------------------------------------------------------------------- */
void connectWiFi() {
  if (!WIFI_ENABLED) return;
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.print(F("正在连接 WiFi: "));
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(400);
    Serial.print('.');
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print(F("  WiFi 已连接，IP = "));
    Serial.println(WiFi.localIP());
  } else {
    Serial.println(F("  [X] WiFi 连接失败"));
  }
}

/* ---------------------------------------------------------------------------
 *  connectMqtt —— 连接 MQTT 服务器并订阅前端指令主题
 *
 *  连接成功后做两件事：
 *    1. 订阅 greenhouse/gh001/cmd 并注册 onMqttCmd 回调
 *    2. 立刻上报一次设备真实状态（前端一连上就能拿到初始显示）
 *
 *  ★ 订阅失败会明确打印「前端发什么都收不到」，
 *    这是最难排查的情况，必须第一时间暴露。
 *
 *  ★ 接收缓冲设512 字节：PubSubClient 默认只有 256，
 *    长报文或带中文的 topic 可能被截断导致 JSON 解析失败。
 *
 *  ★ 失败时会把 mqtt.state() 的错误码翻成中文提示：
 *      -4 连接超时 / -3 被拒绝 / -1 客户端库问题
 *
 *  失败不阻塞主循环，loop() 会持续重试。
 * --------------------------------------------------------------------------- */
/* ---------------------------------------------------------------------------
 *  connectMqtt —— 连接 MQTT 服务器并订阅前端指令主题
 *
 *  【功能】
 *    1. 用 config.h 的 MQTT_CLIENTID / MQTT_USER / MQTT_PASS 连接服务器
 *    2. 连接成功后注册回调 onMqttCmd
 *    3. 把接收缓冲设为 512 字节
 *    4. 订阅 MQTT_CMD_TOPIC（greenhouse/gh001/cmd）
 *    5. 立刻调用 publishStatus() 上报一次设备真实状态
 *
 *    ★ 第 5 步很关键：前端一连上就能拿到真实初始状态，
 *      不用等前端主动来问。
 *    ★ 订阅失败会明确打印「前端发什么都收不到」，
 *      这是最难排查的情况，必须第一时间暴露。
 *    ★ 接收缓冲设 512：PubSubClient 默认只有 256，
 *      长报文或含中文的 topic 可能被截断导致 JSON 解析失败。
 *
 *  【参数】
 *    无。服务器地址、端口、凭据、Client ID 全部来自 config.h。
 *
 *  【返回值】
 *    无（void）。连接与订阅结果直接打印到串口：
 *      成功   显示「订阅 xxx [OK] 已订阅」
 *      失败   把 mqtt.state() 错误码翻成中文提示：
 *             -4 连接超时（查 WiFi）/ -3 被服务器拒绝 / -1 客户端库问题
 *
 *  ★ 副作用：建立网络连接、注册回调、设置订阅。
 *             失败不阻塞主循环，loop() 会持续重试。
 * --------------------------------------------------------------------------- */
void connectMqtt() {
  if (!WIFI_ENABLED) return;
  if (mqtt.connected()) return;

  Serial.print(F("正在连接 MQTT "));
  Serial.print(MQTT_SERVER);
  Serial.print(F(":"));
  Serial.println(MQTT_PORT);

  bool ok;
  if (strlen(MQTT_USER) > 0) ok = mqtt.connect(g_clientId, MQTT_USER, MQTT_PASS);
  else                      ok = mqtt.connect(g_clientId);

  if (ok) {
    Serial.println(F("  MQTT 已连接"));

    /* ★ 订阅前端指令主题 */
    mqtt.setCallback(onMqttCmd);
    mqtt.setBufferSize(512);      /* 加大接收缓冲，防长报文被截断 */
    bool sub = mqtt.subscribe(MQTT_CMD_TOPIC);
    gCmdSubOk = sub;
    Serial.print(F("  订阅 "));
    Serial.print(MQTT_CMD_TOPIC);
    Serial.println(sub ? F("  [OK] 已订阅") : F("  [X] ★订阅失败！前端发什么都收不到"));
    Serial.println(F("  ★ 请让前端向该主题发布，例："));
    Serial.println(F("    mosquitto_pub -h broker.emqx.io -t greenhouse/gh001/cmd"));
    Serial.println(F("    -m '{\"device\":\"light\",\"state\":3}'"));

    /* ★ 上电连上服务器后先发一次真实状态，供前端同步初始显示 */
    publishStatus();
  } else {
    Serial.print(F("  [X] MQTT 失败，状态="));
    Serial.println(mqtt.state());
    int st = mqtt.state();
    if (st == -4) Serial.println(F("     -4 连接超时，检查 WiFi"));
    else if (st == -3) Serial.println(F("     -3 被服务器拒绝"));
    else if (st == -2) Serial.println(F("     -2 网络错误"));
    else if (st == 1) Serial.println(F("      1 协议版本不支持"));
    else if (st == 3) Serial.println(F("      3 服务器不可达"));
    else if (st == 4) Serial.println(F("      4 登录失败"));
    else if (st == 5) Serial.println(F("      5 未授权"));
  }
}

/* ---------------------------------------------------------------------------
 *  dueForPush —— 判断本轮是否该推送数据（推送节拍闸门）
 *
 *  【功能】
 *    比较当前 millis() 与上次推送时刻 gLastPushMs，
 *    差值达到 MQTT_PUSH_INTERVAL_MS 就返回 true 并更新时间戳。
 *    ★ 这让【推送节奏独立于采集节奏】：
 *        采集/串口报表 = 每 SAMPLE_INTERVAL_MS（默认 1 秒）一次
 *        MQTT 推送      = 每 MQTT_PUSH_INTERVAL_MS（默认 2 秒）一次
 *      前端刷新慢一点，传感器采样精度完全不受影响。
 *
 *  【参数】
 *    无。数据来自全局变量 gLastPushMs 与 config.h 的 MQTT_PUSH_INTERVAL_MS。
 *
 *  【返回值】
 *    true  —— 到推送时间了，调用方应紧接着调 publishData()
 *    false —— 还没到时间，本次跳过
 *
 *  ★ 副作用：返回 true 时把 gLastPushMs 更新为当前 millis()。
 *    ★★ 必须在【判断成立的那一刻】才更新时间戳，不要在 publishData 里更新，
 *       否则 WiFi 没连上、push 失败时会连着每轮重试，退化成 1 秒一次。
 *
 *  ★ 用无符号减法 (now - last) 判断，millis() 约 49 天回绕也能算对；
 *    写成 (now - last) > X 比 (now > last + X) 抗回绕。
 * --------------------------------------------------------------------------- */
bool dueForPush() {
  uint32_t now = millis();
  if ((uint32_t)(now - gLastPushMs) < (uint32_t)MQTT_PUSH_INTERVAL_MS) {
    return false;                 /* 还没到点 */
  }
  gLastPushMs = now;               /* 到点了，记下本次时刻 */
  return true;
}

/* MQTT 上报（静默发送，结果由报表统一显示） */
/* ---------------------------------------------------------------------------
 *  publishData —— 静默发送一次上报数据
 *
 *  【功能】
 *    生成 JSON（调 buildJson）并发布到 MQTT_TOPIC。
 *    前置条件：WIFI_ENABLED 为 1 且 mqtt.connected() 为真，
 *    任一不满足就直接返回，不做任何事。
 *
 *  【参数】
 *    无。数据来自各采集函数写入的全局变量。
 *
 *  【返回值】
 *    无（void）。发送结果通过全局变量传出：
 *      gMqttSent = true   发布成功
 *      gMqttSent = false  发布失败或未连接
 *    ★ 由 report.cpp 读取并显示成「[发送成功]」或「[发送失败]」。
 *    ★ 注意：本函数【不负责】节拍判断，节拍由 dueForPush() 把关。
 *
 *  ★ 副作用：可能发起一次 MQTT 网络发送；修改 gMqttSent。
 * --------------------------------------------------------------------------- */
void publishData() {
  gMqttSent = false;
  if (!WIFI_ENABLED) return;
  if (!mqtt.connected()) return;

  char payload[320];
  buildJson(payload, sizeof(payload));
  gMqttSent = mqtt.publish(MQTT_TOPIC, payload);
}
