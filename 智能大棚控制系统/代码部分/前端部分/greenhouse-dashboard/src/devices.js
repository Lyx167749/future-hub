// 设备定义与控制指令
// 真实项目里 sendCommand 会调后端的控制接口，现在是模拟的

// 补光灯：共 5 盏独立灯，控制逻辑是「开几盏」（0 ~ 5）
// 0 = 全关，5 = 5 盏全开；点 N 就开前 N 盏
// 注意：补光灯只补光、不增温；要升温用增温棒
export const LIGHT_COUNT = 5
export const LIGHT_LEVELS = [0, 1, 2, 3, 4, 5]
// 数量文字：0 显示"全关"，其余显示"N 盏"
export function levelText(lv) {
  return Number(lv) === 0 ? '全关' : lv + ' 盏'
}

export const devices = [
  { key: 'window', name: '通风窗', onText: '打开', offText: '关闭', desc: '调节温湿度与 CO₂' },
  { key: 'heat', name: '增温棒', onText: '开启', offText: '关闭', desc: '提升环境温度' },
  // hasLevel: true 表示这个设备用「开几盏」控制，不用单纯的开/关
  { key: 'light', name: '补光灯', onText: '开启', offText: '关闭', desc: '5 盏独立补光，仅补光不增温', hasLevel: true, levelMax: 5 },
  { key: 'pump', name: '灌溉泵', onText: '启动', offText: '停止', desc: '提升土壤湿度' }
]

// 超标时给出的处理建议，action = true 表示开，false 表示关
// level: 有值表示按「开几盏」下发（补光灯），null 表示普通开关
export const adviceRules = [
  { key: 'temperature', dir: 'high', text: '温度偏高', device: 'window', action: true, level: null },
  { key: 'temperature', dir: 'low', text: '温度偏低', device: 'heat', action: true, level: null },
  { key: 'humidity', dir: 'high', text: '湿度偏高', device: 'window', action: true, level: null },
  { key: 'humidity', dir: 'low', text: '湿度偏低', device: 'pump', action: true, level: null },
  { key: 'humidity', dir: 'high', text: '湿度偏高，停止灌溉', device: 'pump', action: false, level: null },
  { key: 'co2', dir: 'high', text: 'CO₂ 浓度偏高', device: 'window', action: true, level: null },
  { key: 'light', dir: 'low', text: '光照不足', device: 'light', action: true, level: 3 },
  { key: 'light', dir: 'high', text: '光照过强，需人工遮阴', device: null, level: null },
  { key: 'wind', dir: 'high', text: '风速过大', device: 'window', action: false, level: null },
  { key: 'ph', dir: 'high', text: 'pH 偏碱，需人工施加酸性调节剂', device: null, level: null },
  { key: 'ph', dir: 'low', text: 'pH 偏酸，需人工施加石灰调节', device: null, level: null }
]

// 模拟下发指令：真实场景换成 axios.post('/api/device/control', { key, on })
export function sendCommand(key, on) {
  return new Promise((resolve) => {
    setTimeout(() => resolve({ key, on }), 700)
  })
}
