# ESP32 蓝牙收发判断与解读指南

> 配套文档：`蓝牙通信协议速查.md`（帧格式以它为准）。
> 目标：让 ESP32 按固定格式**发指令、收回执、判状态、读字段**。
> 通道：SPP 蓝牙名 `XLBT` → STM32 USART3，波特率 115200。

---

## 一、ESP32 侧整体职责（四件事）

```
① 定时发 $LINK! 心跳  →  保住 bt_linked（断了收不到任何回执）
        ↓
② 停车时发指令 $XXX!  →  路径下发 / 启动 / 节点交互 / 终点决策
        ↓
③ 收 STM32 上行帧      →  先按前缀过滤总线帧，再按类型解析
        ↓
④ 用回执驱动状态机     →  ACK 判成败、ARRIVED 触发节点操作、PATH_DONE 收尾
```

**铁律**：行驶中 ESP32 只收不发；所有指令都在停车点发（节点/终点/路径准备阶段）。

---

## 二、发送规范（ESP32 → STM32）

### 2.1 帧格式要求

| 规则 | 说明 |
|---|---|
| 帧结构 | `$指令!`，**必须 `$` 开头、`!` 结尾**，中间无空格 |
| 结尾 | 建议追加 `\r\n`（STM32 以 `!` 为结束判据，`\r\n` 无妨） |
| 时机 | **只在停车时发**：运动中 STM32 的 USART3 中断会被 `prad_polling` 门控吃掉 |
| 前置条件 | 发指令前确认心跳在线（见 3.1）；停车后先补一帧 `$LINK!` 再发更稳 |
| 节奏 | 一条指令发完等回执，不要连发堆帧（STM32 单帧缓冲，上一帧没解析完会丢新字节） |

### 2.2 10 条指令与期待回执

| 指令 | 作用 | 期待回执（蓝牙收到） | 判定成功依据 |
|---|---|---|---|
| `$P,<m>,<d>,<w>!` | 追加一段路径 | `PATH|add#N …` + `ACK,P,OK` | **看 `PATH|add#N`**（ACK 恒 OK 不可信） |
| `$PL!` | 列出整表 | 逐段 `PATH|#N …` / `PATH|empty` + `ACK,PL,OK` | 数段数、核对参数 |
| `$PC!` | 清空+急停 | `PATH|cleared` + `ACK,PC,OK` | 收到 cleared |
| `$PS!` | 启动行驶 | `PATH|start N steps` + `ACK,PS,OK` | **看 `PATH|start`**（ACK 恒 OK） |
| `$PG!` | 节点续跑 | `GO` + `ACK,PG,OK` | 收到 `GO` |
| `$PX!` | 中止/待机 | `PATH|aborted` + `ACK,PX,OK` | 收到 aborted |
| `$AVA!` | 开避障 | `AV|on off:…` + `ACK,AVA,OK/FAIL` | ACK=OK（会真 FAIL） |
| `$AVX!` | 关避障 | `AV|off` + `ACK,AVX,OK/FAIL` | ACK=OK（会真 FAIL） |
| `$AVD!` | 查避障状态 | `AV|st:…` + `ACK,AVD,OK` | 收到 st 帧 |
| `$LINK!` | 心跳 | **无回执**（不回 ACK 避免刷屏） | 靠 XCOM 的 `BT: connected`（ESP32 看不到），本地计时即可 |

**参数明细**：
- `m`：1前 2后 3左平移 4右平移 5左转 6右转
- `d`：距离 mm（转向段为角度 °）
- `w`：1=到该点停车等待，`0`=不等待直接过

---

## 三、接收规范（STM32 → ESP32）

### 3.1 第一步：先按前缀过滤（必做）

USART3 是共享总线，电机回包也会漏到蓝牙。收到任意字符串先分流：

| 前缀 | 判断 | 处理 |
|---|---|---|
| `ACK,` | 回执 | 解析 tag/ok |
| `PATH|` | 路径文本 | 解析子类型 |
| `START,` | 段启动 | 解析段号/模式 |
| `ARRIVED,` | 到节点 | 解析段号/里程 → 触发节点操作 |
| `WAIT_GO` | 等待放行 | 置状态=节点等待 |
| `GO` | 放行确认 | 置状态=行驶中 |
| `PATH_DONE,` | 终点 | 解析总里程 → 收尾决策 |
| `AV|` | 避障事件 | 按子类型显示/记录 |
| `ODO|` | 里程遥测 | 解析四轮/进度/模式（5Hz） |
| `{#` / `#` | **电机总线回包** | **直接丢弃**（如 `{#006P0064!}`） |
| `BT:` | XCOM 调试帧 | 不会出现，忽略 |

