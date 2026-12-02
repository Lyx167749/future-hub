/* =============================================================================
 *  wifi_mqtt.h —— WiFi 与 MQTT 连接
 *
 *  ★★ 文件名必须避开 network.h ★★
 *    ESP32 core 3.x 的 WiFiGeneric.h 里有 `#include "Network.h"`，
 *    编译器找头文件时【工程目录优先于库目录】，
 *    一旦本工程存在 network.h，就会把 core 的 Network 库头文件顶掉，
 *    导致 NetworkInterface / arduino_event_t 等类型全部找不到，
 *    编译时刷出上百条 WiFi 库内部的无关报错。
 * ============================================================================= */
#ifndef GH001_WIFI_MQTT_H
#define GH001_WIFI_MQTT_H

#include <Arduino.h>

/* 连接 WiFi（阻塞式，成功返回 true）*/
void connectWiFi();

/* 连接 MQTT 并订阅前端指令主题，连接成功立刻上报一次状态 */
void connectMqtt();

/* 静默发送一次上报数据，结果记在 gMqttSent */
void publishData(void);

/* 判断本轮是否该推送数据。
 *   true  = 到点了，调用方紧接着调 publishData()
 *   false = 还没到推送时间，这次跳过
 * ★ 返回 true 的同时会把 gLastPushMs 更新为当前时刻。 */
bool dueForPush(void);

#endif  /* GH001_WIFI_MQTT_H */
