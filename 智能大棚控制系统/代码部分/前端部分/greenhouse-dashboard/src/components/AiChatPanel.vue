<template>
  <div class="chat">
    <div class="msgs" ref="box">
      <div v-if="messages.length === 0" class="welcome">
        <p>我是大棚智能助手，可以结合植物标准和实时环境数据为你诊断。</p>
        <p class="eg">试试问：<b>大棚里的番茄现在温度合适吗？</b></p>
      </div>

      <div v-for="(m, i) in messages" :key="i" class="row" :class="m.role">
        <div class="avatar" :class="m.role">{{ m.role === 'user' ? '我' : 'AI' }}</div>
        <div class="bubble" :class="m.role">{{ m.text }}</div>
      </div>

      <div v-if="loading" class="row bot">
        <div class="avatar bot">AI</div>
        <div class="bubble bot typing">思考中…</div>
      </div>
    </div>

    <!-- 快捷问句：点一下直接发送，方便你快速体验 -->
    <div class="chips">
      <button v-for="q in quick" :key="q" class="chip" type="button" @click="send(q)">{{ q }}</button>
    </div>

    <form class="input" @submit.prevent="submit">
      <input
        v-model="text"
        type="text"
        placeholder="输入你的问题，例如：现在的湿度适合黄瓜吗？"
        :disabled="loading"
      />
      <button type="submit" class="send" :disabled="loading || !text.trim()">
        {{ loading ? '发送中' : '发送' }}
      </button>
    </form>
  </div>
</template>

<script setup>
import { ref, nextTick } from 'vue'
import { aiChat } from '../api.js'

const text = ref('')
const messages = ref([])
const loading = ref(false)
const box = ref(null)

// 几个内置问句，覆盖「识别植物名 + 调实时数据对比」的典型场景
const quick = [
  '番茄现在的温度合适吗？',
  '生菜怎么种？',
  '现在的湿度适合黄瓜吗？'
]

// 发送一条问题：先上屏用户气泡，再调接口、把回复渲染成 AI 气泡
async function send(q) {
  const question = (q ?? text.value).trim()
  if (!question || loading.value) return

  messages.value.push({ role: 'user', text: question })
  text.value = ''
  loading.value = true
  scrollDown()

  try {
    const reply = await aiChat(question)
    messages.value.push({ role: 'bot', text: reply || '（暂无回复）' })
  } catch (e) {
    messages.value.push({ role: 'bot', text: '⚠️ 问答失败：' + (e.message || e) })
  } finally {
    loading.value = false
    scrollDown()
  }
}

function submit() {
  send()
}

// 新消息后自动滚到底部
function scrollDown() {
  nextTick(() => {
    if (box.value) box.value.scrollTop = box.value.scrollHeight
  })
}
</script>

<style scoped>
.chat {
  display: flex;
  flex-direction: column;
  height: 420px;
}
/* 消息区：可滚动 */
.msgs {
  flex: 1;
  overflow-y: auto;
  padding: 4px 2px 12px;
  display: flex;
  flex-direction: column;
  gap: 12px;
}
.welcome {
  margin: auto;
  text-align: center;
  color: #888;
  font-size: 13px;
  line-height: 1.7;
}
.welcome .eg {
  margin-top: 8px;
  color: #0f6e56;
}
.welcome .eg b {
  font-weight: 600;
}
.row {
  display: flex;
  align-items: flex-start;
  gap: 8px;
}
.row.user {
  flex-direction: row-reverse;
}
.avatar {
  flex: none;
  width: 30px;
  height: 30px;
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 12px;
  color: #fff;
  background: #1d9e75;
}
.avatar.bot {
  background: #5470c6;
}
/* 气泡：AI 回复用 pre-wrap 保留 \n 换行 */
.bubble {
  max-width: 78%;
  padding: 10px 14px;
  border-radius: 12px;
  font-size: 14px;
  line-height: 1.65;
  white-space: pre-wrap;
  word-break: break-word;
}
.bubble.bot {
  background: #f1f3f8;
  color: #1f2937;
  border-top-left-radius: 4px;
}
.bubble.user {
  background: #1d9e75;
  color: #fff;
  border-top-right-radius: 4px;
}
.bubble.typing {
  color: #888;
}
/* 快捷问句 */
.chips {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
  padding: 8px 0;
}
.chip {
  padding: 5px 12px;
  font-size: 12px;
  color: #0f6e56;
  background: #e1f5ee;
  border: 1px solid #9fe1cb;
  border-radius: 16px;
  cursor: pointer;
}
.chip:hover {
  background: #d2efe6;
}
/* 输入区 */
.input {
  display: flex;
  gap: 8px;
  padding-top: 8px;
  border-top: 1px solid #eee;
}
.input input {
  flex: 1;
  padding: 9px 12px;
  font-size: 14px;
  border: 1px solid #ddd;
  border-radius: 8px;
  outline: none;
}
.input input:focus {
  border-color: #1d9e75;
}
.send {
  padding: 9px 18px;
  font-size: 14px;
  color: #fff;
  background: #1d9e75;
  border: none;
  border-radius: 8px;
  cursor: pointer;
}
.send:hover {
  background: #0f6e56;
}
.send:disabled {
  opacity: 0.6;
  cursor: default;
}
</style>
