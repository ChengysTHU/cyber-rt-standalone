# cyber_monitor 性能分析

> 结论先行：主循环是"全屏重绘 + 按选中通道消息率决定刷新频率"，高消息率或
> 大量通道时 CPU 开销大；且拓扑数据在 DDS 订阅线程上修改、渲染线程无锁读取，
> 存在数据竞争。改造方向：增量渲染 + 固定刷新率 + 拓扑快照线程安全。

> **实施状态（2026-08）：** 已落地 #1（拓扑 map 加递归锁，消除 DDS 线程与渲染
> 线程的数据竞争）、#2（拓扑视图固定 20Hz；打开通道细节时按该通道帧率驱动，
> 上限 200Hz）、#3 的增量刷新（去掉每帧 erase/clear，改 wnoutrefresh+doupdate，
> 行尾 clrtoeol 清理）、#4（热路径 ostringstream 换 snprintf）、#6（--help
> 在 ncurses 初始化前退出）。"打开细节时暂停监听其他 topic"未做：monitor 本就
> 只采样打开的通道，拓扑事件代价极低，暂停只会引入返回时数据过期的问题。

## 1. 渲染主循环（screen.cc）

`Screen::Run`（screen.cc:225 起）：

```cpp
nodelay(stdscr, true);              // getch 非阻塞，忙轮询键盘
do {
  int ch = getch();
  ...SwitchState(ch);
  (this->*showFuncs[...])(ch);      // 渲染当前对象
  double fr = current_render_obj_->frame_ratio();
  if (fr < MinHalfFrameRatio) fr = MinHalfFrameRatio;   // 12.5
  int period = (int)(1000.0 / fr) >> 1;                 // 刷新周期
  sleep_for(period ms);
} while (canRun_);
```

### 1.1 刷新频率由"选中通道的消息率"决定

- 默认 `MinHalfFrameRatio = 12.5`（screen.cc:36），拓扑视图帧率不足时按
  25Hz 刷新（period=40ms）；
- 打开一个高消息率通道后，`frame_ratio()`（general_channel_message.cc:88）
  返回该通道实时消息率，刷新周期变成 `1000/fr/2`：**100Hz 通道 → 每 5ms 全屏
  重绘一次（200Hz）**。帧率越高刷得越快，形成正反馈的 CPU 消耗。

### 1.2 每帧全量重绘

- `Screen::ShowRenderMessage`（screen.cc:250）`erase()` 整屏；
- `GeneralChannelMessage::Render`（general_channel_message.cc:141）内部再
  `clear()`；
- `CyberTopologyMessage::Render`（cyber_topology_message.cc:211）逐行用
  `std::ostringstream` 拼字符串再 `AddStr`；
- 最后 `refresh()`（screen.cc:258）把整屏内容推给终端。

大量通道（拓扑视图几百行）或长 debug 字符串时，每帧的字符串构造 + ncurses
全量刷新是主要开销。

## 2. 数据面

### 2.1 拓扑：事件驱动（好），但有数据竞争（坏）

- main.cc:105-116 订阅 `ChannelManager::AddChangeListener` 并在启动时快照
  writers/readers——拓扑更新是事件驱动，方向正确；
- 但回调在 **DDS 订阅线程** 上执行 `CyberTopologyMessage::TopologyChanged`
  （cyber_topology_message.cc:104 直接改 `all_channels_map_`），而渲染线程
  每帧遍历同一 map（:229），**无任何锁**——拓扑抖动时是未定义行为，可能
  崩溃或读到半更新状态。
- `all_channels_map_` 用裸指针 + 手工 delete（dtor、CloseChannel 路径），
  事件与渲染并发时还有 double-free/UAF 风险。

### 2.2 消息采样：只采选中通道（好）

- 只有按空格打开通道时才 `CreateReader<RawMessage>`（general_channel_message.cc:132），
  不打开就不采样——这一点是合理的；
- 回调 `UpdateRawMessage` 只保存最新一条消息的 shared_ptr，渲染时复制指针，
  不会积压（general_channel_message.h:145-163）。

### 2.3 每帧字符串构造

拓扑行、通道信息行、debug 字符串全用 `std::ostringstream` + `str()`，每帧
每行分配。`frame_ratio()` 每帧还要 `Time::MonoTime()`。

## 3. 改进方案（按收益排序）

| # | 方案 | 预期收益 | 工作量 | 备注 |
|---|---|---|---|---|
| 1 | **拓扑快照线程安全**：`all_channels_map_` 换成 `shared_ptr<const map>` 原子交换，或加读写锁 | 高（正确性，防崩溃） | 小 | 当前是 UB，优先修 |
| 2 | **固定刷新率**（如 10-20Hz 可配），消息率只用于展示不驱动刷新周期 | 高（高消息率下 CPU 骤降） | 小 | 去掉 `1000/fr/2` |
| 3 | **增量渲染**：维护帧模型，只重绘变化行（dirty line），用 `wnoutrefresh`+`doupdate` 而非全量 `erase`+`refresh` | 高 | 中 | 大量通道收益最大 |
| 4 | 字符串输出用复用 buffer/`snprintf` 直写，去掉逐行 ostringstream | 中 | 小 | |
| 5 | 关闭通道/切换时复用 Node 与 Reader（当前每次 open 新建 Node，discovery 抖动） | 中 | 小-中 | 也避免同名 Node 冲突 |
| 6 | `-h/--help` 在 ncurses 初始化前打印退出（当前无 TTY 时卡住） | 低（健壮性） | 小 | |

## 4. 推荐架构（若做改造）

```
事件线程:  ChangeMsg ─► 拓扑快照（shared_ptr<const map> 原子交换）
渲染线程:  固定周期（如 50ms）
           ├─ 取快照
           ├─ 与上帧 diff，仅刷新变化行
           └─ wnoutrefresh/doupdate
```

消息率/字节数等统计放在通道对象里以原子计数器维护，渲染只读计数器，不反向
驱动刷新周期。

## 5. 验证方式

- 构造 N 个合成通道（几十~几百），`perf stat` 跑 30s 对比 CPU；
- 打开高消息率通道（1kHz）观察 CPU 与按键响应延迟；
- 拓扑频繁 join/leave 时跑 5 分钟，确认无崩溃（当前有竞争风险）；
- 非 TTY 下 `cyber_monitor -h` 应正常退出（当前会挂住）。
