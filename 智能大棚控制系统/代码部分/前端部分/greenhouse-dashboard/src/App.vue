<script setup>
import { ref, reactive, computed, watch, onMounted, onUnmounted } from 'vue'
import TrendChart from './components/TrendChart.vue'
import ThresholdDialog from './components/ThresholdDialog.vue'
import DevicePanel from './components/DevicePanel.vue'
import CameraPanel from './components/CameraPanel.vue'
import MqttDebugPanel from './components/MqttDebugPanel.vue'
import PlantPicker from './components/PlantPicker.vue'
import PlantWidget from './components/PlantWidget.vue'
import AiChatPanel from './components/AiChatPanel.vue'
import { toThresholds, plantSummary } from './plant.js'
import { metrics, ranges, houses, emptyLatest, POLL_MS } from './mock.js'
import { devices, adviceRules, levelText } from './devices.js'
import {
  CONTROL_MODE,
  DATA_MODE,
  mqttConnected,
  mqttStatus,
  mqttLatest,
  mqttHistory,
  connectMqtt,
  getMqttHistory,
  getLatest,
  getHistory,
  controlDevice,
  fetchDeviceStatus,
  clearHistory
} from './api.js'

const houseId = ref('gh001')
// 首屏用空占位，不用假数据：后端没数据时显示 --，而不是编造数字
const data = ref(emptyLatest())
const rangeKey = ref('20')
const activeKey = ref('temperature')
const history = ref({ times: [], series: {} })
const dialogShow = ref(false)
const loading = ref(false)
const errorMsg = ref('')

// 后端是否真的返回过数据。false 时页面顶部会明确提示「后端暂无数据」
const gotData = ref(false)

// 后端已接入的指标；pH / 光照 / 风速 等后端补齐后会自动出现
const shownMetrics = computed(() => metrics.filter((m) => m.available))

// 设备状态：false 停 / true 开
const deviceState = ref({})
devices.forEach((d) => (deviceState.value[d.key] = false))
const loadingKey = ref('')
const logs = ref([])

// 控制面板顶部的提示：模拟模式 / MQTT 未连接 时提醒，连上后自动消失
const deviceTip = computed(() => {
  if (CONTROL_MODE === 'mock') {
    return '模拟模式：控制接口尚未接入，点击按钮只有界面反馈，硬件不会动作'
  }
  if (CONTROL_MODE === 'mqtt' && !mqttConnected.value) {
    return '正在连接 MQTT 服务器…（连上之前，按钮点了硬件收不到）'
  }
  return ''
})

// 阈值：初始取自指标定义，用户可在弹窗里改；改动后存 localStorage，刷新保留
const THRESHOLDS_LS_KEY = 'gh_thresholds_v1'
const thresholds = ref({})
metrics.forEach((m) => (thresholds.value[m.key] = [...m.safe]))
// 启动时用本地保存的阈值覆盖默认值，刷新页面后保留用户改动
try {
  const saved = JSON.parse(localStorage.getItem(THRESHOLDS_LS_KEY) || '{}')
  if (saved && typeof saved === 'object') {
    metrics.forEach((m) => {
      if (Array.isArray(saved[m.key]) && saved[m.key].length === 2) {
        thresholds.value[m.key] = [...saved[m.key]]
      }
    })
  }
} catch (e) { /* 读取失败则忽略，回退到默认安全范围 */ }
// 任意阈值变动（手动改 / 选作物 / 重置）都写回本地，刷新仍生效
watch(thresholds, (t) => {
  try { localStorage.setItem(THRESHOLDS_LS_KEY, JSON.stringify(t)) } catch (e) {}
}, { deep: true })

// 当前套用的作物标准，null = 用默认安全范围
const currentPlant = ref(null)

// 选一种作物：把它的适宜范围写进阈值，卡片/图表警戒线/超标判断全部跟着变
function applyPlant(p) {
  const t = toThresholds(p)
  if (!Object.keys(t).length) return
  Object.keys(t).forEach((k) => (thresholds.value[k] = t[k]))
  currentPlant.value = p
  errorMsg.value = ''
}

// 恢复默认安全范围
function resetThresholds() {
  metrics.forEach((m) => (thresholds.value[m.key] = [...m.safe]))
  currentPlant.value = null
}

