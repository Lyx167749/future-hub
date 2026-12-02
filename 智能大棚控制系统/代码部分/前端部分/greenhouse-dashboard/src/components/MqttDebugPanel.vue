<script setup>
// MQTT 调试面板：手动往任意话题发消息，并查看收到的消息
// 用途：硬件还没接好时，先验证「网页发得出去、收得进来」
import { ref, reactive } from 'vue'
import {
  mqttConnected,
  mqttLog,
  MQTT_URL,
  TOPIC_CMD,
  publishTopic
} from '../api.js'

const open = ref(false)
const topic = ref(TOPIC_CMD)
const payload = ref('{"device":"window","state":1}')
const sending = ref(false)
const tip = ref('')

// 快捷消息：点一下直接填入，省得手打 JSON
const quickList = [
  { label: '开窗', text: '{"device":"window","state":1}' },
  { label: '关窗', text: '{"device":"window","state":0}' },
  { label: '开补光灯', text: '{"device":"light","state":1}' },
  { label: '启动灌溉', text: '{"device":"pump","state":1}' },
  { label: '查询状态', text: '{"action":"getStatus"}' }
]

async function send() {
  if (sending.value) return
  tip.value = ''
  sending.value = true
  try {
    await publishTopic(topic.value.trim(), payload.value)
    tip.value = '已发送'
  } catch (e) {
    tip.value = e.message || '发送失败'
  } finally {
    sending.value = false
  }
}
</script>

<template>
  <div class="dbg">
    <button class="dbg-toggle" @click="open = !open">
      {{ open ? '▾' : '▸' }} MQTT 调试面板
      <span class="dbg-state" :class="{ on: mqttConnected }">
        {{ mqttConnected ? '已连接' : '未连接' }}
      </span>
    </button>

    <div v-if="open" class="dbg-body">
      <div class="dbg-url">服务器：{{ MQTT_URL }}</div>

      <div class="row">
        <span class="lb">话题</span>
        <input v-model="topic" class="inp" placeholder="例如 greenhouse/gh001/cmd" />
      </div>

      <div class="row">
        <span class="lb">消息</span>
        <textarea v-model="payload" class="inp ta" rows="2" spellcheck="false"></textarea>
      </div>

      <div class="row quick">
        <span class="lb">快捷</span>
        <button v-for="q in quickList" :key="q.label" class="chip" @click="payload = q.text">
          {{ q.label }}
        </button>
      </div>

      <div class="row">
        <button class="send" :disabled="!mqttConnected || sending" @click="send">
          {{ sending ? '发送中…' : '发送' }}
        </button>
        <span v-if="tip" class="tip">{{ tip }}</span>
        <span v-if="!mqttConnected" class="tip warn">未连接到服务器，连上后才能发送</span>
      </div>

      <div class="logs">
        <div class="logs-title">收到的消息（{{ mqttLog.length }}）</div>
        <div v-if="!mqttLog.length" class="empty">还没有收到任何消息</div>
        <div v-for="(l, i) in mqttLog" :key="i" class="log">
          <span class="t">{{ l.time }}</span>
          <span class="tp">{{ l.topic }}</span>
          <span class="tx">{{ l.text }}</span>
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.dbg {
  margin-bottom: 16px;
  border: 1px solid #e5e5e5;
  border-radius: 8px;
  background: #fafafa;
}
.dbg-toggle {
  display: flex;
  align-items: center;
  gap: 6px;
  width: 100%;
  padding: 8px 12px;
  font-size: 13px;
  color: #666;
  background: none;
  border: none;
  cursor: pointer;
}
.dbg-state {
  margin-left: auto;
  padding: 1px 8px;
  font-size: 11px;
  color: #999;
  background: #eee;
  border-radius: 10px;
}
.dbg-state.on {
  color: #0f6e56;
  background: #e1f5ee;
}
.dbg-body {
  padding: 4px 12px 12px;
}
.dbg-url {
  padding: 4px 0 8px;
  font-size: 12px;
  color: #999;
  word-break: break-all;
}
.row {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 4px 0;
}
.lb {
  flex: none;
  width: 36px;
  font-size: 12px;
  color: #888;
}
.inp {
  flex: 1;
  padding: 6px 8px;
  font-size: 13px;
  font-family: Consolas, Monaco, monospace;
  border: 1px solid #ddd;
  border-radius: 6px;
}
.ta {
  resize: vertical;
}
.chip {
  padding: 3px 10px;
  font-size: 12px;
  color: #444;
  background: #fff;
  border: 1px solid #ddd;
  border-radius: 12px;
  cursor: pointer;
}
.chip:hover {
  border-color: #1d9e75;
  color: #0f6e56;
}
.send {
  padding: 6px 18px;
  font-size: 13px;
  color: #fff;
  background: #1d9e75;
  border: none;
  border-radius: 6px;
  cursor: pointer;
}
.send:disabled {
  opacity: 0.5;
  cursor: default;
}
.tip {
  font-size: 12px;
  color: #0f6e56;
}
.tip.warn {
  color: #ba7517;
}
.logs {
  margin-top: 10px;
  border-top: 1px dashed #e0e0e0;
}
.logs-title {
  padding: 8px 0 4px;
  font-size: 12px;
  font-weight: 500;
  color: #666;
}
.empty {
  padding: 6px 0;
  font-size: 12px;
  color: #bbb;
}
.log {
  display: flex;
  gap: 8px;
  padding: 4px 0;
  font-size: 12px;
  font-family: Consolas, Monaco, monospace;
  border-bottom: 1px dashed #f0f0f0;
}
.t {
  flex: none;
  color: #aaa;
}
.tp {
  flex: none;
  max-width: 45%;
  color: #1d7fb8;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.tx {
  color: #555;
  word-break: break-all;
}
</style>