### 3.2 第二步：ACK 回执解读

```
格式：ACK,<tag>,<OK|FAIL>\r\n
```

判断逻辑：
1. `tag` 对应你刚发的指令（P/PC/PL/PS/PG/PX/AVA/AVX/AVD）
2. `OK` = 收到；`FAIL` = 失败
3. ⚠️ **P / PS / PG 的 ACK 恒为 OK**：即使 `$P` 参数错、 `$PS` 空表/忙、`$PG` 不在等待态，ACK 仍是 OK。**真正成败看同批 `PATH|` 文本帧**：
   - `$P` 失败 → 收到的是 `PATH|ERR:fmt/arg/full`，没有 `PATH|add#N`
   - `$PS` 失败 → `PATH|ERR:empty` 或 `PATH|ERR:busy`
   - `$PG` 失败 → `PATH|ERR:not waiting`，没有 `GO`
4. `AVA/AVX` 的 FAIL 是真 FAIL（避障忙），此时会收到 `AV|ERR:busy`

### 3.3 第三步：各帧字段提取

**ARRIVED（到节点）**
```
ARRIVED,<段号>,<累计里程>mm,<wait>[,ang~<角度>deg | real~<距离>mm]
例：ARRIVED,0,302mm,1      → 段0 到了，累计302mm，需等待放行
```
- 切 `,`：`f[0]=段号`（从0起，即"第几个节点"）、`f[1]=里程mm`、`f[2]=wait`
- `f[2]=1` 时紧接着会收到 `WAIT_GO` → ESP32 执行自己的节点操作 → 完成后发 `$PG!`
- 可选第4字段：`ang~`=转向估算角度，`real~`=横移实际距离（做显示用，不影响流程）

**ODO（行驶中遥测，5Hz）**
```
ODO|FL:<a>mm FR:<b>mm RL:<c>mm RR:<d>mm|path:<p>mm|net:<n>mm|m:<mode>
例：ODO|FL:120mm FR:118mm RL:120mm RR:119mm|path:119mm|net:118mm|m:1
```
- 按 `|` 拆三段 → 第一段再按空格拆四轮；第二段 path/net；第三段 m
- `m` 映射操作提示：`0`停车 `1`前进 `2`后退 `3`左平移 `4`右平移 `5`左转 `6`右转
- 这是行驶中唯一持续上行的数据，用于显示"已行驶路程 + 当前操作"

**START / PATH_DONE**
```
START,<段号>,m:<mode>,d:<距离>mm,goal:<目标>mm[,NOCOMP]   （转向段为 ang:<角>deg）
PATH_DONE,<总里程>mm
```
- `START` 表示STM32 开始跑某段，ESP32 此时**保持静默**
- `PATH_DONE` 表示整条路径完成 → ESP32 做终点决策

**AV|避障事件（全部双发）**

| 帧 | 含义 | ESP32 动作建议 |
|---|---|---|
| `AV|HIT d:…cm off:…mm` | 遇障急停 | 记录障碍距离与横移偏移 |
| `AV|scan B turn:…` / `AV|scan A` | 扫描 A/B 侧 | 显示避障进行中 |
| `AV|B d:…cm …` / `AV|A d:…cm` | 两侧测距 | 记录 |
| `AV|shift done off:…mm resume seg:N` | 横移完成恢复第 N 段 | 更新状态 |
| `AV|homing off:…mm dir:…` / `AV|home done` | 节点归位 | 收到 home done 后才会来 ARRIVED |
| `AV|on off:…` / `AV|off` / `AV|st:…` | 开关/查询 | 更新避障 UI |
| `AV|ERR:busy` | 避障忙 | 提示操作失败 |

---

## 四、状态机（ESP32 侧主流程）