// 页首显示的当前标准摘要
const plantTip = computed(() =>
  currentPlant.value ? `已按「${currentPlant.value.name}」适宜范围判定：${plantSummary(currentPlant.value)}` : ''
)

const activeMetric = computed(() => metrics.find((m) => m.key === activeKey.value))

// 表格行：最新的排最前面
const tableRows = computed(() => {
  const { times, series } = history.value
  const rows = []
  for (let i = times.length - 1; i >= 0; i--) {
    const row = { time: times[i] }
    metrics.forEach((m) => (row[m.key] = series[m.key][i]))
    rows.push(row)
  }
  return rows
})

// 根据超标情况，给出处理建议
const suggestions = computed(() => {
  const out = []
  shownMetrics.value.forEach((m) => {
    const t = thresholds.value[m.key]
    const v = data.value[m.key]
    if (v === null || v === undefined) return
    if (v > t[1]) {
      const r = adviceRules.find((x) => x.key === m.key && x.dir === 'high')
      if (r) out.push(buildAdvice(r, m))
    } else if (v < t[0]) {
      const r = adviceRules.find((x) => x.key === m.key && x.dir === 'low')
      if (r) out.push(buildAdvice(r, m))
    }
  })
  return out
})

function buildAdvice(r, m) {
  const d = devices.find((x) => x.key === r.device)
  return {
    text: `${r.text}（当前 ${data.value[m.key]}${m.unit}）`,
    device: r.device,
    action: r.action,
    level: r.level || null,
    btnText: d ? (r.action ? d.onText + d.name : d.offText + d.name) : ''
  }
}

let timer = null

// 数据走 MQTT 时，硬件每发一条就自动刷新，不需要轮询
if (DATA_MODE === 'mqtt') {
  watch(mqttLatest, (v) => {
    if (!v) return
    data.value = v
    gotData.value = true
    errorMsg.value = ''
  })
  watch(mqttHistory, () => {
    history.value = getMqttHistory()
  })
}

// 只拉最新值，由定时器每 3 秒调用
async function loadLatest() {
  if (DATA_MODE === 'mqtt') return // 数据由 MQTT 推送，不用轮询
  try {
    const res = await getLatest(houseId.value)
    if (res) {
      data.value = res // 后端返回空时保持上一次的数据，不清空页面
      gotData.value = true
    }
    errorMsg.value = ''
  } catch (e) {
    errorMsg.value = '实时数据加载失败：' + (e.message || e)
    console.error(e)
  }
}

// 拉历史列表，只在手动刷新和切换条数时调用
async function loadHistory() {
  if (DATA_MODE === 'mqtt') {
    history.value = getMqttHistory()
    return
  }
  loading.value = true
  try {
    history.value = await getHistory(rangeKey.value, houseId.value)
    errorMsg.value = ''
  } catch (e) {
    errorMsg.value = '历史数据加载失败：' + (e.message || e)
    console.error(e)
  } finally {
    loading.value = false
  }
}

function refresh() {
  loadLatest()
  loadHistory()
}

async function changeRange(key) {
  rangeKey.value = key
  await loadHistory()
}

function changeHouse(id) {
  houseId.value = id
  devices.forEach((d) => (deviceState.value[d.key] = false))
  logs.value = []
  refresh()
}

// 向硬件要一次真实状态，覆盖页面上的显示
// 模拟模式下 fetchDeviceStatus 返回 null，这里什么都不做
// 注意：只有 http 模式才需要「主动查」；mqtt 是硬件推送，见下面的 watch
const deviceStatus = ref(null)

function applyStatus(s) {
  if (!s) return
  deviceStatus.value = s // 记住原始状态，档位等信息从这里取
  devices.forEach((d) => {
    const v = s[d.key]
    if (v === undefined || v === null) return
    // 硬件可能返回 1/0，也可能返回 true/false，两种都认
    deviceState.value[d.key] = v === 1 || v === true || v === '1'
  })
}

async function syncDeviceStatus() {
  try {
    const s = await fetchDeviceStatus()
    applyStatus(s)
  } catch (e) {
    // 回查失败不打断用户操作，只在控制台留个痕迹
    console.warn('设备状态回查失败：', e.message || e)
  }
}

