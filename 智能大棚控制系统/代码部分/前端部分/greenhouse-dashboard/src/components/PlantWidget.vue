<script setup>
// 卡通植物卡片：根据设备状态播小动画
//   灌溉泵 → 水壶悬在植物上方，滴水滴进花盆
//   通风窗 → 吹风 + 叶子摇晃加快
//   增温棒 → 棒子发橙光 + 热浪往上飘（用来升温）
//   补光灯 → 5 盏灯，前 N 盏点亮（只补光，不增温）
//   有指标超标 → 植物没精神（歪头 + 叶子发灰）
import { computed } from 'vue'
import { levelText, LIGHT_COUNT } from '../devices.js'

const props = defineProps({
  // 设备开关状态 { window, heat, light, pump }
  state: { type: Object, default: () => ({}) },
  // 补光灯开几盏（0~5）
  lightLevel: { type: Number, default: null },
  // 是否有指标超标
  warn: { type: Boolean, default: false },
  // 是否还没收到任何传感器数据（空页面时植物不表态，只提示等待）
  empty: { type: Boolean, default: false }
})

const pumpOn = computed(() => !!props.state.pump)
const windowOn = computed(() => !!props.state.window)
const heatOn = computed(() => !!props.state.heat)
const lampOn = computed(() => props.lightLevel !== null && props.lightLevel > 0)
// 已开灯数量（0~5），用于决定前 N 盏灯亮
const litCount = computed(() => Math.max(0, Number(props.lightLevel) || 0))
// 5 盏灯的下标数组
const bulbs = Array.from({ length: LIGHT_COUNT }, (_, i) => i)
// 第 i 盏是否点亮
const isLit = (i) => i < litCount.value
// 第 i 盏灯在画面里的横向位置（居中均匀排开）
const lampX = (i) => 160 + (i - (LIGHT_COUNT - 1) / 2) * 50

// 下面这行文字，告诉用户现在正在发生什么
const caption = computed(() => {
  const acts = []
  if (lampOn.value) acts.push(`补光灯 ${levelText(props.lightLevel)}`)
  if (heatOn.value) acts.push('正在增温')
  if (pumpOn.value) acts.push('正在浇水')
  if (windowOn.value) acts.push('正在通风')
  if (!acts.length) {
    if (props.empty) return '等待传感器数据…'
    return props.warn ? '有指标超标，快去处理' : '环境舒适，作物状态良好'
  }
  return acts.join(' · ')
})
</script>

