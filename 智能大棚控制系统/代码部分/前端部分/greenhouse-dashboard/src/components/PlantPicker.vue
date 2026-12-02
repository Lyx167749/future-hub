<script setup>
// 植物标准选择器：选一种作物，自动把它的适宜范围套用到页面阈值
// 接口不可用时自动退回内置列表，并在输入框下方给出提示
import { ref, computed, onMounted, onUnmounted } from 'vue'
import { searchPlants, toThresholds, plantSummary, filterFallback } from '../plant.js'

const emit = defineEmits(['choose', 'reset'])

const keyword = ref('')
const list = ref([])
const open = ref(false)
const loading = ref(false)
const usingFallback = ref(false)
const current = ref(null)

const hasResult = computed(() => list.value.length > 0)

async function load(kw) {
  loading.value = true
  try {
    list.value = await searchPlants(kw)
    usingFallback.value = false
  } catch (e) {
    // 接口挂了：用内置数据，功能不中断
    list.value = filterFallback(kw)
    usingFallback.value = true
  } finally {
    loading.value = false
  }
}

let timer = null
function onInput() {
  open.value = true
  clearTimeout(timer)
  timer = setTimeout(() => load(keyword.value), 300)
}

function pick(p) {
  current.value = p
  open.value = false
  emit('choose', p)
}

function clear() {
  current.value = null
  keyword.value = ''
  list.value = []
  emit('reset')
}

onMounted(() => {
  load('')
  // 点外面收起下拉
  document.addEventListener('click', onDocClick)
})
onUnmounted(() => document.removeEventListener('click', onDocClick))

function onDocClick(e) {
  if (!e.target.closest('.pk')) open.value = false
}
</script>

<template>
  <div class="pk">
    <div class="pk-row">
      <input
        v-model="keyword"
        class="pk-input"
        type="text"
        placeholder="搜索作物，如 番茄 / 叶菜"
        @focus="open = true"
        @input="onInput"
      />
      <span v-if="loading" class="pk-loading">搜索中…</span>
    </div>

    <div v-if="current" class="pk-cur">
      <span class="pk-cur-name">当前标准：{{ current.name }}</span>
      <span class="pk-cur-cat">{{ current.category }}</span>
      <button class="pk-clear" @click="clear">恢复默认</button>
    </div>

    <div v-if="open && (hasResult || usingFallback)" class="pk-drop">
      <div v-if="usingFallback" class="pk-warn">
        植物库接口暂不可用，已切换为内置数据
      </div>
      <button v-for="p in list" :key="p.id ?? p.name" class="pk-item" @click="pick(p)">
        <span class="pk-item-top">
          <span class="pk-name">{{ p.name }}</span>
          <span class="pk-cat">{{ p.category }}</span>
        </span>
        <span class="pk-sum">{{ plantSummary(p) }}</span>
      </button>
      <div v-if="!hasResult" class="pk-empty">没有匹配的作物</div>
    </div>
  </div>
</template>

<style scoped>
.pk {
  position: relative;
  min-width: 220px;
}
.pk-row {
  display: flex;
  align-items: center;
  gap: 6px;
}
.pk-input {
  width: 100%;
  padding: 5px 10px;
  font-size: 13px;
  border: 1px solid #ddd;
  border-radius: 6px;
}
.pk-input:focus {
  outline: none;
  border-color: #1d9e75;
}
.pk-loading {
  position: absolute;
  right: 8px;
  font-size: 11px;
  color: #999;
}
.pk-cur {
  display: flex;
  align-items: center;
  gap: 6px;
  margin-top: 6px;
  font-size: 12px;
}
.pk-cur-name {
  color: #0f6e56;
  font-weight: 500;
}
.pk-cur-cat {
  padding: 1px 6px;
  font-size: 11px;
  color: #854f0b;
  background: #fdf6e3;
  border-radius: 8px;
}
.pk-clear {
  margin-left: auto;
  padding: 2px 8px;
  font-size: 11px;
  color: #666;
  background: #fff;
  border: 1px solid #ddd;
  border-radius: 10px;
  cursor: pointer;
}
.pk-drop {
  position: absolute;
  z-index: 20;
  top: 100%;
  left: 0;
  width: 320px;
  max-height: 280px;
  overflow-y: auto;
  margin-top: 4px;
  background: #fff;
  border: 1px solid #e0e0e0;
  border-radius: 8px;
  box-shadow: 0 4px 16px rgba(0, 0, 0, 0.08);
}
.pk-warn {
  padding: 6px 10px;
  font-size: 11px;
  color: #854f0b;
  background: #fdf6e3;
  border-bottom: 1px solid #f0d9a0;
}
.pk-item {
  display: block;
  width: 100%;
  padding: 8px 10px;
  text-align: left;
  background: none;
  border: none;
  border-bottom: 1px solid #f5f5f5;
  cursor: pointer;
}
.pk-item:hover {
  background: #f7faf8;
}
.pk-item-top {
  display: flex;
  align-items: center;
  gap: 6px;
}
.pk-name {
  font-size: 13px;
  font-weight: 500;
  color: #2c2c2a;
}
.pk-cat {
  padding: 0 6px;
  font-size: 11px;
  color: #888;
  background: #f1f1ef;
  border-radius: 8px;
}
.pk-sum {
  display: block;
  margin-top: 3px;
  font-size: 11px;
  color: #999;
}
.pk-empty {
  padding: 12px;
  font-size: 12px;
  color: #bbb;
  text-align: center;
}
</style>
