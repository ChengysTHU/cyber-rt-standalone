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
| **Fast-RTPS 1.5.0** | **库内 prebuilt 二进制** | RTPS 传输 + 服务发现 |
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

## 构建

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

产物：`build/libcyber.so` 与 `build/examples/*`。

## 运行

运行时通过 `CYBER_PATH` 指向源码目录（内含 `conf/cyber.pb.conf`）：

```bash
export CYBER_PATH=$PWD/cyber
./build/examples/task_timer_demo            # 协程任务 + 定时器
./build/examples/talker_listener_demo       # 单进程内发布订阅（intra）

# 跨进程发布订阅（SHM 传输）：
./build/examples/listener_proc & ./build/examples/talker_proc
```

## 相对 Apollo 原版的改动

1. 构建系统：Bazel → CMake（`BUILD` 文件未提取）。
2. glog 0.6 兼容：`Logger::Write()` 第四参数 `int` → `size_t`
   （`cyber/logger/{logger,log_file_object,async_logger}.{h,cc}`）。
3. Fast-RTPS：使用 Apollo 官方 1.5.0 prebuilt 替代系统 FastDDS 2.11，
   代码保持 Apollo 原版 1.x API，无需改动。
4. bvar：提供 no-op shim（`third_party/var/bvar/bvar.h`），
   统计模块可编译运行但不采集指标；设 `CYBERRT_USE_REAL_BVAR=ON` 可切真实 bvar。
5. 未提取：`tools/`（cyber_channel/cyber_monitor/cyber_recorder 等）、`mainboard/`
   （DAG 启动器）、`python/`、`benchmark/`、`examples/`（Apollo 自带）。

## 验证结果（x86_64, Ubuntu 24.04）

| 场景 | 结果 |
|---|---|
| 协程任务 + 定时器 | 通过（任务返回 42，1s 内定时器 >= 5 次） |
| 单进程 intra 发布订阅 | 1000/1000 收发 |
| 跨进程 SHM 发布订阅 | 100 条中收到 79 条（RTPS 发现预热期消息未匹配） |
