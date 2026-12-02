// 一键查找 ESP32-CAM 的 IP
// 原理分两步：
//   1. 用 TCP 快速探谁的 81 端口是开的（视频流专用端口，普通设备不会开）
//   2. 对开放 81 的 IP 发一次 /capture，确认返回的是 JPEG
// 分两步是因为 ESP32 的 httpd 只能同时处理几个连接，254 个 HTTP 并发会把它挤爆
// 用法：双击同目录的「查找摄像头.bat」，或在终端运行 node find-camera.mjs

import os from 'node:os'
import net from 'node:net'
import http from 'node:http'

const PORT_TIMEOUT = 700 // 探测 81 端口的超时
const HTTP_TIMEOUT = 2000 // 验证 /capture 的超时
const BATCH = 40 // 并发数

// 自动取本机所有局域网 IPv4 的前三段，例如 192.168.43
function getSubnets() {
  const out = []
  const ifaces = os.networkInterfaces()
  for (const name of Object.keys(ifaces)) {
    for (const info of ifaces[name] || []) {
      if (info.family === 'IPv4' && !info.internal) {
        const p = info.address.split('.')
        const subnet = `${p[0]}.${p[1]}.${p[2]}`
        if (!out.includes(subnet)) out.push(subnet)
      }
    }
  }
  return out
}

// 只用 TCP 握手探一下端口开没开，连上就立刻断开，不给设备压力
function probePort(ip) {
  return new Promise((resolve) => {
    const sock = new net.Socket()
    let done = false
    const finish = (ok) => {
      if (done) return
      done = true
      sock.destroy()
      resolve(ok ? ip : null)
    }
    sock.setTimeout(PORT_TIMEOUT)
    sock.once('connect', () => finish(true))
    sock.once('timeout', () => finish(false))
    sock.once('error', () => finish(false))
    sock.connect(81, ip)
  })
}

// 确认这台设备真的会吐 JPEG
function verify(ip) {
  return new Promise((resolve) => {
    const req = http.get({ host: ip, port: 80, path: '/capture', timeout: HTTP_TIMEOUT }, (res) => {
      const ct = res.headers['content-type'] || ''
      const isCam = res.statusCode === 200 && ct.includes('image/jpeg')
      res.resume() // 丢弃响应体，不下载图片
      resolve(isCam ? ip : null)
    })
    req.on('error', () => resolve(null))
    req.on('timeout', () => {
      req.destroy()
      resolve(null)
    })
  })
}

async function scanSubnet(subnet) {
  const ips = []
  for (let i = 1; i <= 254; i++) ips.push(`${subnet}.${i}`)

  // 第一步：批量探 81 端口
  const open = []
  for (let i = 0; i < ips.length; i += BATCH) {
    const results = await Promise.all(ips.slice(i, i + BATCH).map(probePort))
    results.forEach((r) => r && open.push(r))
  }

  // 第二步：逐个确认（串行，避免压垮设备）
  const found = []
  for (const ip of open) {
    const ok = await verify(ip)
    if (ok) found.push(ip)
  }
  return found
}

const subnets = getSubnets()
if (subnets.length === 0) {
  console.log('没找到本机的局域网 IP，请确认已连上 WiFi 或手机热点。')
  process.exit(1)
}

console.log('正在扫描网段：' + subnets.join(' / ') + '  ...')
console.log('（约 10~20 秒，请稍等）\n')

let total = []
for (const s of subnets) {
  total = total.concat(await scanSubnet(s))
}

if (total.length === 0) {
  console.log('没扫到摄像头。请依次检查：')
  console.log('  1. 摄像头通电了吗（USB 插好 / 独立电源接好）')
  console.log('  2. 手机热点或 WiFi 开了吗（摄像头要靠它联网）')
  console.log('  3. 电脑连的是不是同一个热点')
  console.log('  4. 上电后要等约 20~30 秒才连得上，别急着重扫')
} else {
  console.log('找到摄像头：')
  total.forEach((ip) => {
    console.log(`  ${ip}`)
    console.log(`    实时流   http://${ip}:81/stream`)
    console.log(`    抓拍     http://${ip}/capture`)
  })
  console.log('\n把这个 IP 填进页面的摄像头输入框，回车即可。')
}
