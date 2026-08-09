# CyberRT Standalone (CMake / C++17)

从 Apollo v11.0.0（`apollo/cyber`）提取的 CyberRT 中间件核心逻辑，
由 Bazel 构建改为 CMake 构建，C++17 标准，支持 Linux **x86_64 / aarch64**。

## 目录结构

```
cyberrt/
├── CMakeLists.txt                 # 根构建脚本
├── cyber/                         # CyberRT 核心源码（提取自 apollo/cyber）
│   ├── base common scheduler croutine task time timer
│   ├── transport node message service service_discovery
│   ├── data blocker component parameter record io logger
│   ├── event profiler statistics sysmo class_loader plugin_manager
│   ├── proto/                     # *.proto（构建时用 protoc 生成）
│   └── conf/                      # cyber.pb.conf 等运行配置
├── third_party/
│   ├── fastrtps/                  # Fast-RTPS 1.5.0 官方 prebuilt（库内集成）
│   │   ├── x86_64/{include,lib}
│   │   └── aarch64/{include,lib}  # 按需放入 aarch64 prebuilt
│   │   └── CMakeLists.txt         # 该后端的库引入（include/lib/RPATH/宏）
│   ├── fastdds2/                  # FastDDS 2.x（系统包）
│   │   └── CMakeLists.txt
│   ├── cyclonedds/                # CycloneDDS（系统包）
│   │   ├── CMakeLists.txt
│   │   └── underlay/              # IDL 源 + 旧版手工生成物（构建时自动生成）
│   └── var/bvar/bvar.h            # bvar no-op shim（统计模块，后续可换真实 bvar）
└── examples/                      # 验证示例
```

## 依赖

| 依赖 | 来源 | 用途 |
|---|---|---|
| protobuf (3.21+) + libprotoc | 系统包 | 消息定义/序列化、proto 生成 |
| glog / gflags | 系统包 | 日志、命令行参数 |
| nlohmann-json | 系统包 | 配置解析 |
| tinyxml2 | 系统包 | plugin_manager |
| uuid | 系统包 | 传输层身份生成 |
| asio | 系统包（header-only） | Fast-RTPS 头文件依赖 |
| **Fast-RTPS 1.5.0** | **库内 prebuilt 二进制** | 后端 A：RTPS 传输 + 服务发现 |
| **FastDDS 2.x** | 系统包（libfastrtps-dev） | 后端 B：同上（legacy API） |
| **CycloneDDS** | 系统包（`cyclonedds-dev` + `cyclonedds-tools`） | 后端 C：同上（C API） |
| bvar | 库内 no-op shim | 统计模块（真实 bvar 后续可接入） |

Ubuntu 安装通用系统依赖：

```bash
sudo apt-get install -y libprotobuf-dev protobuf-compiler libprotoc-dev \
  libgoogle-glog-dev libgflags-dev nlohmann-json3-dev libtinyxml2-dev \
  uuid-dev libasio-dev
```

Fast-RTPS 1.5.0 使用 Apollo 官方预编译包（校验和与
`apollo/docker/build/installers/install_fast-rtps.sh` 一致）：

- x86_64: `https://apollo-system.cdn.bcebos.com/archive/6.0/fast-rtps-1.5.0-1.prebuilt.x86_64.tar.gz`
  （sha256 `7f6cd1bee91f3c08149013b3d0d5ff46290fbed17b13a584fe8625d7553f603d`）
- aarch64: `.../fast-rtps-1.5.0-1.prebuilt.aarch64.tar.gz`
  （sha256 `4c02a60ab114dafecb6bfc9c54bb9250f39fc44529253268138df1abddd5a011`）

解压后把 `include/`、`lib/` 放到 `third_party/fastrtps/<arch>/` 即可，CMake 按
`CMAKE_SYSTEM_PROCESSOR` 自动选择。

## DDS 后端选择

传输实现层做了抽象（`cyber/transport/dds/`），三套 DDS 后端可切换：

| `CYBERRT_DDS_BACKEND` | 实现 | 库来源 | 说明 |
|---|---|---|---|
| `fastrtps1`（默认） | `dds/backend/fastrtps` | 库内 prebuilt | 与 Apollo 原版 1.5.0 完全一致 |
| `fastdds2` | 同上（`CYBERRT_FASTRTPS_MAJOR=2` 条件编译） | 系统包 | 需 `libfastrtps-dev` |
| `cyclonedds` | `dds/backend/cyclonedds` | 系统包（`cyclonedds-dev`） | C API + waitset 轮询 |

每套后端在 `third_party/<backend>/CMakeLists.txt` 里自管库引入（include 目录、
链接库、RPATH、编译宏），对外暴露接口目标 `cyberrt_dds::backend`，根
`CMakeLists.txt` 只负责按 `CYBERRT_DDS_BACKEND` 选择并 `add_subdirectory`。

### fastdds2（系统包）

```bash
sudo apt-get install -y libfastrtps-dev libfastcdr-dev
cmake -S . -B build -DCYBERRT_DDS_BACKEND=fastdds2
```

### cyclonedds（系统包）

与 fastdds2 相同的模式，直接用 Ubuntu 系统包（Noble 为 0.10.4，与库内版本
一致）：

