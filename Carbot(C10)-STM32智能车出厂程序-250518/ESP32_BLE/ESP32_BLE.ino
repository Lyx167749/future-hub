/*
 * ESP32-S3  <--BLE-->  i6328a蓝牙模块(挂STM32的USART3)  <-->  Carbot C10 主控
 * 蓝牙连通测试版 2026-11-21
 *
 * 功能:
 *   1. 上电扫描并按名连接 i6328a(从机), 连上后每 1s 发一次 $LINK! 心跳
 *   2. 电脑串口助手输入的指令(如 $P,1,1000,0!)透传到 BLE -> STM32
 *   3. STM32 经 BLE 回上来的帧(ACK/ARRIVED/WAIT_GO/PATH_DONE/GO/AV|/BT:)打印到串口
 *      并自动忽略发给步进电机的 {#006P...!} 帧
 *
 * 使用前必做:
 *   - Arduino IDE 装库: 工具 -> 管理库 -> 搜 "NimBLE-Arduino" 安装(h2zero版)
 *   - 开发板选: esp32 -> ESP32S3 Dev Module
 *   - 下面 CAR_BLE_NAME / 三个UUID 按你的 i6328a 实际值修改(用手机"BLE调试助手"扫)
 */
#include <Arduino.h>
#include <NimBLEDevice.h>

/* ============ 可修改配置 ============ */
#define CAR_BLE_NAME     "i6328a"     // i6328a 广播名(手机能扫到的名字)
#define SVC_UUID         "FFE0"       // 服务UUID
#define CHR_WRITE_UUID   "FFE1"       // 写特征: ESP32 -> STM32
#define CHR_NOTIFY_UUID  "FFE2"       // 通知特征: STM32 -> ESP32
#define HEARTBEAT_MS     1000         // 心跳周期(必须 < STM32 的 3000ms 超时)
#define SCAN_MS          3000         // 每次扫描时长
#define RETRY_MS         3000         // 掉线后重扫间隔

/* ============ 内部状态 ============ */
static NimBLEClient*  pClient   = nullptr;
static NimBLERemoteCharacteristic* pTx = nullptr;   // FFE1 写
static NimBLERemoteCharacteristic* pRx = nullptr;   // FFE2 通知
static NimBLEAddress  foundAddr;
static bool           connected   = false;
static unsigned long  lastHb      = 0;
static unsigned long  lastScan    = 0;

void sendCmd(const char* cmd);   // 前置声明(connectCar 在 sendCmd 定义之前调用它)

/* STM32 发来的帧: 打印到串口; 过滤掉步进电机帧 */
static void onNotify(NimBLERemoteCharacteristic* /*c*/, uint8_t* data, size_t len, bool /*isNotify*/) {
  String s;
  s.reserve(len + 1);
  for (size_t i = 0; i < len; i++) s += (char)data[i];
  s.trim();
  if (s.length() == 0) return;

  // 忽略总线步进电机指令帧 {#006P...!} / #006P...!
  if (s.startsWith("{#") || s.startsWith("#")) return;

  Serial.print("[STM32] ");
  Serial.println(s);
}

/* 连上后的回调: 订阅通知 */
static bool subscribeNotify() {
  NimBLERemoteService* pSvc = pClient->getService(SVC_UUID);
  if (!pSvc) { Serial.println("[ERR] service not found"); return false; }

  pTx = pSvc->getCharacteristic(CHR_WRITE_UUID);
  pRx = pSvc->getCharacteristic(CHR_NOTIFY_UUID);
  if (!pTx || !pRx) { Serial.println("[ERR] characteristic not found"); return false; }

  if (pRx->canNotify()) {
    pRx->subscribe(true, onNotify);
  }
  return true;
}

/* 扫描 i6328a */
static bool scanCar() {
  NimBLEScan* pScan = NimBLEDevice::getScan();
  pScan->setActiveScan(true);
  pScan->setInterval(100);
  pScan->setWindow(99);
  NimBLEScanResults res = pScan->start(SCAN_MS, false);

  for (int i = 0; i < res.getCount(); i++) {
    NimBLEAdvertisedDevice dev = res.getDevice(i);
    String name = dev.getName().c_str();
    Serial.print("[SCAN] "); Serial.println(name.length() ? name : "(unnamed)");
    if (name.indexOf(CAR_BLE_NAME) >= 0) {
      foundAddr = dev.getAddress();
      Serial.print("[FOUND] "); Serial.println(name);
      return true;
    }
  }
  return false;
}

/* 连接 */
static bool connectCar() {
  Serial.print("[BT] connecting to "); Serial.println(foundAddr.toString().c_str());
  pClient = NimBLEDevice::createClient();
  if (!pClient->connect(foundAddr)) {
    Serial.println("[ERR] connect failed");
    NimBLEDevice::deleteClient(pClient);
    pClient = nullptr;
    return false;
  }
  if (!subscribeNotify()) {
    pClient->disconnect();
    NimBLEDevice::deleteClient(pClient);
    pClient = nullptr;
    return false;
  }
  connected = true;
  Serial.println("[BT] connected");
  sendCmd("$LINK!");          // 连上立即发一次心跳, 让STM32的XCOM打印 connected
  lastHb = millis();
  return true;
}

/* 发指令到 STM32 */
void sendCmd(const char* cmd) {
  if (!connected || pTx == nullptr) {
    Serial.println("[ERR] not connected, ignored");
    return;
  }
  pTx->writeValue((uint8_t*)cmd, strlen(cmd), false);   // false = Write No Response
  Serial.print("[TX] "); Serial.println(cmd);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\r\n==== ESP32 <-> Carbot C10 BLE bridge ====");
  Serial.print("[INIT] target: "); Serial.println(CAR_BLE_NAME);
  Serial.println("[HELP] type command in Serial Monitor, e.g.:");
  Serial.println("   $LINK!             heartbeat");
  Serial.println("   $P,1,1000,0!       add path seg (m:1FWD 5TL 6TR ...)");
  Serial.println("   $PS!               start path");
  Serial.println("   $PG!               go at node");
  Serial.println("   $AVA! / $AVX!      avoidance on/off");
  Serial.println("   $AVD!              avoidance debug");
  Serial.println("   $PC! / $PX!        clear / abort path");

  NimBLEDevice::init("ESP32_C10_CTRL");
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);   // 发射功率最大, 增强连接稳定性
  lastScan = millis() - RETRY_MS;           // 让 loop 立即开始第一次扫描
}

void loop() {
  /* 未连接: 周期性扫描重连 */
  if (!connected) {
    if (millis() - lastScan >= RETRY_MS) {
      lastScan = millis();
      if (scanCar()) connectCar();
    }
  } else {
    /* 已连接: 检查是否掉线 */
    if (pClient && !pClient->isConnected()) {
      Serial.println("[BT] link lost");
      connected = false;
      pTx = pRx = nullptr;
      NimBLEDevice::deleteClient(pClient);
      pClient = nullptr;
      lastScan = millis() - RETRY_MS;
    } else {
      /* 心跳保活 (必须 < 3000ms) */
      if (millis() - lastHb >= HEARTBEAT_MS) {
        lastHb = millis();
        sendCmd("$LINK!");
      }
    }
  }

  /* 串口输入 -> BLE 透传 */
  while (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line.length()) sendCmd(line.c_str());
  }

  delay(5);
}
