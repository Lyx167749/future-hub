/* =============================================================================
 *  util.h —— 通用工具函数
 *
 *  CRC16 校验、十六进制打印、分隔线、485 失败诊断。
 * ============================================================================= */

#ifndef GH001_UTIL_H
#define GH001_UTIL_H

#include <Arduino.h>

/* Modbus RTU 的 CRC16（多项式 0xA001）*/
uint16_t crc16(const uint8_t *d, uint16_t n);

/* 十六进制打印，用于诊断 */
void hexPrint(const uint8_t *b, uint16_t n);

/* 打印一条分隔线 */
void line();

/* 485 读取失败时打印诊断信息（收到几个字节、十六进制预览）*/
void printFailDiag(uint8_t busNo, uint8_t addr, uint16_t n, const uint8_t *buf);

#endif  /* GH001_UTIL_H */
