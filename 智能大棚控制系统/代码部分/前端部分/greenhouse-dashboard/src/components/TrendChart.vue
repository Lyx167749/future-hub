<script setup>
import { ref, onMounted, onBeforeUnmount, watch } from 'vue'
import * as echarts from 'echarts'

const props = defineProps({
  times: { type: Array, default: () => [] },
  values: { type: Array, default: () => [] },
  name: { type: String, default: '' },
  unit: { type: String, default: '' },
  safe: { type: Array, default: () => [] }
})

const box = ref(null)
let chart = null

function render() {
  if (!chart) return
  chart.setOption(
    {
      tooltip: {
        trigger: 'axis',
        valueFormatter: (v) => `${v} ${props.unit}`.trim()
      },
      grid: { left: 50, right: 24, top: 24, bottom: 40 },
      xAxis: {
        type: 'category',
        data: props.times,
        boundaryGap: false,
        axisLine: { lineStyle: { color: '#ccc' } },
        axisLabel: { color: '#888', fontSize: 11, hideOverlap: true }
      },
      yAxis: {
        type: 'value',
        name: props.unit,
        nameTextStyle: { color: '#888', fontSize: 11 },
        axisLabel: { color: '#888', fontSize: 11 },
        splitLine: { lineStyle: { color: '#eee' } }
      },
      series: [
        {
          name: props.name,
          type: 'line',
          smooth: true,
          symbol: 'circle',
          symbolSize: 5,
          data: props.values,
          lineStyle: { width: 2, color: '#1d9e75' },
          itemStyle: { color: '#1d9e75' },
          areaStyle: { color: 'rgba(29,158,117,0.12)' },
          markLine: {
            silent: true,
            symbol: 'none',
            label: { fontSize: 11, color: '#a32d2d', formatter: '{b}' },
            lineStyle: { color: '#e24b4a', type: 'dashed' },
            data: [
              { name: '上限', yAxis: props.safe[1] },
              { name: '下限', yAxis: props.safe[0] }
            ]
          }
        }
      ]
    },
    true
  )
}

function onResize() {
  if (chart) chart.resize()
}

onMounted(() => {
  chart = echarts.init(box.value)
  render()
  window.addEventListener('resize', onResize)
})

onBeforeUnmount(() => {
  window.removeEventListener('resize', onResize)
  if (chart) chart.dispose()
})

watch(
  () => [props.times, props.values, props.name, props.unit, props.safe],
  render,
  { deep: true }
)
</script>

<template>
  <div ref="box" class="chart"></div>
</template>

<style scoped>
.chart {
  width: 100%;
  height: 320px;
}
</style>
