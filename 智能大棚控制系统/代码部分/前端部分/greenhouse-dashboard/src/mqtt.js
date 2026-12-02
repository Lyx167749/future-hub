// MQTT 连接层
// 作用：把「打开通风窗」这类指令，发到指定的话题(topic)上；
//      硬件同学让 ESP32 订阅同一个话题，就能收到指令。
//
// 注意：浏览器不能直接连普通 MQTT 的 1883 端口（那是 TCP），
//      必须连 WebSocket 端口（常见 8083 / 9001），地址以 ws:// 或 wss:// 开头。

import mqtt from 'mqtt'

// 建立连接。返回一个 mqtt 客户端，并自动订阅状态话题
export function connect(opts) {
  const client = mqtt.connect(opts.url, {
    username: opts.username || undefined,
    password: opts.password || undefined,
    // 浏览器端必须给随机 clientId，多人同时打开页面不会互相挤掉
    clientId: 'web-' + Math.random().toString(16).slice(2, 10),
    clean: true,
    connectTimeout: 8000,
    reconnectPeriod: 3000 // 断线自动重连
  })

  client.on('connect', () => {
    opts.onState && opts.onState('connected')
    // 订阅要收的话题（状态话题 + 数据话题），硬件发消息时会触发 message 回调
    const list = (opts.topics && opts.topics.subscribe) || []
    list.forEach((t) => {
      client.subscribe(t, { qos: 1 }, (err) => {
        if (err) opts.onState && opts.onState('error', '订阅 ' + t + ' 失败：' + err.message)
      })
    })
  })

  client.on('reconnect', () => opts.onState && opts.onState('connecting'))
  client.on('offline', () => opts.onState && opts.onState('offline'))
  client.on('error', (e) => opts.onState && opts.onState('error', e.message))

  client.on('message', (topic, payload) => {
    // 所有收到的消息都交给上层处理（含状态话题）
    opts.onMessage && opts.onMessage(topic, payload.toString())
  })

  return client
}

// 往指令话题发一条消息，例如 {"device":"window","state":1}
// qos:1 = 至少送达一次，比 qos:0 可靠
export function publishCmd(client, topic, device, state) {
  return new Promise((resolve, reject) => {
    const msg = JSON.stringify({ device, state })
    client.publish(topic, msg, { qos: 1 }, (err) => {
      if (err) reject(new Error('指令发送失败：' + err.message))
      else resolve(msg)
    })
  })
}

// 等待连接真正建立（首次连接需要点时间）
export function waitConnected(client, ms = 8000) {
  if (client.connected) return Promise.resolve(true)
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      reject(new Error('连接 MQTT 服务器超时，请检查地址和 WebSocket 端口'))
    }, ms)
    client.once('connect', () => {
      clearTimeout(timer)
      resolve(true)
    })
    client.once('error', (e) => {
      clearTimeout(timer)
      reject(e)
    })
  })
}
