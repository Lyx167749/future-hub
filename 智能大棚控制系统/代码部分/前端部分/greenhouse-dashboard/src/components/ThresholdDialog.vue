<script setup>
import { ref, watch } from 'vue'

const props = defineProps({
  show: { type: Boolean, default: false },
  metric: { type: Object, required: true },
  value: { type: Array, default: () => [0, 0] }
})

const emit = defineEmits(['close', 'save'])

const min = ref(0)
const max = ref(0)

watch(
  () => props.show,
  (v) => {
    if (v) {
      min.value = props.value[0]
      max.value = props.value[1]
    }
  }
)

function save() {
  const lo = Number(min.value)
  const hi = Number(max.value)
  if (Number.isNaN(lo) || Number.isNaN(hi)) {
    alert('请输入数字')
    return
  }
  if (lo >= hi) {
    alert('下限必须小于上限')
    return
  }
  emit('save', [lo, hi])
}
</script>

<template>
  <div v-if="show" class="mask" @click.self="emit('close')">
    <div class="dialog">
      <h3>{{ metric.name }} 阈值设置</h3>
      <div class="row">
        <label>下限</label>
        <input v-model="min" type="number" step="0.1" />
        <span class="unit">{{ metric.unit }}</span>
      </div>
      <div class="row">
        <label>上限</label>
        <input v-model="max" type="number" step="0.1" />
        <span class="unit">{{ metric.unit }}</span>
      </div>
      <p class="tip">超出该范围时，卡片变红并在图表上标出警戒线</p>
      <div class="actions">
        <button class="ghost" @click="emit('close')">取消</button>
        <button class="primary" @click="save">保存</button>
      </div>
    </div>
  </div>
</template>

<style scoped>
.mask {
  position: fixed;
  inset: 0;
  z-index: 10;
  display: flex;
  align-items: center;
  justify-content: center;
  background: rgba(0, 0, 0, 0.35);
}
.dialog {
  width: 320px;
  padding: 20px;
  background: #fff;
  border-radius: 12px;
}
h3 {
  margin: 0 0 16px;
  font-size: 15px;
  font-weight: 500;
}
.row {
  display: flex;
  align-items: center;
  gap: 10px;
  margin-bottom: 12px;
}
.row label {
  width: 40px;
  font-size: 13px;
  color: #666;
}
.row input {
  flex: 1;
  padding: 6px 10px;
  font-size: 13px;
  border: 1px solid #ddd;
  border-radius: 6px;
}
.unit {
  font-size: 12px;
  color: #999;
}
.tip {
  margin: 4px 0 16px;
  font-size: 12px;
  color: #999;
}
.actions {
  display: flex;
  justify-content: flex-end;
  gap: 10px;
}
button {
  padding: 6px 16px;
  font-size: 13px;
  border-radius: 6px;
  cursor: pointer;
  border: 1px solid #ddd;
}
.ghost {
  background: #fff;
  color: #555;
}
.primary {
  background: #1d9e75;
  color: #fff;
  border-color: #1d9e75;
}
</style>
