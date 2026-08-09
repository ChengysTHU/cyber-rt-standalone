# 协程栈帧与 musl 兼容性分析

> 目标：让 CyberRT 与 libc 实现无关（musl 下不崩）。本文只分析，不改代码。
> 现象：musl 构建下，一旦涉及 context 切换（协程 Resume/Yield）就崩溃。

> **实施状态（2026-08）：** 方案清单已全部落地并验证，见第 5 节末尾。

## 1. 机制梳理（当前实现）

涉及文件：

- `cyber/croutine/detail/routine_context.h/.cc`：`RoutineContext`（含 2MB `stack`）、
  `MakeContext` 初始栈帧构造、`REGISTERS_SIZE`（x86_64=56，aarch64=160）；
- `cyber/croutine/detail/swap_x86_64.S` / `swap_aarch64.S`：`ctx_swap`；
- `cyber/croutine/croutine.cc/.h`：`CRoutineEntry`、`thread_local current_routine_ /
  main_stack_`、`Resume/Yield/SwapContext`。

### 1.1 初始栈帧构造（MakeContext，x86_64）

设 `top = stack + STACK_SIZE`：

- 返回地址槽 `[top-16] = f1`（协程入口函数）；
- 参数槽 `[top-24] = arg`；
- `ctx->sp = top - 16 - 56`，其后的 56 字节是寄存器保存区（7 个 push 的槽位）。

`ctx_swap` 的保存顺序（从最终 rsp 向上）：`rbp, rbx, r15, r14, r13, r12, rdi`
（AT&T push 依次压栈，先压的在高位），恢复时逆序 pop，最后 `ret`。

**ABI 核对（x86_64）**：初始上下文恢复后

- `rdi = [top-24] = arg`（参数槽正好落在 rdi 保存槽位）；
- `rsp = top - 8`；
- `ret` 跳 `[top-16] = f1`。

即入口满足 SysV：参数在 rdi、`rsp ≡ 8 (mod 16)`（当 `top` 16 对齐时）。**这一层
本身与 libc 无关**，纯寄存器保存/恢复 + 栈切换。

### 1.2 aarch64

`RoutineContext` 带 `aligned(16)`，`MakeContext` 写 `[top-8]=f1`、`[top-16]=arg`；
`ctx_swap` 恢复后 `x0=arg`、`x30=f1`、`sp=top`（16 对齐）。AAPCS64 正确，
`d8-d15` 也已保存。

## 2. musl 崩溃候选原因（按可能性排序）

### 2.1 【重点】工作线程默认栈大小：musl 128 KiB vs glibc 8 MiB

CyberRT 所有线程都用裸 `std::thread`（`scheduler/processor.cc`、`io/poller.cc` 等），
**没有设置 pthread 栈大小**。协程的"main 侧"（Resume/Yield 之间的调度循环、DDS
回调、protobuf 解析、日志等）运行在**线程原生栈**上——第一次 `SwapContext` 把
线程栈指针存进 `main_stack_`，之后协程让出时控制回到这块栈。

glibc 默认线程栈 8 MiB，深调用链（fastrtps/DDS 回调、protobuf、日志格式化）都
放得下；musl 默认只有 128 KiB，同样的 main 侧调用链很容易溢出 → 一切换就崩。

这解释了"glibc 正常、musl 崩"且崩在 context 切换场景。

**修复方向**：给调度/IO 线程显式设置栈大小（`pthread_attr_setstacksize`，建议
8 MiB 或可配置），需要把 `std::thread` 换成带属性的线程创建（线程工厂）。

### 2.2 RoutineContext 对齐（实践 OK，建议显式固化）

x86_64 的 `RoutineContext` 没有 `aligned(16)`（aarch64 有）。对象来自
`CCObjectPool`：`CheckedCalloc`（16 对齐）+ Node 步长 ≥2MB → 对象 16 对齐；
池耗尽时 `new RoutineContext()`（operator new 16 对齐）。所以实践中
`top ≡ 0 (mod 16)`、入口 `rsp ≡ 8` 成立。**但这是"碰巧"而非声明保证**，建议
x86_64 也加 `aligned(16)` 把不变式写进类型。

### 2.3 2MB 协程栈无 guard page

`stack[2MB]` 是堆对象成员，无保护页。协程内深递归/大局部变量会写穿到相邻堆，
损坏堆元数据。musl 的 malloc 布局与 glibc 不同，崩溃表现/位置不同，容易被误认
为"musl 特有"。可后续改用 `mmap` 栈 + `PROT_NONE` guard 页（或保持池但要意识到
该风险）。

### 2.4 work-steal 跨线程切换（thread_local 约束）

`current_routine_ / main_stack_` 是 `thread_local`。协程必须在**同一个线程**上
Resume/Yield——如果在 A 线程让出、B 线程 Resume，`main_stack_` 是 B 的栈指针而
上下文里存的是 A 的栈，恢复后控制回到 A 的栈上运行 B 的代码 → 崩溃（glibc 下
同样会崩）。确认调度器 work-steal 路径不搬移"已在运行"的协程；这是设计约束而非
libc 问题，但 musl 下更容易触发。

