// 植物标准环境库
// 数据来自后端 /api/plant/*，接口不可用时用内置列表兜底，保证演示不中断

import axios from 'axios'

const request = axios.create({
  baseURL: 'http://10.154.104.152:8080',
  timeout: 8000
})

// 接口挂了时的兜底数据（字段和后端一致）
export const fallbackPlants = [
  {
    id: -1,
    name: '番茄',
    category: '茄果类',
    tempMin: 20, tempMax: 28,
    humiMin: 60, humiMax: 80,
    luxMin: 30000, luxMax: 50000,
    phMin: 6.0, phMax: 7.0,
    co2Min: 300, co2Max: 800,
    remark: '喜温，需充足光照'
  },
  {
    id: -2,
    name: '黄瓜',
    category: '茄果类',
    tempMin: 22, tempMax: 30,
    humiMin: 70, humiMax: 90,
    luxMin: 25000, luxMax: 45000,
    phMin: 5.8, phMax: 7.2,
    co2Min: 300, co2Max: 1000,
    remark: '喜湿，怕涝'
  },
  {
    id: -3,
    name: '生菜',
    category: '叶菜类',
    tempMin: 15, tempMax: 22,
    humiMin: 60, humiMax: 80,
    luxMin: 15000, luxMax: 30000,
    phMin: 6.0, phMax: 7.0,
    co2Min: 300, co2Max: 900,
    remark: '耐凉，忌高温强光'
  },
  {
    id: -4,
    name: '草莓',
    category: '浆果类',
    tempMin: 18, tempMax: 25,
    humiMin: 60, humiMax: 75,
    luxMin: 20000, luxMax: 35000,
    phMin: 5.5, phMax: 6.5,
    co2Min: 300, co2Max: 800,
    remark: '喜光，根系浅需勤浇'
  },
  {
    id: -5,
    name: '辣椒',
    category: '茄果类',
    tempMin: 20, tempMax: 30,
    humiMin: 55, humiMax: 75,
    luxMin: 25000, luxMax: 45000,
    phMin: 6.0, phMax: 6.8,
    co2Min: 300, co2Max: 900,
    remark: '喜温怕冷，结果期需肥多'
  }
]

// 查询全部植物
export async function getPlants() {
  const { data } = await request.get('/api/plant/all')
  return Array.isArray(data) ? data : []
}

// 按名称或类别模糊搜索
export async function searchPlants(keyword) {
  const kw = String(keyword || '').trim()
  if (!kw) return getPlants()
  const { data } = await request.get('/api/plant/search', { params: { keyword: kw } })
  return Array.isArray(data) ? data : []
}

// 新增植物（管理端用）
export async function addPlant(p) {
  const { data } = await request.post('/api/plant/add', p)
  return data
}

// 删除植物
export async function deletePlant(id) {
  const { data } = await request.delete(`/api/plant/${id}`)
  return data
}

// 植物的适宜范围 → 页面的阈值
// 返回 { temperature:[min,max], humidity:[...], light:[...], ph:[...], co2:[...] }
// 风速没有植物标准，保持原值不动
export function toThresholds(p) {
  if (!p) return {}
  const pair = (a, b) => {
    const lo = Number(a)
    const hi = Number(b)
    if (isNaN(lo) || isNaN(hi)) return null
    return [lo, hi]
  }
  const out = {}
  const map = {
    temperature: ['tempMin', 'tempMax'],
    humidity: ['humiMin', 'humiMax'],
    light: ['luxMin', 'luxMax'],
    ph: ['phMin', 'phMax'],
    co2: ['co2Min', 'co2Max']
  }
  Object.keys(map).forEach((k) => {
    const v = pair(p[map[k][0]], p[map[k][1]])
    if (v) out[k] = v
  })
  return out
}

// 下拉里显示的摘要，例如「温度 20~28℃ · 湿度 60~80%」
export function plantSummary(p) {
  if (!p) return ''
  const parts = []
  if (p.tempMin != null) parts.push(`温度 ${p.tempMin}~${p.tempMax}℃`)
  if (p.humiMin != null) parts.push(`湿度 ${p.humiMin}~${p.humiMax}%`)
  if (p.luxMin != null) parts.push(`光照 ${p.luxMin}~${p.luxMax}lux`)
  if (p.phMin != null) parts.push(`pH ${p.phMin}~${p.phMax}`)
  if (p.co2Min != null) parts.push(`CO₂ ${p.co2Min}~${p.co2Max}ppm`)
  return parts.join(' · ')
}

// 接口失败时本地过滤兜底列表
export function filterFallback(keyword) {
  const kw = String(keyword || '').trim()
  if (!kw) return fallbackPlants
  return fallbackPlants.filter(
    (p) => p.name.includes(kw) || (p.category || '').includes(kw)
  )
}
