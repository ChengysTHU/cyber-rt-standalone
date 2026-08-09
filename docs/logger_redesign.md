# CyberRT Logger 去 glog 三阶段实施文档

> 状态：**草稿，未提交**。按约定先输出完整方案，暂不实施；执行前用户另有安排。
>
> 本文档把“方案 A（Sink 重定向）”与“方案 B（彻底去 glog）”合并为一条实施路线：
> 方案 A 的 `LogSink` 公开接口作为方案 B 阶段 2 的内部接缝，两套方案下**用户侧 API 与用户代码一致**。

## 1. 背景与目标

当前日志链路完全绑定 glog：

```
AINFO/AWARN/AERROR/AFATAL/ADEBUG   (cyber/common/log.h)
        │ 直接展开为 google::LogMessage(...).stream()
        ▼
glog（级别、行头格式化、flag、CHECK/VLOG/EVERY_N 语义）
        ▼
google::base::Logger（实际安装 AsyncLogger，双缓冲异步线程）
        ▼
FlushBuffer() 按 [module] 前缀拆模块
        ▼
LogFileObject 文件（FLAGS_log_dir 等控制）
```

目标：

1. **外部用户可重定向日志**：提供与 glog 无关的 `LogSink` 接口，运行时不必依赖 glog 的文件与配置；
2. **最终构建期不依赖 glog**：CMake 移除 glog 的 find_package 与链接；
3. **全程行为等价**：除显式声明的差异外，任何中间状态与当前 glog 版的可观察行为逐字一致。

## 2. 总原则（必须遵守）

1. **中间状态不破坏现有行为**：阶段 1/2 结束时，同一批日志场景新旧输出 `diff` 为空；
2. **逐项替换、逐项对拍**：每替换一个 glog 语义（EVERY_N、VLOG、IF、FATAL、CHECK、格式化头），立即跑该语义的针对性用例 + 全量回归；
3. **glog 直到阶段 3 才摘链接**：阶段 1/2 期间 glog 始终在场，承担尚未被替换的语义；
4. **宏名不变**：`AINFO/AWARN/AERROR/AFATAL/ADEBUG`、`AINFO_IF`、`AINFO_EVERY`、`ACHECK` 全部保留原名，**96 个调用点零改动**；
5. **每阶段一个提交**：任何阶段失败可单独回退（glog 保留在构建中，直到阶段 3 成功）。

## 3. 现状盘点

| 触点 | 数量 | 位置 |
|---|---|---|
| 使用 A* 宏的文件 | 96 | 散布 `cyber/` |
| 直接 `#include <glog>` | 7 个文件 | `cyber/common/log.h`、`cyber/logger/{logger,async_logger,log_file_object,logger_util}.{h,cc}` |
| `CHECK_NOTNULL` | 2 | `cyber/common/file.h:266`、`cyber/logger/logger_util.h:77` |
| `CHECK_EQ` | 1 | `cyber/logger/async_logger.cc:42` |
| `ACHECK`（间接依赖 glog CHECK） | 25 | 散布 |
| `AINFO_EVERY/AWARN_EVERY/AERROR_EVERY`（依赖 `LOG_EVERY_N`） | 6 | 散布 |
| glog flag 引用 | 15 | `FLAGS_log_dir`×4、`FLAGS_log_link`×3、`FLAGS_minloglevel`×2、`FLAGS_max_log_size`×2、`FLAGS_logbufsecs`×2、`FLAGS_stop_logging_if_full_disk`×1、`FLAGS_logfile_mode`×1，全在 logger 子系统与 `init.cc` |
| glog 类型引用 | — | `google::base::Logger`、`google::LogSeverity`、`google::NUM_SEVERITIES`、`google::LogMessage`、`google::LogMessageVoidify`、`google::InitGoogleLogging`、`google::SetLogDestination`、`google::base::SetLogger/GetLogger` |

涉及文件：`cyber/common/log.h`、`cyber/init.cc`、`cyber/cyber.h`、
`cyber/logger/{logger,async_logger,log_file_object,logger_util}.{h,cc}`、
`cyber/common/file.h`（1 行）、根 `CMakeLists.txt`。

## 4. 目标架构（完成后）