```bash
sudo apt-get install -y cyclonedds-dev cyclonedds-tools  # idlc 用于生成类型支持
cmake -S . -B build -DCYBERRT_DDS_BACKEND=cyclonedds
```

无需提取 deb、无需 patchelf 补 RUNPATH；`find_package(CycloneDDS CONFIG)`
提供 `CycloneDDS::ddsc` 目标。

已验证的系统版本：

| 发行版 | CycloneDDS | iceoryx | 结果 |
|---|---|---|---|
| Ubuntu 22.04（jammy） | 0.8.2 | 1.x | 通过 |
| Ubuntu 24.04（noble） | 0.10.4 | 2.x | 通过 |

underlay 消息类型支持（`underlay_message.{c,h}`）在**构建时**由系统 idlc
自动生成到 `build/generated/cyclonedds/underlay/` 并自动编入 `libcyber.so`
（`third_party/cyclonedds/CMakeLists.txt` 里的
`add_custom_command` + `CYBERRT_DDS_BACKEND_EXTRA_SOURCES` 钩子）。
系统 idlc 版本必然与 ddsc 匹配，因此 0.8.x（`DDS_OP_TYPE_SEQ`）与 0.10.x
（`DDS_OP_TYPE_BSQ` + XTypes type info）都不需要手工干预。

`third_party/cyclonedds/underlay/` 下保留 IDL 源与旧版手工生成物
（v08/v010 + 转发头）作为参考，旧的手工选择链路在 CMakeLists 中以注释形式
保留（勿删），如需回退可直接恢复。

交叉编译（如 x86_64 host → aarch64 target）：`idlc` 是 host 工具，
`find_program(... NO_CMAKE_FIND_ROOT_PATH)` 强制只在宿主查找，生成的 C 源码
与目标架构无关；`find_package(CycloneDDS)` 通过 `CycloneDDS_DIR` 指向目标
sysroot 里的 CMake 配置即可拿到目标架构的 `libddsc`。

## 构建

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCYBERRT_DDS_BACKEND=fastrtps1   # fastrtps1 | fastdds2 | cyclonedds
cmake --build build -j$(nproc)
```

产物：`build/libcyber.so` 与 `build/examples/*`。

## 运行

运行时通过 `CYBER_PATH` 指向源码目录（内含 `conf/cyber.pb.conf`）：

```bash
export CYBER_PATH=$PWD/cyber
./build/examples/task_timer_demo            # 协程任务 + 定时器
./build/examples/talker_listener_demo       # 单进程内发布订阅（intra）

# 跨进程发布订阅（RTPS/DDS 传输）：
./build/examples/listener_proc & ./build/examples/talker_proc
```

## 相对 Apollo 原版的改动

1. 构建系统：Bazel → CMake（`BUILD` 文件未提取）。
2. glog 0.6 兼容：`Logger::Write()` 第四参数 `int` → `size_t`
   （`cyber/logger/{logger,log_file_object,async_logger}.{h,cc}`）。
3. DDS 传输层抽象：`cyber/transport/dds/` 定义
   `DdsParticipant/Publisher/Subscriber` 接口与工厂，Fast-RTPS 1.x / 2.x
   共用 legacy API 后端（`CYBERRT_FASTRTPS_MAJOR` 条件编译），CycloneDDS
   走 C API；`transport/rtps/participant`、`RtpsTransmitter`、
   `RtpsDispatcher`、service_discovery 各 Manager 与 TopologyManager 均通过
   抽象层工作。
4. CycloneDDS（系统包 0.8.2 / 0.10.4）已知限制：
   - 内置 participant 发现主题（`DcpsParticipant`）在该构建下
     `dds_take`/`dds_return_loan` 会崩溃（官方 issue #174 同类问题），
     因此订阅端改为官方推荐的 waitset + 轮询线程模式（20ms 超时），
     **participant 级发现不投递**；节点/通道/服务的 Join/Leave 仍通过
     ChangeMsg 发布订阅工作。
   - `fastcdr` 1.1.x 对含 `\0` 的 `std::string` 序列化会截断，传输载荷改为
     (uint32 长度, bytes) 显式序列化，两版 fastcdr wire 格式一致。
5. bvar：提供 no-op shim（`third_party/var/bvar/bvar.h`），
   统计模块可编译运行但不采集指标；设 `CYBERRT_USE_REAL_BVAR=ON` 可切真实 bvar。
6. 未提取：`tools/`（cyber_channel/cyber_monitor/cyber_recorder 等）、`mainboard/`
   （DAG 启动器）、`python/`、`benchmark/`、`examples/`（Apollo 自带）。

## 验证结果（x86_64, Ubuntu 24.04；jammy 系统包另测）

| 场景 | fastrtps1 | fastdds2 | cyclonedds (noble) | cyclonedds (jammy) |
|---|---|---|---|---|
| 协程任务 + 定时器 | 通过 | 通过 | 通过 | 通过 |
| 单进程 intra 发布订阅 | 1000/1000 | 1000/1000 | 1000/1000 | 1000/1000 |
| 跨进程发布订阅 | 100 中 79 | 100 中 92 | 100 中 99 | 100 中 99 |

跨进程数字每次略有浮动：DDS 发现预热期（约 1–2s）内的消息可能不匹配；实测
进程都先启动后等待 2s 再发，基本全量到达。
