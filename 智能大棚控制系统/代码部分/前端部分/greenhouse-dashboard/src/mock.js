// 假数据层：后端接口没做好之前，页面全部用这里的数据
// 等接口好了，只需要把 fetchLatest 换成真实请求即可，页面代码不用动

// available: 该指标后端是否已提供字段；新字段来了改 true，没来改 false
export const metrics = [
  { key: 'temperature', name: '温度', unit: '℃', safe: [18, 30], digits: 1, available: true },
  { key: 'humidity', name: '湿度', unit: '%', safe: [50, 80], digits: 0, available: true },
  { key: 'ph', name: 'pH 值', unit: '', safe: [5.5, 7.5], digits: 2, available: true },
  { key: 'co2', name: 'CO₂ 浓度', unit: 'ppm', safe: [400, 1200], digits: 0, available: true },
  { key: 'light', name: '光照强度', unit: 'lux', safe: [5000, 30000], digits: 0, available: true },
  { key: 'wind', name: '风速', unit: 'm/s', safe: [0, 3], digits: 1, available: true }
]

// limit: 真实数据下取最近多少条（0 = 全部）
// points / stepHour: 假数据下生成多少个点
export const ranges = [
  { key: '20', label: '最近 20 条', limit: 20, points: 24, stepHour: 1 },
  { key: '50', label: '最近 50 条', limit: 50, points: 28, stepHour: 6 },
  { key: 'all', label: '全部记录', limit: 0, points: 30, stepHour: 24 }
]

// 设备编号：后端目前只有 gh001
export const houses = [{ id: 'gh001', name: 'gh001 · 1 号棚' }]

// 刷新间隔：HTTP 轮询模式每 2 秒拉一次（MQTT 模式不轮询，硬件推送即显示）
export const POLL_MS = 2000

function rand(min, max, digits = 0) {
  return Number((min + Math.random() * (max - min)).toFixed(digits))
}

// 每个设备的数据略有差异，用一个小系数区分
function factor(houseId) {
  const n = Number(String(houseId).replace(/\D/g, '')) || 1
  return 1 + (n - 1) * 0.06
}

// 首屏占位：后端还没返回数据时用它撑住页面，所有值为 null，界面显示 --
// 关键：这里绝不能造假数字，否则后端断流时页面会拿假值冒充真实数据
export function emptyLatest() {
  const item = { time: '--' }
  metrics.forEach((m) => (item[m.key] = null))
  return item
}

export function fetchLatest(houseId = 1) {
  const f = factor(houseId)
  return {
    time: new Date().toLocaleString('zh-CN', { hour12: false }),
    temperature: rand(16 * f, 34 * f, 1),
    humidity: rand(40 * f, 88 * f, 0),
    ph: rand(5.2, 7.9, 2),
    co2: rand(380 * f, 1500 * f, 0),
    light: rand(2000 * f, 33000 * f, 0),
    wind: rand(0, 3.6, 1)
  }
}

function pad(n) {
  return String(n).padStart(2, '0')
}

function formatTime(d, rangeKey) {
  if (rangeKey === '24h') return `${pad(d.getHours())}:00`
  if (rangeKey === '7d') return `${pad(d.getMonth() + 1)}-${pad(d.getDate())} ${pad(d.getHours())}:00`
  return `${pad(d.getMonth() + 1)}-${pad(d.getDate())}`
}

// 历史趋势数据：返回一个时间点数组 + 每个指标的数值数组
export function fetchHistory(rangeKey, houseId = 1) {
  const r = ranges.find((x) => x.key === rangeKey) || ranges[0]
  const f = factor(houseId)
  const now = Date.now()
  const times = []
  const series = {}
  metrics.forEach((m) => (series[m.key] = []))

  for (let i = r.points - 1; i >= 0; i--) {
    const t = new Date(now - i * r.stepHour * 3600 * 1000)
    times.push(formatTime(t, r.key))
    metrics.forEach((m) => {
      series[m.key].push(rand(m.safe[0] * 0.85 * f, m.safe[1] * 1.15 * f, m.digits))
    })
  }
  return { times, series }
}
