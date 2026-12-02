// 接口层：页面只跟这个文件要数据，不关心数据来自假数据还是真后端

import axios from 'axios'
import { ref } from 'vue'
import { metrics, ranges, fetchLatest, fetchHistory } from './mock.js'
import { sendCommand } from './devices.js'
import { connect as mqttConnect } from './mqtt.js'

// ================== 配置区 ==================

// false = 走真实后端；想本地脱机演示时改成 true
export const USE_MOCK = false

// 后端已开启 CORS（会回显 Origin），浏览器可直连，不需要代理
// 如果以后报跨域错误，再改回 '' 并在 vite.config.js 里配 proxy
const BASE_URL = 'http://10.154.104.152:8080'

// 设备编号，后端固定 gh001
export const DEVICE_ID = 'gh001'

// 页面用的名字 → 后端返回的字段名
const FIELD_MAP = {
  temperature: 'temp',
  humidity: 'humi',
  ph: 'ph',
  co2: 'co2',
  light: 'lux',
  wind: 'wind'
}

// ================== 工具 ==================

const request = axios.create({
  baseURL: BASE_URL,
  timeout: 8000
})

function nowString() {
  return new Date().toLocaleString('zh-CN', { hour12: false })
}

function toTimeString(v) {
  if (!v) return ''
  const d = new Date(v)
  return isNaN(d.getTime()) ? '' : d.toLocaleString('zh-CN', { hour12: false })
}

// 把后端返回的一条记录，转成页面认识的格式
function normalizeOne(raw) {
  const item = { time: toTimeString(raw.time || raw.timestamp || raw.createTime) || nowString() }
  metrics.forEach((m) => {
    const v = Number(raw[FIELD_MAP[m.key]])
    item[m.key] = isNaN(v) ? null : v
  })
  return item
}

// 判空：后端没数据时返回 null / 空对象 / 缺字段，一律视为无数据
function hasData(raw) {
  return !!raw && typeof raw === 'object' && raw[FIELD_MAP.temperature] !== undefined
}

// ================== 对外接口 ==================

// 最新一条数据。没数据时返回 null，调用方保持原值不动
export async function getLatest(deviceId = DEVICE_ID) {
  if (USE_MOCK) return fetchLatest(deviceId)
  const { data } = await request.get('/api/data/latest', { params: { deviceId } })
  return hasData(data) ? normalizeOne(data) : null
}

// 历史数据，返回 { times, series }
export async function getHistory(rangeKey, deviceId = DEVICE_ID) {
  if (USE_MOCK) return fetchHistory(rangeKey, deviceId)

  const { data } = await request.get('/api/data/all')
  const list = Array.isArray(data) ? data.filter((r) => !deviceId || r.deviceId === deviceId) : []

  const r = ranges.find((x) => x.key === rangeKey) || ranges[0]
  const picked = r.limit > 0 ? list.slice(-r.limit) : list

  const times = []
  const series = {}
  metrics.forEach((m) => (series[m.key] = []))

  // 后端暂未返回时间字段，用记录编号当 X 轴
  picked.forEach((raw) => {
    times.push(`#${raw.id ?? times.length + 1}`)
    metrics.forEach((m) => {
      const v = Number(raw[FIELD_MAP[m.key]])
      series[m.key].push(isNaN(v) ? null : v)
    })
  })
  return { times, series }
}

// 下发设备控制指令
// - mqtt 模式：把指令 publish 到 TOPIC_CMD，硬件订阅同一话题即可收到
// - 其它模式：走本地模拟（sendCommand），便于脱机演示
// - 注意：补光灯的 state 直接表示「开几盏」（0~5），硬件按数量开灯；其它设备 state 为 0/1
export async function controlDevice(key, on, level = null) {
  if (CONTROL_MODE === 'mqtt') {
    const msg = { device: key }
    if (key === 'light') {
      // 开几盏：state = 数量（0~5），不再单独带 level 字段
      msg.state = Number(level !== null && level !== undefined ? level : (on ? 1 : 0))
    } else {
      msg.state = on ? 1 : 0
    }
    await publishTopic(TOPIC_CMD, JSON.stringify(msg))
    return msg
  }
  return sendCommand(key, on)
}

