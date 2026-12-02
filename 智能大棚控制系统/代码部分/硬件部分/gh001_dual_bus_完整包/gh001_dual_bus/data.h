/* =============================================================================
 *  data.h —— 时间与 JSON 上报报文
 * ============================================================================= */
#ifndef GH001_DATA_H
#define GH001_DATA_H

#include <Arduino.h>

/* 取本地时间，格式 "2026-10-13 21:35:00" */
void getBeijingTime(char *out, size_t len);

/* 生成上报用JSON（全部字段 + 执行器状态）*/
void buildJson(char *out, size_t len);

#endif  /* GH001_DATA_H */