```
        ┌─────────────────────────────────────────────┐
        ↓                                             │
[IDLE 待机] ──发 $P×N──> [LOAD 录入]
                              │ 收 PATH|add#N + $PL! 核对
                              ↓
                        [READY 就绪] ──发 $PS!──> [RUN 行驶]
                                                    │
                    ┌───────────────────────────────┤
                    │ 收 ODO（静默，仅显示）          │
                    │ 收 AV|HIT（记录障碍）           │
                    │ 收 ARRIVED+WAIT_GO              │
                    ↓                                 │
              [NODE_WAIT 节点等待]                     │
                    │ ESP32 执行自己的操作（不发任何指令）│
                    │ 完成 → 发 $PG! 续跑             │
                    │ 或发 $PX! 放弃后续→回 IDLE       │
                    └──────────────→ 回 [RUN] ────────┘
                                                    │ 收 PATH_DONE
                                                    ↓
                                          [DONE 终点]
                                    新路径: $PC!+$P+$PS! → 回 LOAD
                                    待机: 不发指令 → 回 IDLE
```

### 各状态收发检查表

| 状态 | ESP32 发 | ESP32 收（期待） | 禁止 |
|---|---|---|---|
| IDLE | `$LINK!` | — | — |
| LOAD | `$P,…!` ×N、`$PL!` | `PATH|add#N`、`PATH|#N…`、`ACK,P/PL,OK` | 别发 `$PS!` |
| READY | `$PS!` | `PATH|start N steps`、`ACK,PS,OK` | 发完 `$PS!` 前保持静默 |
| RUN | 仅 `$LINK!` | `START,`、`ODO|`、`AV|`、`ARRIVED,`、`WAIT_GO` | **不发任何控制指令** |
| NODE_WAIT | `$PG!` 或 `$PX!`（操作完成后） | `GO` / `PATH|aborted` | 操作未完别发 |
| DONE | `$PC!`+`$P…`+`$PS!` 或 不发 | `PATH_DONE,…` | — |

---

## 五、三个必守的坑

1. **心跳不能停**：`$LINK!` 建议 500ms~1s 独立定时发。超过 3s 未收到 → STM32 `bt_linked=0` → 所有回执静默丢弃（指令仍能进但收不到任何回应）。心跳和主流程分开跑。
2. **运动中被吃**：STM32 运动时 USART3 中断被 `prad_polling` 门控，指令直接丢。所有控制指令必须在停车点发——好在你的方案握手点都是停车时刻。
3. **`$PX!` 会清状态**：节点处发 `$PX!` 待机后，`path_idx` 归零且避障开关被关——之后想续跑只能 `$PS!` 从头跑完整条路径，且要重新发 `$AVA!` 开避障。`$PC!` 同理。

---

## 六、最小接收处理伪代码

```cpp
// 每收到一帧完整字符串 s（去掉 \r\n）:
void onFrame(String s) {
  if (s.startsWith("{#") || s.startsWith("#")) return;   // 电机总线帧，丢弃
  if (s.startsWith("ACK,"))     handleAck(s);
  else if (s.startsWith("PATH|")) handlePath(s);
  else if (s.startsWith("START,"))  onSegStart(s);
  else if (s.startsWith("ARRIVED,")) onNodeArrived(s);
  else if (s == "WAIT_GO")      state = NODE_WAIT;        // 触发节点操作
  else if (s == "GO")           state = RUN;
  else if (s.startsWith("PATH_DONE,")) onPathDone(s);
  else if (s.startsWith("AV|")) handleAV(s);
  else if (s.startsWith("ODO|")) handleODO(s);            // 显示路程/操作
}

void handleAck(String s) {
  // 解析 ACK,<tag>,<OK|FAIL>
  // P/PS/PG 的 OK 不可信，以 PATH| 文本帧为准
  // AVA/AVX 的 FAIL 有效
}

void onNodeArrived(String s) {
  // 提取段号 → 知道是第几个节点
  // 执行 ESP32 自己的节点操作（此间不发任何指令）
  // 操作完成 → 发 "$PG!" 续跑 / "$PX!" 待机
}

void onPathDone(String s) {
  // 提总里程
  // 新路径 → 发 "$PC!" + "$P..." + "$PS!"
  // 待机   → 不发指令
}
```

**发送侧骨架**：
```cpp
// 独立定时（500ms）: BTSerial.print("$LINK!\r\n");
// 状态机按第四节检查表发指令，一条一条发，等回执再推进
```
