<script setup>
import { devices, LIGHT_LEVELS, LIGHT_COUNT, levelText } from '../devices.js'

defineProps({
  state: { type: Object, default: () => ({}) },
  suggestions: { type: Array, default: () => [] },
  loadingKey: { type: String, default: '' },
  logs: { type: Array, default: () => [] },
  // 顶部提示文字，空字符串时不显示（例如：模拟模式、MQTT 未连接）
  tip: { type: String, default: '' },
  // 补光灯当前开灯数（硬件上报的 led / lights），null 表示还没收到
  lightLevel: { type: Number, default: null },
  lightOn: { type: Boolean, default: false }
})

const emit = defineEmits(['control'])
</script>

<template>
  <div>
    <div v-if="tip" class="mock-tip">{{ tip }}</div>

    <div v-if="suggestions.length" class="advice">
      <div class="advice-title">处理建议</div>
      <div v-for="(s, i) in suggestions" :key="i" class="advice-row">
        <span class="dot"></span>
        <span class="advice-text">{{ s.text }}</span>
        <button
          v-if="s.device"
          class="mini"
          :disabled="loadingKey === s.device"
          @click="emit('control', s.device, s.action, s.level)"
        >
          {{ loadingKey === s.device ? '执行中' : s.btnText }}
        </button>
        <span v-else class="manual">需人工处理</span>
      </div>
    </div>
    <div v-else class="advice ok">各项指标正常，无需操作</div>

    <div class="devices">
      <div v-for="d in devices" :key="d.key" class="device" :class="{ on: d.hasLevel ? lightOn : state[d.key] }">
        <div class="d-top">
          <span class="d-name">{{ d.name }}</span>
          <span class="d-state">
            <i class="lamp"></i>
            <template v-if="d.hasLevel">
              {{ lightLevel === null ? '开灯数未知' : levelText(lightLevel) }}
            </template>
            <template v-else>
              {{ state[d.key] ? '运行中' : '已停止' }}
            </template>
          </span>
        </div>
        <div class="d-desc">{{ d.desc }}</div>

        <button
          v-if="!d.hasLevel"
          class="d-btn"
          :class="{ stop: state[d.key] }"
          :disabled="loadingKey === d.key"
          @click="emit('control', d.key, !state[d.key])"
        >
          {{ loadingKey === d.key ? '执行中…' : state[d.key] ? d.offText : d.onText }}
        </button>

        <div v-else class="levels">
          <div class="bulbs">
            <span
              v-for="i in LIGHT_COUNT"
              :key="i"
              class="bulb"
              :class="{ on: (i - 1) < lightLevel }"
            ></span>
          </div>
          <div class="count-btns">
            <button
              v-for="lv in LIGHT_LEVELS"
              :key="lv"
              class="lv"
              :class="{ cur: lightLevel === lv }"
              :disabled="loadingKey === d.key"
              @click="emit('control', d.key, lv > 0, lv)"
            >
              {{ lv === 0 ? '关' : lv }}
            </button>
          </div>
          <div class="count-hint">开 {{ lightLevel === null ? '?' : lightLevel }} / {{ LIGHT_COUNT }} 盏</div>
        </div>
      </div>
    </div>

    <div v-if="logs.length" class="logs">
      <div class="advice-title">操作记录</div>
      <div v-for="(l, i) in logs" :key="i" class="log">{{ l }}</div>
    </div>
  </div>
</template>

<style scoped>
.mock-tip {
  padding: 8px 12px;
  margin-bottom: 12px;
  font-size: 12px;
  color: #854f0b;
  background: #fdf6e3;
  border: 1px dashed #e0b858;
  border-radius: 6px;
}
.advice {
  padding: 12px 14px;
  margin-bottom: 16px;
  background: #fdf6e3;
  border: 1px solid #f0d9a0;
  border-radius: 8px;
}
.advice.ok {
  background: #eaf3de;
  border-color: #c0dd97;
  color: #3b6d11;
  font-size: 13px;
}
.advice-title {
  font-size: 13px;
  font-weight: 500;
  margin-bottom: 8px;
}
.advice-row {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 4px 0;
  font-size: 13px;
}
.dot {
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background: #ba7517;
  flex: none;
}
.advice-text {
  flex: 1;
}
.mini {
  padding: 3px 10px;
  font-size: 12px;
  color: #854f0b;
  background: #fff;
  border: 1px solid #ba7517;
  border-radius: 5px;
  cursor: pointer;
}
.mini:disabled {
  opacity: 0.6;
  cursor: default;
}
.manual {
  font-size: 12px;
  color: #999;
}
.devices {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(220px, 1fr));
  gap: 12px;
}
.device {
  padding: 14px;
  border: 1px solid #e5e5e5;
  border-radius: 10px;
  background: #fafafa;
}
.device.on {
  border-color: #1d9e75;
  background: #e1f5ee;
}
.d-top {
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.d-name {
  font-size: 14px;
  font-weight: 500;
}
.d-state {
  display: flex;
  align-items: center;
  gap: 5px;
  font-size: 12px;
  color: #888;
}
.lamp {
  width: 7px;
  height: 7px;
  border-radius: 50%;
  background: #c9cccd;
}
.device.on .lamp {
  background: #1d9e75;
}
.device.on .d-state {
  color: #0f6e56;
}
.d-desc {
  margin: 6px 0 12px;
  font-size: 12px;
  color: #999;
}
.d-btn {
  width: 100%;
  padding: 6px 0;
  font-size: 13px;
  color: #fff;
  background: #1d9e75;
  border: none;
  border-radius: 6px;
  cursor: pointer;
}
.d-btn.stop {
  background: #888780;
}
.d-btn:disabled {
  opacity: 0.6;
  cursor: default;
}
.levels {
  display: flex;
  flex-direction: column;
  gap: 8px;
}
/* 5 盏小灯泡：亮的代表已开，灰的代表关 */
.bulbs {
  display: flex;
  gap: 8px;
}
.bulb {
  width: 14px;
  height: 14px;
  border-radius: 50%;
  background: #d4d7d9;
  box-shadow: inset 0 0 0 1px #c0c3c5;
  transition: background 0.3s ease, box-shadow 0.3s ease;
}
.bulb.on {
  background: #f5b731;
  box-shadow: 0 0 6px rgba(245, 183, 49, 0.7);
}
.count-btns {
  display: grid;
  grid-template-columns: repeat(6, 1fr);
  gap: 4px;
}
.count-hint {
  font-size: 12px;
  color: #888;
}
.lv {
  padding: 6px 0;
  font-size: 12px;
  color: #666;
  background: #fff;
  border: 1px solid #ddd;
  border-radius: 5px;
  cursor: pointer;
}
.lv:hover:not(:disabled) {
  border-color: #1d9e75;
  color: #0f6e56;
}
.lv.cur {
  color: #fff;
  background: #1d9e75;
  border-color: #1d9e75;
}
.lv:disabled {
  opacity: 0.6;
  cursor: default;
}
.logs {
  margin-top: 16px;
}
.log {
  padding: 4px 0;
  font-size: 12px;
  color: #777;
  border-bottom: 1px dashed #eee;
}
</style>
