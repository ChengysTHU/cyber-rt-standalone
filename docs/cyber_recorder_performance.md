# cyber_recorder 性能分析

> 结论先行：录制路径有明确的可优化空间（每消息两把锁 + 多次拷贝 + protobuf
> repeated 字段累积），高消息率下接收线程容易成为瓶颈导致丢消息；播放路径的
> 阻塞式 sleep 精度和 termios 依赖可以做健壮性改进。以下分析基于
> `cyber/tools/cyber_recorder/` 与 `cyber/record/` 当前实现。

> **实施状态（2026-08）：** 已落地 #1（接收/写盘解耦：有界队列 + 专用写线程，
> 队列满丢包计数、Stop 排空后关文件）、#5（进度降到 1s）、#6 的 termios 部分
> （isatty 守护，无 TTY 不再报错）。#2/#3（减少拷贝、chunk 复用）与 io_uring
> 写盘后端留作后续（写盘线程的 I/O 入口已可替换）。

## 1. 录制路径热路径

一条消息从 DDS 收到到落盘的调用链：

`Recorder::ReaderCallback`（receiver 线程，recorder.cc:270）
→ `RecordWriter::WriteMessage(channel, msg, time)`（模板，构造 `SingleMessage`）
→ `RecordWriter::WriteMessage(const SingleMessage&)`（record_writer.cc:128）
→ `RecordFileWriter::WriteMessage`（record_file_writer.cc:137，chunk 累积）

### 1.1 每消息两把锁

- `RecordWriter::WriteMessage`（record_writer.cc:129）：`std::lock_guard<std::mutex> lg(mutex_)`
  包住 `OnNewMessage` + 文件写入 + 分段判断。
- `RecordFileWriter::WriteChunk`（record_file_writer.cc:160）：内部再取
  `mutex_`。flush 线程在 `flush_mutex_` 上换 chunk，写盘时与接收线程的
  `mutex_` 竞争。

高消息率下，receiver 线程（读 DDS 数据的线程）被文件写锁阻塞，DDS 接收侧
队列堆积 → 丢消息。这是原版"录高频通道会丢"最可能的直接原因。

### 1.2 每消息多次拷贝/序列化

- `WriteMessage` 模板把消息塞进 `proto::SingleMessage`：RawMessage 是
  `content` 字符串整体拷贝；protobuf 消息是 `SerializeToString` 一次。
- `RecordFileWriter::WriteMessage` 再把 `SingleMessage` **整体拷贝**进
  `chunk_active_->add(message)`（protobuf repeated 字段，record_file_writer.cc:138）。
- flush 时 `WriteSection<ChunkBody>` 把整个 chunk 再序列化一次落盘。

即 RawMessage：DDS 负载 → SingleMessage.content → chunk 内消息 → 整 chunk
序列化，至少 3 次拷贝/序列化。

### 1.3 protobuf repeated 累积

chunk 是 `repeated SingleMessage`，逐条 `add()` 会造成 repeated 字段的连续
扩容/重排（尤其消息大小不均匀时）。flush 前整块序列化也是 O(chunk 大小)。

### 1.4 进度显示

`ShowProgress` 每 100ms 打一行（recorder.cc:288），每次构造 ostringstream 并
`\r` 输出；对性能影响小，但高频率下刷屏且浪费 CPU。

## 2. 播放路径

### 2.1 时序模型

`PlayTaskConsumer::ThreadFunc`（play_task_consumer.cc:74）：
- 空 buffer 时 5ms 轮询（`kWaitProduceSleepNanoSec`）；
- 用 `sleep_for` 分片等待到消息播放时间（`MIN_SLEEP_DURATION_NS`=200ms 分片，
  实际精度受 sleep 粒度限制，Linux 下约 1ms 量级）；
- 播放时间 = 记录绝对时间戳 - begin_time，除以 play_rate。

实测（334 条/8s 的 RawMessage 文件，2x 速率）：能完整播完，接收端 3s 窗口内
收到 158 条，与速率一致。功能可用，但：
- 依赖绝对时间戳与 begin_time 的差值，若录制文件 header begin_time 为 0
  （空录制或异常关闭），会退化成极长 sleep（曾观察到 Progress 卡 0.000）；
- sleep 粒度决定播放抖动，高频（>1kHz）回放时间不匀；
- 空 buffer 轮询 5ms 有一定空转。

### 2.2 termios 依赖

`Player::ThreadFunc_Term` 无条件 `tcsetattr`（player.cc:64/70），非 TTY 环境
（无终端跑脚本/CI）直接报错；交互控制（空格暂停等）应仅在 isatty 时启用。

## 3. 改进方案（按收益排序）

| # | 方案 | 预期收益 | 工作量 | 备注 |
|---|---|---|---|---|
| 1 | **接收与写盘解耦**：ReaderCallback 只往有界 SPSC/批量队列投递消息句柄，独立写盘线程按 chunk 批量落盘 | 高（消除每消息锁竞争，receiver 线程不再被文件 IO 阻塞） | 中 | 队列满时反压丢消息策略需显式定义 |
| 2 | **减少拷贝**：RawMessage 通道直接引用 payload（move/共享指针），protobuf 消息复用序列化 buffer | 中-高 | 小-中 | 可先做 RawMessage 特化 |
| 3 | **chunk 内存复用**：`ChunkBody` 复用（`Clear()` 而非新建）、`Reserve` 预分配、或改成扁平二进制 chunk（自研格式，反正不需要兼容旧版） | 中 | 小-中 | 与 #1 配合 |
| 4 | **可配置 chunk/flush 参数**：chunk_interval/chunk_raw_size 给出面向高频的默认值，避免 flush 过频 | 中 | 小 | 当前默认值偏保守 |
| 5 | 进度显示降到 1s 一次，用固定 buffer | 低 | 小 | |
| 6 | 播放：`isatty` 守护 termios；空 buffer 用条件变量而非轮询；播放定时改用单调时钟 + 更细粒度（如基于 `steady_clock` 的下次唤醒点） | 中（抖动/健壮性） | 小-中 | 解决无 TTY 回放 |
| 7 | 播放：begin_time 为 0 的防御（用文件 earliest/latest 兜底），避免"睡几十年" | 高（正确性） | 小 | 已在上游确认文件正常时无此问题，但空/异常文件仍会踩 |

## 4. 推荐架构（若做改造）

```
DDS receiver 线程 ──► 有界环形队列（消息句柄） ──► 写盘线程
                                                ├─ chunk 累积（复用 buffer）
                                                ├─ 到阈值批量写
                                                └─ 更新 header/index
```

关键点：队列里放 `shared_ptr<const RawMessage>` 或序列化好的字节块（move），
接收线程零锁；写盘线程独占文件路径，锁只保护队列头尾（或直接无锁环形队列）。
录制吞吐目标可以做到"接收线程永远不等文件 IO"。

## 5. 验证方式

- 高消息率合成 talker（如 1kHz/10kHz），对比 `record` 前后 `message_number` 与
  实际发送数，测丢包率；
- `perf stat` 录 30s，对比 CPU（user+sys）与上下文切换；
- 播放：接收端统计消息到达间隔的均值/抖动（stddev），对比 1x/2x/10x 速率；
- 非 TTY 下 `play` 应正常跑完（当前会报 tcsetattr 错误）。