// ================== MQTT 实时连接（前端 ↔ 硬件 的真实通道） ==================
// 浏览器连的是 broker 的 WebSocket 端口（wss://...:8084/mqtt），不是 1883。
// 前端订阅：greenhouse/gh001/data（传感器数据）、greenhouse/gh001/status（设备状态）
// 前端发布：greenhouse/gh001/cmd（控制指令）

export const CONTROL_MODE = 'mqtt' // mqtt=指令走 MQTT 话题；mock=仅本地模拟
export const DATA_MODE = 'mqtt'    // mqtt=数据由硬件推送；http=轮询后端

export const MQTT_URL = 'wss://broker.emqx.io:8084/mqtt'
export const TOPIC_CMD = 'greenhouse/gh001/cmd'
export const TOPIC_STATUS = 'greenhouse/gh001/status'
export const TOPIC_DATA = 'greenhouse/gh001/data'

export const mqttConnected = ref(false)
export const mqttLog = ref([])        // 调试面板用的收/发记录
export const mqttStatus = ref(null)   // 硬件最近一次上报的设备状态
export const mqttLatest = ref(null)    // 最近一条传感器数据（已归一化）
export const mqttHistory = ref([])     // 传感器历史（已归一化），最多 60 条

let mqttClient = null

// 把收到的传感器原始消息归一化成页面能用的格式
function parseData(raw) {
  if (!hasData(raw)) return null
  return normalizeOne(raw)
}

export async function connectMqtt() {
  if (mqttClient) return mqttClient
  mqttClient = mqttConnect({
    url: MQTT_URL,
    username: '',
    password: '',
    topics: { subscribe: [TOPIC_DATA, TOPIC_STATUS] },
    onState: (s) => {
      mqttConnected.value = s === 'connected'
    },
    onMessage: (topic, text) => {
      const t = new Date().toLocaleTimeString('zh-CN', { hour12: false })
      mqttLog.value.unshift({ time: t, topic, text })
      if (mqttLog.value.length > 20) mqttLog.value.pop()

      if (topic === TOPIC_DATA) {
        let raw
        try { raw = JSON.parse(text) } catch { return }
        const item = parseData(raw)
        if (!item) return
        mqttLatest.value = item
        mqttHistory.value.push(item)
        if (mqttHistory.value.length > 60) mqttHistory.value.shift()
      } else if (topic === TOPIC_STATUS) {
        let raw
        try { raw = JSON.parse(text) } catch { return }
        mqttStatus.value = raw
      }
    }
  })
  return mqttClient
}

export function publishTopic(topic, text) {
  return new Promise((resolve, reject) => {
    if (!mqttClient || !mqttClient.connected) {
      reject(new Error('尚未连接到 MQTT 服务器'))
      return
    }
    mqttClient.publish(topic, text, { qos: 1 }, (err) => {
      if (err) reject(new Error('指令发送失败：' + err.message))
      else resolve()
    })
  })
}

export function getMqttHistory() {
  const items = mqttHistory.value
  const times = items.map((it) => it.time)
  const series = {}
  metrics.forEach((m) => (series[m.key] = items.map((it) => it[m.key])))
  return { times, series }
}

// mqtt 模式下状态由硬件主动推送（见 connectMqtt 的 onMessage），这里直接返回最近一次
export async function fetchDeviceStatus() {
  return mqttStatus.value
}

// 清空历史：调用后端 DELETE 接口（页面已做二次确认）
export async function clearHistory() {
  const { data } = await request.delete('/api/data/all')
  return data
}

// 智能问答：纯后端根据植物标准库 + 实时环境数据生成回复，不接大模型，无延迟
// 请求体：{ question: '大棚里的番茄现在温度合适吗？' }
// 返回：{ code: 0, reply: '...' }（reply 内含 \n 换行，前端用 white-space: pre-wrap 渲染）
export async function aiChat(question) {
  const { data } = await request.post('/api/ai/chat', { question })
  if (data && data.code === 0) return data.reply
  throw new Error((data && data.msg) || `问答接口返回异常（code=${data && data.code}）`)
}