<template>
  <div class="pw">
    <svg viewBox="0 0 320 220" class="scene" role="img">
      <title>作物状态示意图</title>
      <desc>根据设备开关播放浇水、通风、增温、补光动画的卡通植物</desc>

      <rect x="0" y="0" width="320" height="220" rx="12" fill="#E6F1FB" />

      <!-- 补光灯：5 盏独立灯，前 litCount 盏点亮（其余灰色） -->
      <g class="lamps">
        <g
          v-for="i in bulbs"
          :key="i"
          class="lamp"
          :class="{ off: !isLit(i) }"
          :transform="`translate(${lampX(i)}, 42)`"
        >
          <circle class="lamp-glow" cx="0" cy="0" r="16" fill="#FAC775" />
          <circle class="lamp-core" cx="0" cy="0" r="9" />
          <rect class="lamp-base" x="-4" y="9" width="8" height="4" rx="1.5" />
        </g>
      </g>

      <!-- 通风：风线飘动 -->
      <g v-if="windowOn" class="wind">
        <path class="w1" d="M20 96 q22 -10 44 0 t44 0" fill="none" stroke="#85B7EB" stroke-width="2.5" stroke-linecap="round" />
        <path class="w2" d="M180 84 q22 -10 44 0 t44 0" fill="none" stroke="#85B7EB" stroke-width="2.5" stroke-linecap="round" />
        <path class="w3" d="M96 118 q22 -10 44 0 t44 0" fill="none" stroke="#85B7EB" stroke-width="2.5" stroke-linecap="round" />
      </g>

      <rect x="0" y="176" width="320" height="44" fill="#EAF3DE" />

      <!-- 植物本体 -->
      <g class="plant" :class="{ sad: warn, blown: windowOn }">
        <path d="M160 172 C 157 148 163 124 160 104" fill="none" stroke="#3B6D11" stroke-width="4" stroke-linecap="round" />
        <g transform="rotate(-20 138 130)">
          <ellipse class="leaf" cx="138" cy="130" rx="21" ry="10" fill="#639922" />
        </g>
        <g transform="rotate(16 182 142)">
          <ellipse class="leaf" cx="182" cy="142" rx="18" ry="9" fill="#97C459" />
        </g>
        <g transform="rotate(-4 160 108)">
          <ellipse class="leaf" cx="160" cy="108" rx="13" ry="8" fill="#97C459" />
        </g>
        <circle cx="160" cy="94" r="7" fill="#E24B4A" />
        <path d="M160 88 q3 -5 6 -6" fill="none" stroke="#3B6D11" stroke-width="2" stroke-linecap="round" />
      </g>

      <!-- 浇水：水壶悬在植物上方，水滴落进花盆 -->
      <g v-if="pumpOn" class="watering">
        <rect x="128" y="46" width="34" height="22" rx="5" fill="#378ADD" />
        <path d="M134 46 v-3 a7 4 0 0 1 14 0 v3" fill="none" stroke="#185FA5" stroke-width="3" stroke-linecap="round" />
        <path d="M130 66 L141 82" stroke="#378ADD" stroke-width="6" stroke-linecap="round" />
        <circle class="drop d1" cx="141" cy="88" r="4" fill="#378ADD" />
        <circle class="drop d2" cx="141" cy="88" r="3.2" fill="#378ADD" />
        <circle class="drop d3" cx="141" cy="88" r="4" fill="#378ADD" />
      </g>

      <!-- 花盆 -->
      <ellipse cx="160" cy="196" rx="66" ry="15" fill="#8B6F4E" />
      <path class="pot" d="M126 166 L194 166 L186 206 L134 206 Z" fill="#D85A30" />
      <rect x="120" y="158" width="80" height="12" rx="4" fill="#993C1D" />

      <!-- 增温棒：立在花盆左边，开启时棒子发橙光、热浪往上飘 -->
      <g class="heat" :class="{ on: heatOn }">
        <ellipse class="heat-glow" cx="104" cy="162" rx="22" ry="30" fill="#EF9F27" />
        <rect class="rod" x="98" y="150" width="12" height="40" rx="6" />
        <rect x="91" y="188" width="26" height="6" rx="3" fill="#888780" />
        <g v-if="heatOn" class="waves">
          <path class="hw hw1" d="M104 144 q6 -8 0 -16 q-6 -8 0 -16" fill="none" stroke="#E24B4A" stroke-width="2.5" stroke-linecap="round" />
          <path class="hw hw2" d="M104 144 q6 -8 0 -16 q-6 -8 0 -16" fill="none" stroke="#EF9F27" stroke-width="2.5" stroke-linecap="round" />
        </g>
      </g>

      <!-- 花盆上的笑脸 -->
      <g class="face" :class="{ sad: warn }">
        <circle cx="146" cy="180" r="5.5" fill="#fff" />
        <circle cx="174" cy="180" r="5.5" fill="#fff" />
        <circle cx="147" cy="181" r="2.6" fill="#2C2C2A" />
        <circle cx="175" cy="181" r="2.6" fill="#2C2C2A" />
        <path v-if="!warn" d="M152 190 Q160 196 168 190" fill="none" stroke="#2C2C2A" stroke-width="2" stroke-linecap="round" />
        <path v-else d="M152 194 Q160 188 168 194" fill="none" stroke="#2C2C2A" stroke-width="2" stroke-linecap="round" />
        <ellipse cx="138" cy="186" rx="4" ry="2.5" fill="#F0997B" opacity="0.8" />
        <ellipse cx="182" cy="186" rx="4" ry="2.5" fill="#F0997B" opacity="0.8" />
      </g>
    </svg>

    <div class="pw-cap" :class="{ bad: warn && !empty && !pumpOn && !windowOn && !heatOn && !lampOn }">
      {{ caption }}
    </div>
  </div>
