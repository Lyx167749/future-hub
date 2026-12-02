/* =============================================================================
 *  modbus.cpp —— 485 总线收发实现
 * ============================================================================= */

#include "modbus.h"
#include "util.h"
#include "config.h"
#include "globals.h"

/* ★ buf1 / len1 的实体定义在 globals.cpp（唯一一处）
   这里通过 globals.h 的 extern 声明直接使用，
   ★ 本文件【绝不能】再写一遍uint8_t buf1[128];
   否则链接期会报 multiple definition of `buf1'。*/

/* ---------------------------------------------------------------------------
 *  transact1 —— 总线1 收发一帧（底层收发，只管字节不解析）
 *
 *  【功能】
 *    完成一次 Modbus 请求的发送与应答接收：
 *      1. 发送前清空接收缓冲（避免上次残留）
 *      2. DE 拉高 → 切换到发送态
 *      3. 写入数据并 flush（flush 会等到UART 真正发完）
 *      4. DE 拉低 → 切回接收态
 *      5. 循环接收直到超时
 *
 *  ★ 485 是半双工，必须自己控制 DE 方向。
 *  ★ flush 后仍要延迟 T_AFTER_FLUSH_US：
 *    485 停止位需要时间回稳，收发器切换方向太早会截断最后一个字节。
 *
 *  【参数】
 *    @param req        待发送字节的指针（完整 Modbus 请求帧，
 *                      已含从站地址、功能码、寄存器地址、数量、CRC）
 *    @param len        请求帧字节数，本项目固定为 8
 *    @param timeoutMs  等待应答的最长毫秒数，来自 config.h 的
 *                      RX_TIMEOUT（当前 800）
 *
 *  【返回值】
 *    @return 实际收到的字节数。
 *            >0   收到了数据，字节存入 buf1、长度存入 len1，
 *                 交由 readReg1 做帧头搜索与 CRC 校验
 *            0    超时，一个字节都没收到。
 *                 → 查：模块供电 / A-B 接反 / GND 没共地 / TXD-RXD 接反
 * --------------------------------------------------------------------------- */
uint16_t transact1(const uint8_t *req, uint16_t len, uint32_t timeoutMs) {
  uint16_t g = 0;
  while (Bus1.available() && g++ < 1024) { Bus1.read(); }
  len1 = 0;
  delay(2);
  g = 0;
  while (Bus1.available() && g++ < 1024) { Bus1.read(); }
  len1 = 0;

  digitalWrite(BUS1_DE_PIN, HIGH);
  delayMicroseconds(T_BEFORE_TX_US);
  Bus1.write(req, len);
  Bus1.flush();
  delayMicroseconds(T_AFTER_FLUSH_US);
  digitalWrite(BUS1_DE_PIN, LOW);
  delay(T_AFTER_DE_LOW_MS);

  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    while (Bus1.available()) {
      uint8_t b = (uint8_t)Bus1.read();
      if (len1 < sizeof(buf1)) buf1[len1++] = b;
    }
    delay(1);
  }
  return len1;
}

/* ---------------------------------------------------------------------------
 *  readReg1 —— 总线1 读单个保持寄存器（功能码 03）
 *
 *  【功能】
 *    组装 8 字节请求帧发给从站，再解析 9 字节应答帧取出寄存器值。
 *    ★ 会「搜索帧头」而不是直接取前 7 字节：
 *      总线可能存在前导噪声或上次残留，真实帧不一定从第 0 位开始，
 *      所以遍历查找「地址 + 功能码」匹配的位置再解析。
 *    ★ 功能码最高位为 1 表示从站返回异常码（如 0x83 非法功能码）。
 *
 *  【参数】
 *    @param addr      目标从站的 Modbus 地址（1~247），
 *                     取自 config.h 的 *_ADDR 宏
 *    @param reg       要读取的寄存器地址（16 位），
 *                     取自 config.h 的 *_REG 宏
 *    @param[out] val  【输出参数】读取成功时写入寄存器原始值。
 *                     这是引用参数（uint16_t &），函数直接改调用方的变量。
 *                     ★ 失败时该变量保持原值不被修改
 *
 *  【返回值】
 *    @return true  读取成功，val 已写入有效值。需同时满足 4 个条件：
 *                     ① 收到 ≥7 字节 ② 找到帧头
 *                     ③ 功能码无异常位且字节数=2 ④ CRC 校验通过
 *            false 读取失败，val 未被修改。四种失败原因：
 *                     ① 超时未收到  ② 找不到帧头
 *                     ③ 从站返回异常码  ④ CRC 校验不过
 * --------------------------------------------------------------------------- */