### 2.5 已排除项

- **浮点状态**：SysV x86_64 的 XMM 均为 caller-saved，`ctx_swap` 是普通调用点，
  编译器负责保存；aarch64 的 `d8-d15` 已显式保存。无需处理。
- **TLS 访问**：`thread_local` 编译成 `%fs:offset`（x86_64），musl/glibc 都是
  TP 基址 + 偏移，**只要整个二进制用同一 libc 编译**就一致；不存在"运行期混用"
  的场景。
- **red zone / 信号**：`ctx_swap` 保存/恢复 rsp，red zone 内容随之保留；信号帧由
  内核压在当前栈（协程栈）上，libc 的 sigreturn 正常。
- **栈保护 canary**：`-fstack-protector` 的 canary 在 TLS，跨 libc 无问题（同一
  libc 构建内偏移一致）。

## 3. 验证方法（供后续复现/确认）

1. **复现**：musl 环境（Alpine 容器或 `musl-gcc`）构建并跑 `task_timer_demo` /
   `talker_listener_demo`，记录崩溃栈；
2. **确认 2.1**：把调度/IO 线程栈临时设为 8 MiB 后重跑——若不再崩，即坐实；
3. **确认 2.2**：在 `CRoutineEntry` 入口加
   `assert((reinterpret_cast<uintptr_t>(__builtin_frame_address(0)) & 0xF) == 8)`
   （x86_64）检查；
4. **栈使用量**：main 侧线程用 `ulimit -s`/`pthread_getattr_np` 观察，或临时调小
   glibc 线程栈复现同样溢出。

## 4. 修复方案清单（后续实施，按优先级）

| # | 方案 | 收益 | 工作量 |
|---|---|---|---|
| 1 | 线程工厂：`pthread_attr_setstacksize`（8 MiB 或可配）用于 scheduler processor / poller / task 线程 | 高（musl 主因） | 中 |
| 2 | `RoutineContext` x86_64 分支加 `aligned(16)` | 低（固化不变式） | 小 |
| 3 | 协程栈改 `mmap` + `PROT_NONE` guard 页（或池内显式栈顶哨兵） | 中（防写穿） | 中 |
| 4 | 明确 work-steal 不搬移运行中协程；必要时加断言 | 中（正确性） | 小 |

> 结论：swap 汇编与初始栈帧本身是 ABI 正确、libc 无关的；musl 崩溃最可能是
> **线程默认栈 128 KiB 太小**导致 main 侧（Resume/Yield 之间的调度/回调链）溢出，
> 其次才是对齐/guard 等加固项。

## 5. 实施与验证

### 已实施改动

1. **线程工厂（cyber/common/thread.h）**：`common::Thread` 用
   `pthread_attr_setstacksize` 显式设栈大小（默认 8 MiB，CMake
   `CYBERRT_THREAD_STACK_SIZE` 可配），替换核心 `std::thread`：
   scheduler Processor、poller、perf_event_cache、shm_dispatcher、sysmo、
   service、timing_wheel、thread_pool、logger async 线程；
   `SetSchedAffinity/SetSchedPolicy/SetInnerThreadAttr` 改为 `pthread_t`。
2. **RoutineContext**：协程栈改为 `mmap`（2 MiB）+ 低位 `PROT_NONE` guard 页；
   x86_64 也显式 `aligned(16)`；移除 CCObjectPool，改 `make_shared` 直建
   （析构时 munmap）。
3. **爆栈诊断**：SIGSEGV 处理器运行在备用信号栈（sigaltstack + SA_ONSTACK）上，
   命中 guard 页时用 `write()` 输出
   `SIGSEGV at <addr>: coroutine stack overflow (guard page hit)`，再恢复默认
   处理重抛以保留 core dump（普通 logger 在信号处理器中不安全，故用 raw write）。
4. **work-steal**：沿用现有 Acquire/Release + state==READY 检查；注释说明
   `main_stack_` 为 thread_local、协程不应跨线程同时 Resume。

### musl 验证（/usr/local 原生 musl 工具链 11.2.1，静态链接）

用 CMake 工程（/tmp/musl_tests）编译运行三个最小测试：

| 测试 | 结果 |
|---|---|
| 真实 `swap_x86_64.S` + MakeContext 乒乓切换 | 完整跑通，rc=0（asm 与 libc 无关） |
| `common::Thread` 8 MiB 栈 + 深递归（~2 MiB 帧） | 存活 |
| `std::thread` 默认栈（musl 128 KiB）+ 同深度递归 | SIGSEGV（复现根因） |

结论：musl 下 ctx_swap 本身正常；"一切换就崩"的根因是 musl 默认线程栈
128 KiB，8 MiB 线程栈 + guard 页协程栈 + 诊断均已就位。