// 硬件推送来的状态，直接用（不等我们问）
if (CONTROL_MODE === 'mqtt') {
  watch(mqttStatus, (s) => {
    applyStatus(s)
    // 只有硬件真的回报了补光灯信息（led 数字或 lights 数组）才清掉本地猜测值，
    // 否则 status 里没灯的信息会把点击后的显示冲回「未知」
    const hasLight = s && (Array.isArray(s.lights) || (s.led !== null && s.led !== undefined))
    if (hasLight) pendingLevel.value = null
  })
}

// 刚点下去的开灯数，先本地显示；硬件推送到了就清掉（见上面的 watch）
const pendingLevel = ref(null)

// 补光灯当前「开几盏」：优先硬件数据话题的 ledLevel，其次状态话题的 led（或 lights 数组），
// 都没有时用刚点下去的数量（避免比其他设备慢一拍）
const lightLevel = computed(() => {
  const raw = (data.value.raw) || {}
  // 数据话题里硬件可能报 ledLevel 或 led，都认
  const fromData = raw.ledLevel !== null && raw.ledLevel !== undefined ? raw.ledLevel
    : raw.led !== null && raw.led !== undefined ? raw.led : null
  const dv = fromData !== null && fromData !== undefined ? Number(fromData) : null
  if (dv !== null) return dv
  const s = mqttStatus.value
  if (s) {
    // 硬件若上报数组（每盏灯 1/0），数一下有几盏亮；否则直接读数字
    if (Array.isArray(s.lights)) return s.lights.filter(Boolean).length
    if (s.led !== null && s.led !== undefined) return Number(s.led)
  }
  return pendingLevel.value
})

// 硬件上报的开灯数 > 0，就认为灯是开着的
const lightOn = computed(() => lightLevel.value !== null && lightLevel.value > 0)

// ============ 自动联动相关常量与状态 ============
// 总开关默认关闭，避免一打开页面就自动动硬件，需用户在界面主动开启
const autoLinkEnabled = ref(false)
// 手动操作后，该设备不被自动控制的截止时间（毫秒时间戳）
const manualLockUntil = reactive({})
// 每条规则触发后的冷却截止时间，避免短时间内重复下发同一条指令
const cooldownUntil = reactive({})
// 连续超标计数，用于防抖（连续 N 次才触发，避免单点抖动）
const debounceCount = reactive({})

const AUTO_DEBOUNCE = 1       // 数据超标即触发（更跟手）；如需防抖可改回 2
const AUTO_COOLDOWN = 30000   // 同一条指令 30 秒内不重复下发
const MANUAL_LOCK_MS = 120000 // 手动操作后 120 秒内不让自动动该设备

// 底层下发：更新状态 + 写日志，不经过 UI 的 loading 互斥，供手动/自动共用
async function sendControl(key, on, level, tag) {
  const d = devices.find((x) => x.key === key)
  try {
    await controlDevice(key, on, level)
    deviceState.value[key] = on
    // 补光灯开灯数先按用户点的显示，等硬件推送来了再对齐
    if (key === 'light' && level !== null) pendingLevel.value = level
    const time = new Date().toLocaleTimeString('zh-CN', { hour12: false })
    const what = level === null ? (on ? d.onText : d.offText) : levelText(level)
    logs.value.unshift(`${time}　${tag}${d.name} ${what}`)
    if (logs.value.length > 5) logs.value.pop()
  } catch (e) {
    console.error('[自动联动] 指令下发失败：', e)
  }
}

// 手动控制（设备按钮 / 处理建议调用）：带 UI loading，且操作后锁定自动联动一段时间
async function control(key, on, level = null, opts = {}) {
  const manual = opts.manual !== false
  const tag = opts.tag || ''
  if (loadingKey.value) return
  loadingKey.value = key
  try {
    await sendControl(key, on, level, tag)
    // 手动操作后锁定该设备，避免刚手动关掉又被自动重新打开
    if (manual) manualLockUntil[key] = Date.now() + MANUAL_LOCK_MS
    // mqtt 是硬件主动推送，不需要（也不能）回查——查到的是上一条旧值
    if (CONTROL_MODE !== 'mqtt') await syncDeviceStatus()
  } catch (e) {
    errorMsg.value = '指令下发失败：' + (e.message || e)
    console.error(e)
  } finally {
    loadingKey.value = ''
  }
}

