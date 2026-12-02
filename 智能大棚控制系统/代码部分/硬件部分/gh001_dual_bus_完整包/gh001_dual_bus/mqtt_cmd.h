/* =============================================================================
 *  mqtt_cmd.h —— 前端联动：指令接收 + 状态上报
 *
 *    订阅  greenhouse/gh001/cmd      {"device":"light","level":3}
 *    发布  greenhouse/gh001/status   {"window":0,"heat":0,"light":3,"pump":0}
 *
 *  ★ 挡位字段名兼容 state / level / value / on
 *    （前端实测用的是 level）
 *  ★ light 的挡位报0~5，其余设备报 0关/1开
 * ============================================================================= */
#ifndef GH001_MQTT_CMD_H
#define GH001_MQTT_CMD_H

#include <Arduino.h>

/* 设备名 → 编号：window=0 heat=1 light=2 pump=3，未知返回 -1
   （"head" / "shade" 作为兼容旧名，也映射到 heat）*/
int8_t deviceIdByName(const char *name);

/* 执行一条设备指令，state 为原始挡位值 */
bool execDeviceCmd(int8_t id, int state);

/* 发布设备真实状态到 MQTT_STATUS_TOPIC */
void publishStatus(void);

/* MQTT 回调：解析并执行前端指令（串口 m 自检也会调用它）*/
void onMqttCmd(char *topic, byte *payload, unsigned int len);

#endif  /* GH001_MQTT_CMD_H */