```
A* 宏（cyber/common/log.h，宏名不变）
        │
        ▼
自研 LogMessage（cyber/logger/log_message.{h,cc}：级别/流式/IF/EVERY_N/VLOG/CHECK/FATAL）
        │
        ▼
LoggerBackend / LogSink（公开接口，cyber/logger/log_sink.{h,cc}）
        ├─ 默认 FileSink：自研 LogFileObject（文件滚动/软链/权限/磁盘满保护）
        └─ 用户自定义 LogSink（SetLogSink 安装；SetFileLogEnabled(false) 时独占）
```

- 配置：`FLAGS_*` 迁移到自有 gflags flag 或 `cyber.pb.conf`；
- 构建：无 glog。

## 5. 阶段 1：宏层自研

### 5.1 目标

`cyber/common/log.h` 不再 include glog；A* 宏全部改走自研 `LogMessage`；96 个调用点零改动；输出路径在阶段 1 期间仍由 glog 承担（保证行为等价）。

### 5.2 新增/修改文件

- 新增 `cyber/logger/log_message.h` / `log_message.cc`：`LogLevel`、`LogMessage`（流式）、`LogMessageVoidify` 等价物、EVERY_N 计数器、VLOG 阈值、CHECK 族；
- 修改 `cyber/common/log.h`：宏定义切换，去掉 glog include。

### 5.3 子步骤 1a：委托 glog（行为零差异）

`LogMessage` 内部**仍构造 `google::LogMessage`**，只是把“宏展开直接调 glog”收敛为“宏展开调 `LogMessage`，`LogMessage` 调 glog”。

- 验收：全量回归 + 日志输出与现状 `diff` 为空（该步理论上是纯搬移）。

### 5.4 子步骤 1b：逐项自研（每项独立提交、独立对拍）

1. **EVERY_N**：自研计数（key = `file:line:severity`，命中“第 1、N+1、2N+1… 次”），线程安全；命中后仍构造 `google::LogMessage`；
2. **VLOG / ADEBUG**：自研 `g_vlog_level` 阈值判断（ADEBUG 等价 `VLOG(4)`），过渡期与 `FLAGS_v` 行为一致；
3. **IF 短路**：`AINFO_IF(cond) << x` 在 `cond` 为假时整体为 `(void)0`，**流参数不求值**（Voidify 语义）；
4. **FATAL**：先复刻现状（glog FATAL：写日志 → flush 缓冲 → abort）再替换为自研析构流程；
5. **CHECK 族**：`CHECK/CHECK_EQ/CHECK_NOTNULL` 失败时格式化（表达式、文件、行）后 `abort()`；`ACHECK` 随之可用；
6. **格式化自研（1b 最后一步，风险最高）**：复刻 glog 行头（`IWEF` + 时间戳 + pid + `file:line]`）字节级一致；绕过 `google::LogMessage`，直接调 `google::base::GetLogger(severity)->Write(force_flush, ts, buf, len)`——下游（AsyncLogger → 文件）路径不变，输出逐字一致；`force_flush` 按 `--logbuflevel` 语义复刻。

### 5.5 阶段 1 验收

- `cyber/common/log.h` 无 glog include；
- 同一批日志（INFO/WARN/ERROR/DEBUG、IF、EVERY_N、FATAL、CHECK）新旧输出 `diff` 为空；
- FATAL 退出码、flush 顺序一致（栈打印差异见第 7.3 节）。

## 6. 阶段 2：logger 子系统重写

### 6.1 目标

输出后端完全自研：`AsyncLogger`/`LogFileObject` 不再继承 glog 类型；文件行为与现在一致；同时落地公开 `LogSink` 重定向 API。**glog 仍链接**（宏层若还有零星引用，或 CHECK 兜底）。

两个新增设计原则（用户 2026-08-09 确认）：

1. **行头可配**：自研行头不是写死的 glog 格式，而是可配置格式模板；默认模板对齐现有 glog 输出；
2. **后端插件化**：`LogSink` 是唯一接缝，glog 版 logger 实现、spdlog 版实现均为独立可选子库（阶段 3 落地，阶段 2 起按此边界设计）。
3. **registry 本体无锁**：`LogSinkRegistry` 热路径（Write/Flush）不加锁，多线程稳定性由各 sink 实现自行保证（AsyncLogger 双缓冲、LogFileObject 文件锁）；sink 指针用原子操作交换，settings/行头格式视为启动期配置（须在日志开始前设置或由调用方同步）。