// 每次有新数据就检查一遍：超标 → 自动开启对应设备（与手动点击走同一条 controlDevice，硬件零改动）
function runAutoLink() {
  if (!autoLinkEnabled.value) return
  const now = Date.now()
  adviceRules.forEach((r) => {
    // 区间控制：超标即纠正——低于下限开设备、高于上限关设备（关由明确阈值决定，不会误关）
    if (!r.device) return
    const m = metrics.find((x) => x.key === r.key)
    if (!m || !m.available) return
    const v = data.value[r.key]
    if (v === null || v === undefined) return
    const t = thresholds.value[r.key]
    const over = r.dir === 'high' ? v > t[1] : v < t[0]
    const tag = r.key + ':' + r.device + ':' + r.action
    if (!over) {
      debounceCount[tag] = 0
      return
    }
    debounceCount[tag] = (debounceCount[tag] || 0) + 1
    if (debounceCount[tag] < AUTO_DEBOUNCE) return
    if (now < (manualLockUntil[r.device] || 0)) return // 该设备刚被手动操作过
    if (now < (cooldownUntil[tag] || 0)) return        // 冷却中（30s 内不重复下发同一条）
    // 纠正式联动：只要超标就确保设备处于正确状态，不依赖「上次是否已发」的记忆。
    // 去掉「deviceState 已是目标态就跳过」的判断——否则开泵后 deviceState 一直为 true，
    // 该规则会永久跳过，表现为「开一次就失效」。靠上面的冷却去重即可，持续纠偏且幂等。
    sendControl(r.device, r.action, r.level || null, '[自动] ')
    cooldownUntil[tag] = now + AUTO_COOLDOWN
    debounceCount[tag] = 0
  })
}

// 任意来源的数据更新都触发自动联动检查（mqtt 推送 / http 轮询都覆盖）
watch(data, runAutoLink)

function isWarn(m) {
  if (!m.available) return false
  const v = data.value[m.key]
  if (v === null || v === undefined) return false
  const t = thresholds.value[m.key]
  return v < t[0] || v > t[1]
}

function cellWarn(m, v) {
  if (v === null || v === undefined) return false
  const t = thresholds.value[m.key]
  return v < t[0] || v > t[1]
}

function saveThreshold(v) {
  thresholds.value[activeKey.value] = v
  dialogShow.value = false
}

function exportCsv() {
  const cols = shownMetrics.value
  const header = ['时间', ...cols.map((m) => (m.unit ? `${m.name}(${m.unit})` : m.name))]
  const rows = tableRows.value.map((r) => [r.time, ...cols.map((m) => (r[m.key] ?? ''))])
  // 加 BOM，否则 Excel 打开中文会乱码
  const csv = '\ufeff' + [header, ...rows].map((r) => r.join(',')).join('\n')
  const url = URL.createObjectURL(new Blob([csv], { type: 'text/csv;charset=utf-8' }))
  const a = document.createElement('a')
  a.href = url
  a.download = `大棚数据_${rangeKey.value}.csv`
  a.click()
  URL.revokeObjectURL(url)
}

// 清空历史数据：删库操作，必须二次确认 + 执行中禁用按钮
const clearing = ref(false)

async function clearData() {
  const ok = window.confirm('确定清空全部历史数据？\n此操作会删除数据库中的所有记录，且无法恢复。')
  if (!ok) return

  clearing.value = true
  try {
    const res = await clearHistory()
    if (res && res.code === 0) {
      window.alert(res.msg || '已清空')
      await loadHistory() // 不重新拉列表的话，页面还显示旧数据
    } else {
      errorMsg.value = '清空失败：' + ((res && res.msg) || '后端返回异常')
    }
  } catch (e) {
    errorMsg.value = '清空失败：' + (e.message || e)
    console.error(e)
  } finally {
    clearing.value = false
  }
}

onMounted(async () => {
  if (DATA_MODE === 'mqtt') {
    // 先连上消息服务器，之后数据由硬件推送过来
    try {
      await connectMqtt()
      history.value = getMqttHistory()
      if (mqttLatest.value) {
        data.value = mqttLatest.value
        gotData.value = true
      }
    } catch (e) {
      errorMsg.value = 'MQTT 连接失败：' + (e.message || e)
      console.error(e)
    }
  } else {
    refresh()
  }
  syncDeviceStatus() // 开页面时先看一眼硬件现在到底是开是关
  if (DATA_MODE !== 'mqtt') timer = setInterval(loadLatest, POLL_MS)
})
onUnmounted(() => clearInterval(timer))
</script>

