<script setup>
import { ref, computed, watch, onUnmounted } from 'vue'

// 摄像头 IP。ESP32-CAM 重启后 IP 可能变，页面上可以直接改并记住
const LS_KEY = 'greenhouse-cam-ip'
const ip = ref(localStorage.getItem(LS_KEY) || '192.168.43.36')

const mode = ref('stream') // stream = 实时流，snap = 定时抓拍
const status = ref('loading') // loading / ok / error
const snapKey = ref(Date.now()) // 抓拍防缓存
const imgKey = ref(0) // 改变它 = 强制重新建立连接

// 实时流：一条长连接，服务端持续推送 JPEG 帧
const streamUrl = computed(() => `http://${ip.value}:81/stream`)

// 抓拍：单帧 JPEG，必须加时间戳参数，否则浏览器会拿缓存的旧图
const snapUrl = computed(() => `http://${ip.value}/capture?t=${snapKey.value}`)

const imgSrc = computed(() => (mode.value === 'stream' ? streamUrl.value : snapUrl.value))

function reload() {
  status.value = 'loading'
  imgKey.value++
}

// IP 或模式变化时重新连接
watch([ip, mode], () => {
  status.value = 'loading'
  imgKey.value++
})
watch(ip, (v) => localStorage.setItem(LS_KEY, v))

// 抓拍模式：每 3 秒换新的一帧
let timer = null
watch(
  mode,
  (m) => {
    clearInterval(timer)
    if (m === 'snap') timer = setInterval(() => (snapKey.value = Date.now()), 3000)
  },
  { immediate: true }
)
onUnmounted(() => clearInterval(timer))

// 保存当前画面：后端开了 CORS，所以能 fetch 成 blob 再下载
async function saveSnapshot() {
  try {
    const res = await fetch(`http://${ip.value}/capture?t=${Date.now()}`)
    const url = URL.createObjectURL(await res.blob())
    const a = document.createElement('a')
    a.href = url
    a.download = `大棚画面_${Date.now()}.jpg`
    a.click()
    URL.revokeObjectURL(url)
  } catch (e) {
    status.value = 'error'
  }
}
</script>

<template>
  <div class="cam">
    <div class="bar">
      <span class="dot" :class="status" />
      <span class="state">
        {{ status === 'ok' ? '已连接' : status === 'loading' ? '连接中…' : '连接失败' }}
      </span>

      <span class="addr">http://</span>
      <input v-model.lazy="ip" class="ip" placeholder="摄像头 IP" />

      <div class="spacer" />

      <button class="tab" :class="{ on: mode === 'stream' }" @click="mode = 'stream'">实时流</button>
      <button class="tab" :class="{ on: mode === 'snap' }" @click="mode = 'snap'">抓拍</button>
      <button class="ghost" @click="reload">重连</button>
      <button class="ghost" @click="saveSnapshot">保存画面</button>
    </div>

    <div class="frame">
      <img
        :key="imgKey"
        :src="imgSrc"
        alt=""
        :class="{ hide: status !== 'ok' }"
        @load="status = 'ok'"
        @error="status = 'error'"
      />
      <div v-if="status === 'loading'" class="msg">正在连接摄像头…</div>
      <div v-else-if="status === 'error'" class="msg err">
        <div>连接失败：{{ imgSrc.split('?')[0] }}</div>
        <div class="tip">
          摄像头通电了吗？IP 对吗？电脑和它在同一个 WiFi 下吗？（ESP32 最多 1~2 个客户端）
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.cam {
  display: flex;
  flex-direction: column;
  gap: 10px;
}

.bar {
  display: flex;
  align-items: center;
  gap: 8px;
  flex-wrap: wrap;
}

.spacer {
  flex: 1;
}

.state {
  font-size: 13px;
  color: #555;
}

.addr {
  font-size: 12px;
  color: #999;
}

.ip {
  width: 130px;
  padding: 5px 8px;
  font-size: 13px;
  border: 1px solid #ddd;
  border-radius: 6px;
  outline: none;
}

.ip:focus {
  border-color: #1d9e75;
}

.tab {
  padding: 5px 12px;
  font-size: 13px;
  color: #555;
  background: #fff;
  border: 1px solid #ddd;
  border-radius: 6px;
  cursor: pointer;
}

.tab.on {
  color: #fff;
  background: #1d9e75;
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

/* 状态灯 */
.dot {
  width: 8px;
  height: 8px;
  border-radius: 50%;
  background: #bbb;
}

.dot.ok {
  background: #1d9e75;
}

.dot.loading {
  background: #e8a33d;
}

.dot.error {
  background: #e24b4a;
}

.frame {
  position: relative;
  width: 100%;
  aspect-ratio: 16 / 9;
  background: #1a1a1a;
  border-radius: 8px;
  overflow: hidden;
  display: flex;
  align-items: center;
  justify-content: center;
}

.frame img {
  width: 100%;
  height: 100%;
  object-fit: contain;
}

/* 用透明隐藏而不是 v-if 删除：img 必须一直在，才会触发 load / error */
.frame img.hide {
  opacity: 0;
}

.frame .msg {
  position: absolute;
  padding: 0 20px;
  font-size: 14px;
  color: #bbb;
  text-align: center;
}

.frame .msg.err {
  color: #e88;
}

.frame .tip {
  margin-top: 8px;
  font-size: 12px;
  color: #999;
}
</style>
