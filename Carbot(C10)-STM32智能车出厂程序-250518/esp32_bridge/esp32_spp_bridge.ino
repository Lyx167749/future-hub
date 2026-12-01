/*
  Carbot-32 (STM32 C10 智能车)  <->  ESP32  蓝牙双向桥接程序
  ----------------------------------------------------------------
  连接方式（无需改小车任何硬件/代码）：
    - 小车板载“蓝牙接口”已接在 USART3(PB10/PB11)，与 485 总线共用同一串口。
    - 把一块经典蓝牙模块(HC-05 / HC-06 / DX2002 的 SPP 模式)插到该接口即可。
    - ESP32 作为 SPP 客户端，经蓝牙去连这块模块，双方就像两根“无线串口线”。

  双向数据流：
    [下行] 电脑串口监视器输入 $XXX! 指令 -> ESP32 -> 蓝牙 -> 小车 USART3 -> 执行
    [上行] 小车回传 ODO|... / CAR|... 遥测 -> 蓝牙 -> ESP32 -> 串口监视器打印

  小车可识别的 $ 指令（发任意一条即可控制）：
    $WAKE!   切手动并停车
    $QJ!     前进        $HT!     后退
    $ZZ!     左转        $YZ!     右转
    $ZPY!    右平移      $YPY!    左平移
    $TZ!     停车(手动)  $DJR!    停车(手动)
    $MODE!   手动->循迹->避障 循环切换
    $XJBZ!   智能循迹(ai_mode=1)
    $ZYBZ!   自动避障(ai_mode=2)

  重要配置：
    1) 小车 USART3 波特率 = 115200。HC-05 出厂多为 9600，需先改模块波特率：
         AT+UART=115200,0,0   （用 USB-TTL 连模块，115200 是模块自身的 AT 波特）
       若不改，ESP32 连上后小车收不到指令。
    2) 把下面 CAR_BT_NAME 改成你蓝牙模块实际广播名（用手机 nRF Connect 扫一下确认）。
    3) 若你的模块是 BLE(如 HM-10/DX2002 的 BLE 模式)，SPP 连不上，需要 NimBLE 版本
       —— 告诉我，我给你换一版。

  硬件注意：
    - 小车蓝牙模块按底板丝印接 5V（模块自带稳压到 3.3V）。
    - ESP32 只用 USB 连电脑写程序+看输出，不用接小车任何线。
*/

#include "BluetoothSerial.h"
BluetoothSerial SerialBT;

// ====== 改成你小车蓝牙模块的实际名称 ======
#define CAR_BT_NAME    "HC-05"

// 上行遥测里要过滤掉的“总线帧”前缀（#...! 是 485 步进电机回包，不是给ESP32看的）
bool isBusFrame(const String& s) {
  return s.startsWith("#");
}

void setup() {
  Serial.begin(115200);
  Serial.println("=== ESP32 <-> Carbot-32 SPP 蓝牙桥接 ===");

  // true = 主模式(主动去连小车蓝牙)；名字随意
  if (!SerialBT.begin("ESP32-CarBridge", true)) {
    Serial.println("! BluetoothSerial 初始化失败");
    while (1);
  }
  Serial.printf("正在连接小车蓝牙: %s ...\n", CAR_BT_NAME);
}

void loop() {
  // ---- 自动重连 ----
  if (!SerialBT.connected()) {
    static uint32_t lastTry = 0;
    if (millis() - lastTry > 2000) {
      lastTry = millis();
      Serial.printf("尝试连接 %s ...\n", CAR_BT_NAME);
      SerialBT.connect(CAR_BT_NAME);
    }
  }

  // ---- 下行：USB串口 -> 蓝牙 -> 小车 ----
  // 在电脑串口监视器里直接敲 $QJ! 回车即可，也可发单字符 W/S/A/D/Q/E/X/R/C/P
  if (Serial.available()) {
    String s = Serial.readStringUntil('\n');
    s.trim();
    if (s.length()) {
      SerialBT.print(s);                 // 小车以 '!' 为结束符，无需额外换行
      Serial.print(">> 下发: "); Serial.println(s);
    }
  }

  // ---- 上行：蓝牙 -> 过滤 -> 串口监视器 ----
  while (SerialBT.available()) {
    String line = SerialBT.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;
    if (isBusFrame(line)) continue;      // 丢弃 485 总线回包，不显示

    if (line.startsWith("ODO|")) {
      Serial.println("[里程] " + line);
    } else if (line.startsWith("CAR|")) {
      Serial.println("[ACK ] " + line);
    } else {
      Serial.println("[小车] " + line);
    }
  }

  delay(10);
}