<template>
  <div class="page">
    <header class="top">
      <h1>大棚环境监测看板</h1>
      <div class="meta">
        <select v-model="houseId" class="select" @change="changeHouse(houseId)">
          <option v-for="h in houses" :key="h.id" :value="h.id">{{ h.name }}</option>
        </select>
        <span class="src" :class="{ bad: !gotData }">
          <i />{{ gotData ? '实时数据' : '后端暂无数据' }}
        </span>
        <span class="time">更新于 {{ data.time }}</span>
        <button class="btn" :disabled="loading" @click="refresh">
          {{ loading ? '加载中' : '刷新' }}
        </button>
      </div>
    </header>

    <div v-if="errorMsg" class="error">{{ errorMsg }}</div>
    <div v-if="plantTip" class="plant-tip">
      <i />{{ plantTip }}
    </div>

    <div class="cards">
      <div
        v-for="m in metrics"
        :key="m.key"
        class="card"
        :class="{ warn: isWarn(m), active: m.key === activeKey, off: !m.available }"
        @click="m.available && (activeKey = m.key)"
      >
        <div class="name">
          {{ m.name }}<span v-if="!m.available" class="tag">待接入</span>
        </div>
        <div class="value">
          <template v-if="m.available">{{ data[m.key] ?? '--' }}</template>
          <template v-else>--</template>
          <span class="unit">{{ m.unit }}</span>
        </div>
        <div v-if="m.available" class="safe">
          安全范围 {{ thresholds[m.key][0] }} ~ {{ thresholds[m.key][1] }}
        </div>
        <div v-else class="safe">后端暂未提供该字段</div>
      </div>
    </div>

    <section class="panel">
      <div class="toolbar">
        <h2 class="title">设备控制</h2>
        <label class="auto-switch" :class="{ on: autoLinkEnabled }">
          <input type="checkbox" v-model="autoLinkEnabled" />
          <span class="as-dot" />
          <span class="as-text">自动联动</span>
          <span class="as-hint">{{ autoLinkEnabled ? '已开启 · 超标自动控设备' : '已关闭' }}</span>
        </label>
      </div>
      <MqttDebugPanel v-if="CONTROL_MODE === 'mqtt'" />
      <div class="device-row">
        <DevicePanel
          class="dp-main"
          :state="deviceState"
          :suggestions="suggestions"
          :loading-key="loadingKey"
          :logs="logs"
          :light-level="lightLevel"
          :light-on="lightOn"
          :tip="deviceTip"
          @control="control"
        />
        <div class="pw-card">
          <PlantWidget
            :state="deviceState"
            :light-level="lightLevel"
            :warn="shownMetrics.some(isWarn)"
            :empty="!gotData"
          />
        </div>
      </div>
    </section>

    <section class="panel">
      <div class="toolbar">
        <div class="group">
          <span class="label">指标</span>
          <button
            v-for="m in shownMetrics"
            :key="m.key"
            class="tab"
            :class="{ on: m.key === activeKey }"
            @click="activeKey = m.key"
          >
            {{ m.name }}
          </button>
        </div>
        <div class="group right">
          <PlantPicker class="pk-inline" @choose="applyPlant" @reset="resetThresholds" />
          <button class="ghost" @click="dialogShow = true">阈值设置</button>
        </div>
      </div>

      <div class="toolbar">
        <div class="group">
          <span class="label">条数</span>
          <button
            v-for="r in ranges"
            :key="r.key"
            class="tab"
            :class="{ on: r.key === rangeKey }"
            @click="changeRange(r.key)"
          >
            {{ r.label }}
          </button>
        </div>
      </div>

      <TrendChart
        :times="history.times"
        :values="history.series[activeKey]"
        :name="activeMetric.name"
        :unit="activeMetric.unit"
        :safe="thresholds[activeKey]"
      />
    </section>

    <section class="panel">
      <div class="toolbar">
        <h2 class="title">摄像头画面</h2>
      </div>
      <CameraPanel />
    </section>

    <section class="panel">
      <div class="toolbar">
        <h2 class="title">智能问答</h2>
        <span class="chat-hint">结合植物标准库与实时环境数据，自动识别作物并诊断</span>
      </div>
      <AiChatPanel />
    </section>

    <section class="panel">
      <div class="toolbar">
        <h2 class="title">历史数据</h2>
        <div class="group right">
          <button class="ghost" @click="exportCsv">导出 CSV</button>
          <button class="ghost danger" :disabled="clearing" @click="clearData">
            {{ clearing ? '清空中…' : '清空数据' }}
          </button>
        </div>
      </div>

      <div class="table-wrap">
        <table>
          <thead>
            <tr>
              <th>时间</th>
              <th v-for="m in shownMetrics" :key="m.key">
                {{ m.name }}<span v-if="m.unit" class="th-unit">{{ m.unit }}</span>
              </th>
            </tr>
          </thead>
          <tbody>
            <tr v-if="tableRows.length === 0">
              <td class="empty" :colspan="shownMetrics.length + 1">
                后端暂无记录，等传感器上传或点「刷新」重试
              </td>
            </tr>
            <tr v-for="(row, i) in tableRows" :key="i">
              <td class="time-cell">{{ row.time }}</td>
              <td
                v-for="m in shownMetrics"
                :key="m.key"
                :class="{ bad: cellWarn(m, row[m.key]) }"
              >
                {{ row[m.key] ?? '--' }}
              </td>
            </tr>
          </tbody>
        </table>
      </div>
    </section>

    <ThresholdDialog
      :show="dialogShow"
      :metric="activeMetric"
      :value="thresholds[activeKey]"
      @close="dialogShow = false"
      @save="saveThreshold"
    />
  </div>