</template>

<style scoped>
.pw {
  padding: 4px 0 0;
}
.scene {
  display: block;
  width: 100%;
  max-width: 340px;
  margin: 0 auto;
  border-radius: 12px;
}

/* 补光灯：每盏独立，点亮时黄色发光，熄灭时灰色 */
.lamp-core {
  fill: #ef9f27;
  transition: fill 0.35s ease;
}
.lamp-base {
  fill: #9a9d9f;
}
.lamp-glow {
  opacity: 0;
  transform-box: fill-box;
  transform-origin: center;
  transition: opacity 0.35s ease;
}
.lamp:not(.off) .lamp-glow {
  opacity: 0.5;
  animation: glowPulse 2.6s ease-in-out infinite;
}
.lamp.off .lamp-core {
  fill: #c4c7c9;
}
@keyframes glowPulse {
  0%, 100% { transform: scale(1); }
  50% { transform: scale(1.12); }
}

/* 增温棒：关闭时灰色，开启时发橙光 */
.heat-glow {
  opacity: 0;
  transition: opacity 0.4s ease;
}
.heat.on .heat-glow {
  opacity: 0.18;
}
.rod {
  fill: #b4b2a9;
  transition: fill 0.3s ease;
}
.heat.on .rod {
  fill: #d85a30;
}
/* 热浪：两条一波一波往上飘 */
.hw {
  opacity: 0;
  animation: heatRise 1.5s ease-out infinite;
}
.hw.hw2 { animation-delay: 0.75s; }
@keyframes heatRise {
  0% { transform: translateY(8px); opacity: 0; }
  30% { opacity: 0.95; }
  100% { transform: translateY(-12px); opacity: 0; }
}

/* 水滴：从壶嘴落进花盆 */
.drop {
  animation: drop 1.1s ease-in infinite;
}
.drop.d2 { animation-delay: 0.36s; }
.drop.d3 { animation-delay: 0.72s; }
@keyframes drop {
  0% { transform: translateY(0); opacity: 0; }
  15% { opacity: 1; }
  100% { transform: translateY(84px); opacity: 0; }
}

/* 风：三条线从左往右飘 */
.wind path {
  animation: windMove 1.6s linear infinite;
}
.wind .w2 { animation-delay: 0.4s; }
.wind .w3 { animation-delay: 0.8s; }
@keyframes windMove {
  0% { transform: translateX(-16px); opacity: 0; }
  25% { opacity: 1; }
  100% { transform: translateX(24px); opacity: 0; }
}

/* 植物本体：风吹时摇晃加快 */
.plant {
  transform-box: fill-box;
  transform-origin: 50% 100%;
  animation: sway 3.6s ease-in-out infinite;
}
.plant.blown {
  animation-duration: 1.1s;
}
@keyframes sway {
  0%, 100% { transform: rotate(-1.6deg); }
  50% { transform: rotate(1.6deg); }
}

/* 叶子轻微浮动 */
.leaf {
  transform-box: fill-box;
  transform-origin: 100% 50%;
  animation: leafBob 2.8s ease-in-out infinite;
}
@keyframes leafBob {
  0%, 100% { transform: scaleY(1); }
  50% { transform: scaleY(0.92); }
}

/* 超标：歪头 + 叶子发灰 */
.plant.sad {
  animation: none;
  transform: rotate(7deg);
}
.plant.sad .leaf {
  animation: none;
  fill: #b4b2a9;
}

.pw-cap {
  margin-top: 6px;
  font-size: 13px;
  color: #0f6e56;
  text-align: center;
}
.pw-cap.bad {
  color: #a32d2d;
}
</style>