### 6.2 修改文件

- 新增 `cyber/logger/log_sink.{h,cc}`：公开 API；
- `cyber/logger/async_logger.{h,cc}`：基类由 `google::base::Logger` 换成 `LogSink`；双缓冲保留；`FlushBuffer()` 回调 sink；级别映射增加未知字符兜底（现状 `log_level_map.at()` 未命中会抛异常，顺手修掉）；
- `cyber/logger/log_file_object.{h,cc}`：`google::LogSeverity`/`NUM_SEVERITIES` → `LogLevel`；文件滚动（`max_log_size`）、磁盘满保护（`stop_logging_if_full_disk`）、软链（`log_link`）、权限（`logfile_mode`）自行实现或复用现有逻辑去 glog 化；
- `cyber/logger/logger.{h,cc}`：同步 `Logger` 同样重构（或确认无活动引用后删除）；
- `cyber/logger/logger_util.{h,cc}`：去 glog 类型；
- `cyber/init.cc`：`LoggingInit()` 替代 `google::InitGoogleLogging`/`SetLogDestination`/`base::SetLogger`；默认安装文件 sink；15 处 `FLAGS_*` 迁移；
- `cyber/cyber.h`：转发 include `cyber/logger/log_sink.h`。

### 6.3 公开 API（方案 A 的接口，在此落地）

```cpp
namespace apollo { namespace cyber { namespace logger {

enum class LogLevel { DEBUG, INFO, WARN, ERROR, FATAL };

class LogSink {
 public:
  virtual ~LogSink() = default;
  // 每条 CyberRT 日志（含 [module] 前缀）回调，携带完整元数据
  // （level/timestamp/usec/tid/file/line/message）；日志产生线程上调用。
  virtual void WriteRecord(const LogRecord& record) = 0;
  virtual void Flush() {}
};

std::shared_ptr<LogSink> SetLogSink(std::shared_ptr<LogSink> sink);
void SetFileLogEnabled(bool enabled);
bool FileLogEnabled();

// 行头格式模板（仅作用于默认文件后端；自定义 LogSink 自行决定格式）
void SetLogLineFormat(const std::string& format);
const std::string& GetLogLineFormat();

}}}
```

另提供内置 `ConsoleLogSink` / `NullLogSink`；分发顺序为**先自定义 sink、后默认后端**，
保证任何后端（含 glog 后端在 FATAL 时内部 abort）都不会吞掉自定义 sink 的记录。
（阶段 3 将回调收敛为唯一的 `WriteRecord(const LogRecord&)`，不再保留仅内容的 `Write`。）

#### 行头格式模板

默认值：`%L%Y%m%d %H:%M:%S.%f %t %F:%n] `，输出与 glog 逐字节一致
（例如 `I20260809 19:49:50.030639 68923 global_data.cc:198] `）。

| Token | 含义 | 宽度/格式 |
|---|---|---|
| `%L` | 级别字符（DEBUG/INFO→`I`，WARN→`W`，ERROR→`E`，FATAL→`F`） | 1 |
| `%Y` | 年 | 4，左补 0 |
| `%m` | 月 | 2，左补 0 |
| `%d` | 日 | 2，左补 0 |
| `%H` | 时（24h） | 2，左补 0 |
| `%M` | 分 | 2，左补 0 |
| `%S` | 秒 | 2，左补 0 |
| `%f` | 微秒 | 6，左补 0 |
| `%t` | 线程 ID | 右对齐 5，空格填充（对齐 glog） |
| `%F` | 文件基名（去目录） | 原样 |
| `%n` | 行号 | 十进制 |
| `%%` | 字面 `%` | 1 |

未知 token 按字面保留（`%` 与后一字符原样输出），格式字符串任意，可自由增删
字段与分隔符。

#### 后端插件化边界（阶段 3 落地，阶段 2 起遵守）

```
LogMessage（采集 level/ts/usec/tid/file/line/content）
        │
        ▼
LogSinkRegistry（核心，始终编译进 libcyber）
        ├─ 默认后端 glog：路由 google::LogMessage，保持历史行为（默认选中）
        └─ 可选后端：builtin（AsyncLogger + LogFileObject）、spdlog（显式选择）
```