</template>

<style scoped>
.page {
  max-width: 1100px;
  margin: 0 auto;
  padding: 24px;
}
.top {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-bottom: 24px;
}
h1 {
  font-size: 20px;
  font-weight: 500;
}
.meta {
  display: flex;
  align-items: center;
  gap: 12px;
}
.time {
  font-size: 13px;
  color: #666;
}
/* 数据来源标记：绿=后端有真实数据，红=后端暂无数据 */
.src {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  padding: 3px 10px;
  font-size: 12px;
  color: #0f6e56;
  background: #e1f5ee;
  border-radius: 20px;
}
.src i {
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background: #1d9e75;
}
.src.bad {
  color: #a32d2d;
  background: #fcebeb;
}
.src.bad i {
  background: #e24b4a;
}
.btn {
  padding: 6px 16px;
  font-size: 13px;
  color: #fff;
  background: #1d9e75;
  border: none;
  border-radius: 6px;
  cursor: pointer;
}
.select {
  padding: 6px 10px;
  font-size: 13px;
  color: #444;
  background: #fff;
  border: 1px solid #ddd;
  border-radius: 6px;
  cursor: pointer;
}
.btn:hover {
  background: #0f6e56;
}
.btn:disabled {
  opacity: 0.6;
  cursor: default;
}
.empty {
  padding: 28px 0;
  text-align: center;
  font-size: 13px;
  color: #999;
}
.error {
  padding: 10px 14px;
  margin-bottom: 16px;
  font-size: 13px;
  color: #a32d2d;
  background: #fcebeb;
  border: 1px solid #f09595;
  border-radius: 8px;
}
.plant-tip {
  display: flex;
  align-items: center;
  gap: 6px;
  padding: 8px 14px;
  margin-bottom: 16px;
  font-size: 12px;
  color: #0f6e56;
  background: #e1f5ee;
  border: 1px solid #9fe1cb;
  border-radius: 8px;
}
.plant-tip i {
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background: #1d9e75;
  flex: none;
}
.cards {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(180px, 1fr));
  gap: 16px;
}
.card {
  padding: 16px;
  background: #fff;
  border: 1px solid #e5e5e5;
  border-radius: 12px;
  cursor: pointer;
}
.card:hover {
  border-color: #1d9e75;
}
.card.active {
  border-color: #1d9e75;
  box-shadow: 0 0 0 2px rgba(29, 158, 117, 0.18);
}
.card.warn {
  border-color: #e24b4a;
  background: #fcebeb;
}
.card.off {
  background: #fafafa;
  border-style: dashed;
  cursor: default;
}
.card.off .value {
  color: #bbb;
}
.tag {
  margin-left: 6px;
  padding: 1px 6px;
  font-size: 11px;
  color: #888780;
  background: #f1efe8;
  border-radius: 4px;
}
.name {
  font-size: 13px;
  color: #666;
}
.value {
  margin: 8px 0;
  font-size: 28px;
  font-weight: 500;
}
.card.warn .value {
  color: #a32d2d;
}
.unit {
  margin-left: 4px;
  font-size: 13px;
  color: #888;
}
.safe {
  font-size: 12px;
  color: #999;
}
.panel {
  margin-top: 24px;
  padding: 16px;
  background: #fff;
  border: 1px solid #e5e5e5;
  border-radius: 12px;
}
/* 设备控制区：左边控制按钮，右边卡通植物卡片 */
.device-row {
  display: flex;
  gap: 16px;
  align-items: flex-start;
}
.device-row .dp-main {
  flex: 1;
  min-width: 0;
}
.pw-card {
  flex: none;
  width: 356px;
  padding: 12px 12px 14px;
  background: #fafafa;
  border: 1px solid #e5e5e5;
  border-radius: 10px;
}
/* 屏幕窄时植物卡片换到下一行，保持完整宽度 */
@media (max-width: 960px) {
  .device-row {
    flex-direction: column;
  }
  .pw-card {
    width: 100%;
  }
}
.toolbar {
  display: flex;
  flex-wrap: wrap;
  gap: 20px;
  margin-bottom: 8px;
}
.group {
  display: flex;
  align-items: center;
  gap: 6px;
  flex-wrap: wrap;
}
.group.right {
  margin-left: auto;
}
.label {
  font-size: 13px;
  color: #999;
  margin-right: 2px;
}
.title {
  margin: 0;
  font-size: 15px;
  font-weight: 500;
}
.chat-hint {
  font-size: 12px;
  color: #999;
  margin-left: 8px;
}
/* 自动联动总开关：放在设备控制标题右侧 */
.auto-switch {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  margin-left: auto;
  padding: 5px 12px;
  font-size: 13px;
  color: #555;
  background: #f2f3f4;
  border: 1px solid #e0e0e0;
  border-radius: 20px;
  cursor: pointer;
  user-select: none;
}
.auto-switch.on {
  color: #0f6e56;
  background: #e1f5ee;
  border-color: #1d9e75;
}
.auto-switch input {
  display: none;
}
.as-dot {
  width: 8px;
  height: 8px;
  border-radius: 50%;
  background: #bbb;
  transition: background 0.2s;
}
.auto-switch.on .as-dot {
  background: #1d9e75;
}
.as-hint {
  font-size: 12px;
  color: #999;
}
.auto-switch.on .as-hint {
  color: #0f6e56;
}
.tab {
  padding: 5px 12px;
  font-size: 13px;
  color: #555;
  background: #f2f3f4;
  border: 1px solid transparent;
  border-radius: 6px;
  cursor: pointer;
}
.tab:hover {
  background: #e8eaec;
}
.tab.on {
  color: #0f6e56;
  background: #e1f5ee;
  border-color: #1d9e75;
}
.ghost {
  padding: 5px 12px;
  font-size: 13px;
  color: #555;
  background: #fff;
  border: 1px solid #ddd;
  border-radius: 6px;
  cursor: pointer;
}
.ghost:hover {
  background: #f5f6f7;
}
/* 危险操作按钮：红字 + 禁用时变灰 */
.ghost.danger {
  color: #c0392b;
  border-color: #e8b4b4;
}
.ghost.danger:hover {
  background: #fdf2f2;
}
.ghost:disabled {
  color: #aaa;
  border-color: #e5e5e5;
  background: #fafafa;
  cursor: not-allowed;
}
.table-wrap {
  max-height: 320px;
  overflow: auto;
}
table {
  width: 100%;
  border-collapse: collapse;
  font-size: 13px;
}
th,
td {
  padding: 8px 10px;
  text-align: right;
  white-space: nowrap;
  border-bottom: 1px solid #f0f0f0;
}
th {
  position: sticky;
  top: 0;
  background: #fafafa;
  color: #666;
  font-weight: 500;
}
th:first-child,
td:first-child {
  text-align: left;
}
.th-unit {
  margin-left: 3px;
  font-size: 11px;
  color: #aaa;
}
.time-cell {
  color: #888;
}
td.bad {
  color: #a32d2d;
  background: #fcebeb;
}
</style>
