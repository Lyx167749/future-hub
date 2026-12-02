/* =============================================================================
 *  serial_cmd.cpp —— 统一串口命令解析器
 *
 *  ★ 为什么必须统一：
 *    Serial.read() 是「破坏性读取」—— 字符一旦被读走就没了。
 *    如果各执行器模块各自 while (Serial.available()) 抢着读，
 *    同一个字符只会被最先执行的那个吃掉，结果就是「输了没反应」。
 *
 *  命令表：
 *    0~5      LED 挡位（0=关闭，1~5=亮度 20/40/60/80/100%）
 *    p / o    喷雾 开 / 关
 *    r1 / r0  继电器1 通 / 断
 *    r2 / r3  继电器2 通 / 断
 *    r9       两个继电器全部断开
 *    m        模拟一条前端指令（自检 MQTT 指令链，不经过网络）
 *    h        显示帮助
 * ============================================================================= */
#include "serial_cmd.h"
#include "actuators.h"
#include "config.h"
#include "globals.h"
#include "mqtt_cmd.h"     /* m 自检要用 onMqttCmd */

/* =============================================================================
 *  统一串口命令解析器
 *
 *  ★ 为什么必须统一：
 *    Serial.read() 是「破坏性读取」—— 字符一旦被读走就没了。
 *    之前 readLedCmd / readMistCmd / readRelayCmd 各自
 *    while (Serial.available()) 抢着读，同一个字符只会被最先执行的那个吃掉。
 *    结果：输入 0 时，继电器的 r0 分支先读到就处理掉了，
 *          LED 永远等不到这个 0 —— 表现为「输 0 但灯没反应」。
 *
 *  现在改为：一次性读走所有字符，按下面的规则统一分发，互不冲突。
 *
 *  命令表：
 *    0~5      LED 档位（0=关闭，1~5=亮度 20/40/60/80/100%）
 *    p / o    喷雾 开 / 关
 *    r1 / r0  继电器1 通 / 断
 *    r2 / r3  继电器2 通 / 断
 *    r9       两个继电器全部断开
 *    h        显示帮助
 * ============================================================================= */
/* ---------------------------------------------------------------------------
 *  readSerialCmd —— 统一串口命令解析器（★全项目唯一读 Serial 的地方）
 *
 *  【功能】
 *    一次性读走串口缓冲里的全部字符，按命令表统一分发：
 *      0~5     LED 挡位（0=关闭，1~5=20/40/60/80/100%）
 *      p / o   喷雾 开 / 关
 *      r1 / r0 继电器1 通 / 断
 *      r2 / r3 继电器2 通 / 断
 *      r9      两个继电器全部断开
 *      m       模拟一条前端指令，自检 MQTT 指令链（不经过网络）
 *      h       显示帮助
 *
 *    ★ 为什么必须统一在这里读：
 *      Serial.read() 是「破坏性读取」—— 字符一旦被读走就没了。
 *      之前三个执行器各自 while(Serial.available()) 抢着读，
 *      同一个字符只会被最先执行的那个吃掉，结果是
 *      「输入 0 但灯没反应」（被继电器分支吃掉了）。
 *
 *  【参数】
 *    无。从 Serial 读取输入。
 *
 *  【返回值】
 *    无（void）。执行结果通过硬件引脚状态与串口回显体现。
 *
 *  ★ 副作用：
 *    - 读空串口接收缓冲
 *    - 内部用 static bool gotR 记住上一个字符是否为 'r'，
 *      以支持 r1 / r0 这种两字符命令
 *    - 可能写GPIO 引脚（LED / 喷雾 / 继电器）
 *
 *  ★ 必须在 readAllSensors() 里最先调用，否则用户刚输入的
 *    指令会被后续逻辑覆盖。
 * --------------------------------------------------------------------------- */
void readSerialCmd() {
  static bool gotR = false;      /* 上一个字符是不是 r */

  while (Serial.available()) {
    char c = (char)Serial.read();

    if (c == '\n' || c == '\r' || c == ' ') { gotR = false; continue; }

    /* r 前缀命令：r1 r0 r2 r3 r9 */
    if (c == 'r' || c == 'R') { gotR = true; continue; }

    if (gotR) {
      gotR = false;
#if RELAY_ENABLE
      switch (c) {
        case '1': relaySet(1, true);  relayPrint(1); return;
        case '0': relaySet(1, false); relayPrint(1); return;
        case '2': relaySet(2, true);  relayPrint(2); return;
        case '3': relaySet(2, false); relayPrint(2); return;
        case '9': relaySet(1, false); relaySet(2, false);
                  relayPrint(1); relayPrint(2); return;
        default: break;
      }
#endif
      Serial.println(F("  未知继电器命令，格式如：r1 / r0 / r2 / r3 / r9"));
      continue;
    }

    /* LED 点亮颗数 0~5（0=全灭，5=全亮）*/
#if LED_ENABLE
    if (c >= '0' && c <= '5') {
      ledSetLevel((uint8_t)(c - '0'));
      continue;
    }
#endif

    /* 喷雾 开 / 关 */
#if MIST_ENABLE
    if (c == 'p' || c == 'P') {
      mistSet(true, true);
      Serial.println(F("  >>> 喷雾已开启"));
      continue;
    }
    if (c == 'o' || c == 'O') {
      mistSet(false, true);
      Serial.println(F("  >>> 喷雾已关闭"));
      continue;
    }
#endif

    /* ★ 自检：键盘输入 m = 模拟一条前端 light 指令，
       不经过 MQTT 直接走一遍解析流程，
       用来判断问题在「MQTT 收不到」还是「解析/执行有问题」。 */
    if (c == 'm' || c == 'M') {
      Serial.println();
      Serial.println(F("  >>> [自检] 模拟前端指令 light state=3"));
      const char *testMsg = "{\"device\":\"light\",\"state\":3}";
      onMqttCmd((char *)MQTT_CMD_TOPIC, (byte *)testMsg, strlen(testMsg));
      continue;
    }

    /* 帮助 */
    if (c == 'h' || c == 'H') {
      Serial.println(F("  命令: 0~5=LED档位(0关) p/o=喷雾 r1r0/r2r3/r9=继电器"));
      Serial.println(F("        m=模拟一条前端指令(自检MQTT指令链)  h=帮助"));
      continue;
    }
  }
}
