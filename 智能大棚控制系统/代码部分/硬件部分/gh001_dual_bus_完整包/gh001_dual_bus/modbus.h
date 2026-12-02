/* =============================================================================
 *  modbus.h —— 485 总线收发
 *
 *  ★ 两条总线各一套独立函数（transact1/2、readReg1/2、readB1/2），
 *    逻辑完全相同只改了名字与引脚。改协议只需改这里一处。
 * ============================================================================= */

#ifndef GH001_MODBUS_H
#define GH001_MODBUS_H

#include <Arduino.h>

/* ---- 总线1（光感 + CO2 + 风速）---- */
uint16_t transact1(const uint8_t *req, uint16_t len, uint32_t timeoutMs);
bool     readReg1(uint8_t addr, uint16_t reg, uint16_t &val);
bool     readB1  (uint8_t addr, uint16_t reg, uint16_t &val);

/* ---- 总线2（温湿度）---- */
uint16_t transact2(const uint8_t *req, uint16_t len, uint32_t timeoutMs);
bool     readReg2(uint8_t addr, uint16_t reg, uint16_t &val);
bool     readB2  (uint8_t addr, uint16_t reg, uint16_t &val);

#endif  /* GH001_MODBUS_H */
