/* =============================================================================
 *  data.cpp —— 时间与 JSON 报文生成
 * ============================================================================= */
#include "data.h"
#include "config.h"
#include "globals.h"
#include "actuators.h"   /* ledModeName */

/* ---------------------------------------------------------------------------
 *  getBeijingTime —— 取本地时间并格式化成字符串
 *
 *  【功能】
 *    调用 time() 取当前时间戳，用 localtime_r 转换成本地时间，
 *    再 snprintf 成 "2026-10-14 17:14:41" 的格式写入输出缓冲区。
 *
 *    ★ 依赖 connectWiFi() 里的 configTime() 已把时区设为 GMT+8，
 *      设了时区后 localtime_r 拿到的才是北京时间。
 *    ★ 若发现时间差8 小时，说明时区没设对，
 *      可改用 gmtime_r(&now, &t) 再手动加 8 小时。
 *
 *  【参数】
 *    @param[out] out  输出缓冲区指针，函数会把时间字符串写进去。
 *                     建议至少给 24 字节（19 字符 + 结束符 20 字节）。
 *    @param len       输出缓冲区大小，传给 snprintf 做边界保护。
 *                     缓冲区太小会被截断，不会溢出。
 *
 *  【返回值】
 *    无（void）。结果直接写入 out 指向的缓冲区。
 *
 *  ★ 副作用：只写调用方提供的缓冲区，不修改任何全局状态。
 * --------------------------------------------------------------------------- */
void getBeijingTime(char *out, size_t len) {
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  snprintf(out, len, "%04d-%02d-%02d %02d:%02d:%02d",
           t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
           t.tm_hour, t.tm_min, t.tm_sec);
}

/* ---------------------------------------------------------------------------
 *  buildJson —— 生成上报到MQTT 数据主题的 JSON
 *
 *  【功能】
 *    把全部传感器读数与执行器状态拼成一条严格的 JSON 报文。
 *
 *    ★ 用「逐段追加」而不是一个大snprintf：
 *         n  = snprintf(out, len, "基础字段...", ...);
 *         n += snprintf(out + n, len - n, "追加字段...", ...);
 *      这样 MIST_ENABLE / LED_ENABLE / RELAY_ENABLE 的各种组合
 *      都不会字段错位或产生非法 JSON（四种组合已实测验证）。
 *    ★ 每次追加都判断 n > 0 && n < (int)len，防止缓冲区溢出。
 *    ★ gSoil 为负表示探头悬空等异常，上报时改成 0，不发负数给云端。
 *
 *  【参数】
 *    @param[out] out  输出缓冲区指针，JSON 字符串写入这里。
 *                     ★ 必须 ≥320 字节，字段多，缓冲区小了会被截断成非法 JSON。
 *    @param len       缓冲区大小，每次 snprintf 都用它限制写入长度。
 *
 *  【返回值】
 *    无（void）。结果直接写入 out。生成的 JSON 形如：
 *      {"deviceId":"gh001","temp":26.2,...,"dataTime":"2026-10-14 17:14:41"}
 *
 *  ★ 副作用：只写 out 缓冲区，不修改任何全局状态。
 * --------------------------------------------------------------------------- */
void buildJson(char *out, size_t len) {
  char ts[24];
  getBeijingTime(ts, sizeof(ts));
  /* gSoil 为负表示读数异常（探头悬空等），上报 0 而不是负数 */
  float soilOut = (gSoil < 0.0f) ? 0.0f : gSoil;

  /* 先拼「传感器数据 + 时间」，再按开关追加执行器字段，
     这样 MIST_ENABLE / LED_ENABLE 的各种组合都不会错位或产生非法 JSON。*/
  int n = snprintf(out, len,
           "{\"deviceId\":\"%s\",\"temp\":%.1f,\"humi\":%.1f,"
           "\"co2\":%u,\"ph\":%.1f,\"lux\":%.0f,\"wind\":%.1f,"
           "\"soil\":%.1f",
           DEVICE_ID, gTemp, gHumi, gCO2, gPh, gLight, gWind, soilOut);

#if MIST_ENABLE
  if (n > 0 && n < (int)len)
    n += snprintf(out + n, len - n,
             ",\"spray\":%d,\"sprayMode\":\"cmd\",\"sprayCount\":%u",
             gSpraying ? 1 : 0,
             (unsigned long)gSprayCount);
#else
  if (n > 0 && n < (int)len)
    n += snprintf(out + n, len - n,
             ",\"spray\":0,\"sprayMode\":\"off\",\"sprayCount\":0");
#endif

#if LED_ENABLE
  if (n > 0 && n < (int)len)
    n += snprintf(out + n, len - n,
             ",\"led\":%u,\"ledMode\":\"%s\",\"ledLevel\":%u",
             (unsigned long)gLedLevel, ledModeName(LED_MODE), (unsigned long)gLedLevel);
#else
  if (n > 0 && n < (int)len)
    n += snprintf(out + n, len - n,
             ",\"led\":0,\"ledMode\":\"off\"");
#endif

#if RELAY_ENABLE
  if (n > 0 && n < (int)len)
    n += snprintf(out + n, len - n,
             ",\"relay1\":%d,\"relay2\":%d",
             gRelay1On ? 1 : 0, gRelay2On ? 1 : 0);
#else
  if (n > 0 && n < (int)len)
    n += snprintf(out + n, len - n, ",\"relay1\":0,\"relay2\":0");
#endif

  if (n > 0 && n < (int)len)
    snprintf(out + n, len - n, ",\"dataTime\":\"%s\"}", ts);
}