- 核心（`log_message.{h,cc}`、`log_sink.{h,cc}`）只依赖 `LogSink` 接口与行头
  模板工具，不依赖任何后端实现；
- 每个后端一个子库、一个 `CMakeLists.txt`；选择逻辑集中在
  `cmake/CyberRTLoggerBackend.cmake`（与 DDS 后端同构）：
  `CYBERRT_LOGGER_BACKEND=glog|builtin|spdlog`，默认 `glog`（不传参数时
  自动选中并编译 glog 后端）；显式选 `builtin` 时整个构建不出现 glog 依赖；
- `spdlog` 后端为新增实现，同样实现 `LogSink`；`find_package(spdlog)` 只在
  选中时执行。

### 6.4 文件行为对齐清单

- 文件名：`<module>.log.INFO.<ts>`（`FLAGS_log_dir` 迁移后同名同目录）；
- 滚动：`max_log_size` 阈值与切分行为一致；
- 软链：`log_link` 语义一致；
- 权限：`logfile_mode` 一致；
- flush：WARNING+ 强制 flush 与 `logbufsecs` 语义一致；
- 磁盘满保护：`stop_logging_if_full_disk` 一致。

注意：glog 自带的 `<program>.INFO` 目的地文件（旧链路中
`google::SetLogDestination(INFO,...)` 未禁用时产生）在阶段 2 起不再生成，
这是有意差异（见 7.3）。

### 6.5 阶段 2 验收

- 文件输出（名称/内容/滚动/权限）与现状 `diff` 为空；
- `SetLogSink` 重定向生效（含级别与模块前缀）；`SetFileLogEnabled(false)` 后不产生任何模块文件；
- 全量回归（示例 + 三后端单进程/跨进程）。

## 7. 阶段 3：摘 glog 链接

### 7.1 修改文件

- 根 `CMakeLists.txt`：移除 `find_package(glog REQUIRED)` 与 `glog::glog` 链接；
- 删除 7 个文件的 glog include（此时应已无引用，删不掉的即是遗漏）。

### 7.2 对拍与回归

- 同一批日志场景新旧输出 `diff` 为空；
- FATAL 退出码与 flush 顺序一致；
- 链接检查（`nm -u` 无 glog 符号）；
- 三后端构建 + 单进程 + 跨进程全量重跑。

### 7.3 已知差异清单（唯一允许的有意差异）

| 差异 | 处理 |
|---|---|
| FATAL 调用栈打印 | glog 失败处理器会打栈；自研默认不做，或用 `backtrace()` 复刻。若不做，必须写入 README 已知限制 |
| glog 自带 `<program>.INFO` 目的地文件 | 阶段 2 起不再生成；CyberRT 模块文件（`<module>.log.INFO.<ts>`）内容不变，为有意差异 |
| FATAL 的 stderr 输出 | 自研在 abort 前把该行完整输出到 stderr；glog 额外附 `*** Check failure stack trace: ***` 栈，按第一行差异处理 |
| （其余） | 必须为 0 |

## 8. 总验收

1. 阶段 1/2 结束：新旧日志 `diff` 为空；
2. 阶段 3 结束：除第 7.3 节声明项外 `diff` 为空；
3. 外部用户重定向示例（自定义 `LogSink` + `SetFileLogEnabled(false)`）工作正常；
4. 三后端构建/示例/跨进程回归全绿；
5. `cyber.h` 用户可见 `SetLogSink`。

## 9. 风险与回退

- 每阶段独立提交，回退 = 单独 revert 该阶段；
- glog 保留至阶段 3 成功，任何中间态可继续使用现有 glog 行为；
- 高风险点集中在 1b-6（行头格式化）与阶段 2 文件行为对齐，均以 `diff` 为闸门。

## 10. 执行安排

- 按 1a → 1b(1..6) → 2 → 3 执行，每步一个提交；
- 阶段 3 落地后端插件化：glog 为默认子库（不传参自动选择），builtin/spdlog 可选，
  `cmake/CyberRTLoggerBackend.cmake` 收口选择与依赖；
- **当前状态：阶段 1（`2b933a6`）、阶段 2（`19b5a39`）已提交；阶段 3（后端拆分 builtin/glog/spdlog、glog 为默认、`logger_conf` 配置接入）已提交；历史已整理，CycloneDDS `dds_take` 修复归入 dbf6c94（现 `96ab9f6`）。**