bool readReg1(uint8_t addr, uint16_t reg, uint16_t &val) {
  uint8_t req[8] = {addr, 0x03,
                     (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF),
                     0x00, 0x01, 0x00, 0x00};
  uint16_t c = crc16(req, 6);
  req[6] = (uint8_t)(c & 0xFF);
  req[7] = (uint8_t)(c >> 8);

  uint16_t n = transact1(req, 8, RX_TIMEOUT);
  if (n < 7) return false;

  int st = -1;
  for (uint16_t i = 0; i + 5 <= n; i++) {
    if (buf1[i] == addr && buf1[i + 1] == 0x03) { st = (int)i; break; }
  }
  if (st < 0) return false;

  uint8_t *p = buf1 + st;
  if (st + 7 > n) return false;
  if ((p[1] & 0x80) != 0) return false;
  if (p[2] != 0x02) return false;

  uint16_t rc = (uint16_t)(p[5] | ((uint16_t)p[6] << 8));
  if (rc != crc16(p, 5)) return false;

  val = (uint16_t)(((uint16_t)p[3] << 8) | p[4]);
  return true;
}

/* ---------------------------------------------------------------------------
 *  readB1 —— 带重试的总线1 读取（对外推荐使用这个）
 *
 *  【功能】
 *    循环调用 readReg1，最多尝试 REG_RETRY_TIMES 次。
 *    485 总线易受干扰，单次失败不代表设备不在，
 *    重试能过滤偶发干扰脉冲，比失败就放弃可靠得多。
 *
 *  【参数】
 *    @param addr      目标从站的 Modbus 地址
 *    @param reg       要读取的寄存器地址
 *    @param[out] val  【输出参数】任一次尝试成功后写入寄存器值。
 *                     ★ 全部失败时不会被修改
 *
 *  【返回值】
 *    @return true  REG_RETRY_TIMES 次中至少一次成功，val 有效
 *            false 连续 REG_RETRY_TIMES 次（config.h 定义，默认 3）
 *                   全部失败，val 未被修改。
 *                   ★ 此时应去查接线/波特率/设备地址，
 *                     重试再多也解决不了硬件问题
 * --------------------------------------------------------------------------- */
bool readB1(uint8_t addr, uint16_t reg, uint16_t &val) {
  for (uint8_t i = 0; i < REG_RETRY_TIMES; i++) {
    if (readReg1(addr, reg, val)) return true;
    if (i + 1 < REG_RETRY_TIMES) delay(30);
  }
  return false;
}

/* =============================================================================
 *  ============ 以下：总线2 收发（与上面完全相同，只改了名字和引脚）========
 * ============================================================================= */
/* ★ buf2 / len2 的实体定义同样在 globals.cpp，本文件只用不定义 */

/* ---------------------------------------------------------------------------
 *  transact2 —— 总线2 收发一帧
 *
 *  【功能】
 *    与 transact1 完全相同：清缓冲 → DE 拉高 → 发 → flush → DE 拉低 → 收。
 *    仅把Bus1/BUS1_DE_PIN 换成 Bus2/BUS2_DE_PIN。
 *
 *  【参数】
 *    @param req        待发送的字节指针（完整 Modbus 请求帧）
 *    @param len        请求帧字节数，本项目固定 8
 *    @param timeoutMs  等待应答超时毫秒数，来自 RX_TIMEOUT
 *
 *  【返回值】
 *    @return 实际收到的字节数（0 = 超时未收到）。
 *            字节存入 buf2、长度存入 len2，由 readReg2 解析
 *
 *  ★ 保留两份独立代码是为了让两条总线互不影响
 *    （历史上共用一套时会互相干扰），代价是改协议要改两处。
 * --------------------------------------------------------------------------- */
