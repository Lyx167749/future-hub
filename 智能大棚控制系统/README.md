# 智能大棚环境监测与控制系统

> 软件工程专业课程设计。前后端分离架构：Vue 网页看板 + Spring Boot 后端 + ESP32 硬件采集，通过 MQTT 通信。

## 系统组成

| 部分 | 技术 | 职责 |
| --- | --- | --- |
| 前端看板 | Vue 3 + Vite + ECharts + MQTT.js + axios | 6 项环境数据展示、4 类设备控制、超标自动联动、摄像头、AI 问答、历史数据/CSV 导出、作物标准库 |
| 后端服务 | Java 17 + Spring Boot 4.0.8 + MySQL + JPA + Paho MQTT | MQTT 数据采集入库、作物知识库、环境适宜性诊断、RESTful 接口 |
| 硬件采集 | ESP32 双总线（gh001_dual_bus） | 485 双总线采集 + MQTT 上报 + 多路执行器控制 |

## 监测与控制

- **监测指标**：温度、湿度、pH、CO₂、光照、风速（6 项）
- **控制设备**：通风窗、增温棒、补光灯（5 盏独立）、灌溉泵
- **自动联动**：超标时按规则自动开关设备（温度高→开窗、湿度低→灌溉、CO₂ 高→开窗、光不足→开 3 盏灯）；手动操作 120 秒优先，同一指令 30 秒冷却防抖
- **作物标准库**：选番茄/黄瓜等作物后自动套用适宜范围，阈值改动存 localStorage，刷新不丢

## 通信架构

- **MQTT Broker**：`wss://broker.emqx.io:8084/mqtt`（浏览器走 WebSocket）
- **三个话题**：`greenhouse/gh001/data`（硬件→网页数据）、`greenhouse/gh001/status`（设备状态）、`greenhouse/gh001/cmd`（网页→硬件控制）
- **两条数据通道**：MQTT 实时推送（默认）/ HTTP 轮询后端；页面统一经 `api.js` 对外通信，切换后端不影响页面

## 运行方式

- 前端：`cd greenhouse-dashboard && npm install && npm run dev`
- 后端：Java 17 + MySQL，Spring Boot 项目（自带 Maven Wrapper）
- 硬件：ESP32 双总线工程，见硬件部分说明文档

详细文档见本文件夹内的 `代码说明.md`、`greenhouse代码设计说明书.txt`、`使用说明.md` 等。