uint16_t transact2(const uint8_t *req, uint16_t len, uint32_t timeoutMs) {
  uint16_t g = 0;
  while (Bus2.available() && g++ < 1024) { Bus2.read(); }
  len2 = 0;
  delay(2);
  g = 0;
  while (Bus2.available() && g++ < 1024) { Bus2.read(); }
  len2 = 0;

  digitalWrite(BUS2_DE_PIN, HIGH);
  delayMicroseconds(T_BEFORE_TX_US);
  Bus2.write(req, len);
  Bus2.flush();
  delayMicroseconds(T_AFTER_FLUSH_US);
  digitalWrite(BUS2_DE_PIN, LOW);
  delay(T_AFTER_DE_LOW_MS);

  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    while (Bus2.available()) {
      uint8_t b = (uint8_t)Bus2.read();
      if (len2 < sizeof(buf2)) buf2[len2++] = b;
    }
    delay(1);
  }
  return len2;
}
/* ---------------------------------------------------------------------------
 *  readReg2 —— 总线2 读单个保持寄存器（功能码 03）
 *
 *  【功能】
 *    与 readReg1 完全相同：组装 8 字节请求 → 搜索帧头 → 校验 CRC → 取值。
 *    仅把总线与缓冲换成 Bus2 / buf2 / len2。
 *
 *  【参数】
 *    @param addr      目标从站的 Modbus 地址
 *    @param reg       要读取的寄存器地址
 *    @param[out] val  【输出参数】成功时写入寄存器值，失败时不修改
 *
 *  【返回值】
 *    @return true  读取成功（帧头找到 + 无异常码 + 字节数=2 + CRC 通过）
 *            false 读取失败（超时 / 无帧头 / 异常码 / CRC 错），val 未修改
 * --------------------------------------------------------------------------- */
bool readReg2(uint8_t addr, uint16_t reg, uint16_t &val) {
  uint8_t req[8] = {addr, 0x03,
                     (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF),
                     0x00, 0x01, 0x00, 0x00};
  uint16_t c = crc16(req, 6);
  req[6] = (uint8_t)(c & 0xFF);
  req[7] = (uint8_t)(c >> 8);

  uint16_t n = transact2(req, 8, RX_TIMEOUT);
  if (n < 7) return false;

  int st = -1;
  for (uint16_t i = 0; i + 5 <= n; i++) {
    if (buf2[i] == addr && buf2[i + 1] == 0x03) { st = (int)i; break; }
  }
  if (st < 0) return false;

  uint8_t *p = buf2 + st;
  if (st + 7 > n) return false;
  if ((p[1] & 0x80) != 0) return false;
  if (p[2] != 0x02) return false;

  uint16_t rc = (uint16_t)(p[5] | ((uint16_t)p[6] << 8));
  if (rc != crc16(p, 5)) return false;

  val = (uint16_t)(((uint16_t)p[3] << 8) | p[4]);
  return true;
}

/* ---------------------------------------------------------------------------
 *  readB2 —— 带重试的总线2 读取（对外推荐使用）
 *
 *  【功能】
 *    循环调用 readReg2 最多 REG_RETRY_TIMES 次，过滤偶发干扰。
 *
 *  【参数】
 *    @param addr      目标从站的 Modbus 地址
 *    @param reg       要读取的寄存器地址
 *    @param[out] val  【输出参数】成功时写入寄存器值，全部失败时不修改
 *
 *  【返回值】
 *    @return true  多次尝试中至少一次成功
 *            false 连续 REG_RETRY_TIMES 次全部失败，val 未修改
 * --------------------------------------------------------------------------- */
bool readB2(uint8_t addr, uint16_t reg, uint16_t &val) {
  for (uint8_t i = 0; i < REG_RETRY_TIMES; i++) {
    if (readReg2(addr, reg, val)) return true;
    if (i + 1 < REG_RETRY_TIMES) delay(30);
  }
  return false;
}
