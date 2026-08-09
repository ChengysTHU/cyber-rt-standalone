# CyberRT 打包与符号可见性方案

> 状态：**分析完成，待实施**。本文档是后续实施的唯一依据；上下文压缩后据此继续。
> 当前 HEAD：`ddff5f4`（logger stage 3）。工作区干净。

## 1. 目标

1. 写好 CMake install 规则：消费者可用 `find_package(cyberrt)` 和 `pkg-config` 正确查找依赖；
2. 处理好 CyberRT 自身依赖：私有依赖不泄漏到通过二进制集成（链接 libcyber.so）的其他库；
3. proto 拆独立共享库，core 库默认隐藏内部符号。

## 2. 现状审计（已核实）

- 无任何 `install()`/导出规则，消费者只能手动链接 `.so`；
- `libcyber` 当前 PUBLIC 链接：`protobuf::libprotobuf`、`protobuf::libprotoc`、
  `${GFLAGS_TARGET}`、`nlohmann_json::nlohmann_json`、`tinyxml2::tinyxml2`、
  `cyberrt_logger::backend`、`cyberrt_dds::backend`、`${UUID_LIBRARY}`、
  `pthread`、`atomic`、`rt`；PUBLIC include：仓库根、`GENERATED_DIR`、`${UUID_INCLUDE_DIR}`；
- 公开头（非 `backend/`）对第三方的实际引用：
  - **protobuf**：38 个公开头引用 `.pb.h`/`google/protobuf/*`（含 libprotoc 的
    `compiler/parser.h`）→ 必须 PUBLIC；
  - **gflags**：仅 `cyber/component/component_base.h:25` 一行残留
    `#include "gflags/gflags.h"`，实际在 `LoadConfigFiles` 内联函数中调用
    `google::SetCommandLineOption` → 已抽到 `component_base.cc` 的
    `detail::SetFlagFileOption`，gflags 转 PRIVATE；
  - **bvar**：原 `statistics.h`/`transmitter.h` 直接引用 bvar 类型；已改为
    不透明句柄（`statistics::VarHandle`），bvar 完全收进 `statistics.cc`
    （fake 桩或 real bvar 均不再暴露到公开头）；
- 私有使用证据（只在 .cc）：nlohmann_json→`common/file.cc`；tinyxml2→plugin `*.cc`；
  uuid→`transport/common/identity.cc`（`identity.h` 无引用）；glog/spdlog→
  `logger/backend/*.cc`；fastrtps/ddsc→`dds/backend/*`；
- `examples/` 不直接引用任何第三方头；
- `cyber/proto/` 只有 19 个 `.proto`（生成代码自包含，零反向依赖）；
- 当前导出符号 8614（`nm -D --defined-only build_s1/libcyber.so`）；
- `class_loader` 用 dlopen 加载用户插件库（插件继承的 CyberRT 基类必须导出）。

## 3. 方案 A：依赖治理 + install/export + pkg-config

### 3.1 PUBLIC/PRIVATE 收敛

最终划分：

| 依赖 | 可见性 | 依据 |
|---|---|---|
| protobuf（libprotobuf + libprotoc） | PUBLIC | 38 个公开头引用 |
| gflags | PRIVATE | 删除 component_base.h 残留 include 后无公开引用 |
| nlohmann_json / tinyxml2 / uuid | PRIVATE | 仅 .cc 使用 |
| cyberrt_logger::backend（glog/spdlog） | PRIVATE | 仅后端 .cc |
| cyberrt_dds::backend（fastrtps/fastcdr/ddsc+idlc 生成物） | PRIVATE | 仅后端实现，dds_types.h 是后端无关接口 |
| pthread / atomic / rt | PRIVATE | 链接细节 |

改动点：
- `target_link_libraries(cyber ...)` 除 protobuf 外全部转 PRIVATE；
- `target_include_directories(cyber PUBLIC ...)` 去掉 `${UUID_INCLUDE_DIR}`；
- 删除 `cyber/component/component_base.h` 的 `#include "gflags/gflags.h"`。

注意：树内 examples 依赖 protobuf 仍经 PUBLIC 传递，改完需实测编译。

### 3.2 CMake 包（find_package(cyberrt)）

- `install(TARGETS cyber EXPORT cyberrtTargets ...)`；
- 头安装：`cyber/**/*.h`（排除 `backend/`）→ `include/cyber/`；生成的
  `cyber/proto/*.pb.h` → `include/cyber/proto/`（bvar 已内部化，无需分发桩头）；
- `install(EXPORT cyberrtTargets NAMESPACE cyberrt:: DESTINATION lib/cmake/cyberrt)`；
- `configure_package_config_file` 生成 `cyberrtConfig.cmake`：
  - `find_dependency(Protobuf)`（gflags 若保留公开则加）；
  - 注入构建期选择 `@CYBERRT_DDS_BACKEND@` / `@CYBERRT_LOGGER_BACKEND@`；
  - 私有依赖不进导出接口 → 二进制消费者不会被拖入 glog/dds/uuid/tinyxml2；
- `write_basic_package_version_file`；
- vendored fastrtps：install 其 `.so` 到 `${prefix}/third_party/fastrtps/<arch>/lib`
  （`INSTALL_RPATH=$ORIGIN/../third_party/fastrtps/<arch>/lib` 已设计好，只差规则）。

### 3.3 pkg-config

`cyberrt.pc`（`configure_file` 模板，装到 `${prefix}/lib/pkgconfig`）：

```pc
Name: cyberrt
Requires: libprotobuf
Cflags: -I${includedir}
Libs: -L${libdir} -lcyber
Requires.private: @PRIVATE_PC_DEPS@       # 按构建期后端注入
Libs.private: @PRIVATE_PC_LIBS@
```

私有列表按后端：glog→`libglog`；spdlog→`spdlog`；fastrtps→vendored 路径；
cyclonedds→`libddsc`；另含 uuid、tinyxml2、nlohmann_json（后者 .pc 版本较旧，
需探测或直接 `-I`）。

## 4. 方案 B：proto 拆共享库（cyber_proto）

理由：core 开 `-fvisibility=hidden` 后，proto 类型不再需要"生成代码可见性例外"；
且保证全进程只有一份 proto 类型。

硬性前提：
1. **cyber_proto 必须 SHARED**：单份类型，避免 libcyber 与消费者各自编译一份导致
   `typeid`/`dynamic_cast`/消息互传的类型身份分裂（static 会引入此问题）；
2. **零反向依赖**：已证实 `cyber/proto/` 只有 `.proto`，生成代码自包含；
3. **导出包一起装**：`cyberrt::proto` 与 `cyberrt::cyberrt` 同时 install/export；
   libcyber 对 cyber_proto 为 PUBLIC 链接（公开头引用 `.pb.h`）；
   `find_dependency(Protobuf)` 在 proto 的 config 里。

CMake 改动：新 `cyber_proto` SHARED 目标收 `GENERATED_PROTO_SOURCES`；
`GENERATED_DIR` include PUBLIC；设 SOVERSION；`libcyber` 链接它。
include 路径不变（`include/cyber/proto/`）。

## 5. 方案 C：core 默认隐藏符号

> **已解除（2026-08）：** libcyber 不再启用 `-fvisibility=hidden`，恢复默认
> 可见性。原因：CyberRT 公开头模板化程度高，Reader/Writer/Transmitter/Blocker
> 等模板体直接引用 transport/scheduler/service_discovery/record 等内部机制，
> 隐藏符号后每个新消费方（工具/插件/自定义消息路径）都会暴露新的漏标符号，
> 需要逐个补 `CYBER_API`；从 Apollo 引回 cyber_monitor/cyber_recorder 后该
> 成本进一步上升。`CYBER_API` 标注与 `cyber/common/export.h` 保留（默认可见
> 下为空操作），将来若做模板体 pimpl/委托改造，可一行重新启用。

- 全局 `-fvisibility=hidden -fvisibility-inlines-hidden`；
- 新增 `cyber/common/export.h`：`CYBER_API`（`__attribute__((visibility("default")))`，
  留 Windows 分支占位）；
- 标注方式（约 30 个类 + 60 个函数）：
  - 公开类用类级 `CYBER_API`（一并导出 vtable/typeinfo）：Node、ComponentBase、
    TimerComponent、Timer、LogSink、Statistics、ReaderBase/WriterBase、
    ServiceBase/ClientBase、ClassLoader(Manager)、ProtobufFactory、GlobalData、
    PluginManager、Time、TaskManager、BlockerManager、PerfEventCache、CRoutine、
    Scheduler 及 transport/service_discovery 内部类；
  - 公开头里的非模板自由函数逐一声明：CreateNode、Init/Clear/OnShutdown、
    binary/state/file.h、log_sink.h、class_loader_utility.h 等；
- 必须覆盖 RTTI 基类：Component、Reader/Writer、LogSink 等（class_loader 插件依赖）；
- 生成 proto 类由 cyber_proto（默认可见）承担，core 内无需例外；
- 后端内部实现（glog/spdlog/dds/uuid/tinyxml2）继续隐藏。

实测：导出符号 6930 → ~1500（其中强符号 T/D/B/R 约 500，其余为 weak 的
vtable/typeinfo 和模板弱实例化，不参与符号抢占）；加载更快；避免与
fastrtps/cyclonedds 等第三方符号冲突；强制接口收敛。

注意：CyberRT 公开头模板化程度高（Reader/Writer/Transmitter/Blocker 等模板体
直接引用 transport/scheduler/service_discovery 内部机制），因此这些内部类的
方法/静态数据必须随模板实例化导出，无法像纯 OOP 库那样收敛到纯 API 面。
后续若想进一步收敛，需要把模板体改成 pimpl/委托，属架构级改造。

额外修复：`scheduler_factory.cc` 自带同名 include guard 导致其从未真正包含
`scheduler_factory.h`（CYBER_API 声明丢失）；已移除 guard。

风险：漏标 API 在消费者编译期暴露；typeinfo 漏标是运行期风险，基类优先覆盖并做
针对性测试（class_loader 插件路径已实测通过）。

## 6. 实施顺序

1. **拆 cyber_proto**（独立步骤，先做；三 DDS 后端构建验证）；
2. **PUBLIC/PRIVATE 收敛 + install/export/pkg-config**（方案 A）；
3. **core `-fvisibility=hidden` + CYBER_API 标注**（方案 C；公开头清单复用第 2 步定义）。

## 7. 验证清单

- 三 logger 后端（builtin/glog/spdlog）× 三 DDS 后端构建 + demo（单进程 + 跨进程
  talker_proc/listener_proc）——已全部通过（单进程 1000/1000，跨进程 79/100 与基线一致）；
- `nm -D`：core 符号收敛（6930 → ~1500）；cyber_proto 导出 proto 类；
- 消费者示例工程两个：`find_package(cyberrt)` 与 `pkg-config`（编译链接通过、
  私有依赖未泄漏到其链接面）——均已通过（含隐藏符号后重建）；
- class_loader 插件路径——已实测通过（插件 .so 跨 dlopen 边界 dynamic_cast 正常）；
- logger 对拍基线 `/tmp/logger_baseline/normalized.txt`。

## 8. 关键路径

- 根 CMakeLists.txt；`cmake/CyberRTDdsBackend.cmake`；
  `cmake/CyberRTLoggerBackend.cmake`；
- `cyber/logger/log_sink.h`（公开 API 面）；`cyber/component/component_base.h`（gflags 残留）；
- 本文档：`docs/packaging_and_visibility.md`（实施过程中持续更新）。

## 9. 消息类型生成工具（cyberidl）——已实现

目标：让依赖包可以用标准流程生成并共享自己的 topic 消息类型（对应 ROS 2 的
rosidl / `_msgs` interface package 角色）。**采用 protobuf 封装，而非新造 IDL
语言**——CyberRT 消息层原生是 protobuf，类型识别依赖生成代码的静态 descriptor
pool，新 IDL 会破坏生态兼容。

实现：

1. `cmake/CyberRTMessage.cmake` 提供 `cyberrt_add_message_library(
   TARGET <name> PROTOS <a.proto b.proto> ... [PROTO_DIR <dir>]
   [VERSION <ver>] [NO_INSTALL])`（随 cyberrt 安装包分发，
   `find_package(cyberrt)` 后可直接使用）：
   - 内部跑 `protobuf::protoc --cpp_out --descriptor_set_out`，生成物编译成
     共享库（同 cyber_proto 拆库理由：避免跨包各编译一份导致的
     typeid/dynamic_cast/descriptor 身份分裂）；
   - PUBLIC 依赖 `cyberrt::proto`（protobuf 传递），使用方再链 `cyberrt::cyberrt`；
   - 生成头以 `<target>/<name>.pb.h` 前缀暴露，include 目录在构建期/安装期
     用 BUILD_INTERFACE/INSTALL_INTERFACE 保持一致；
   - install/export 成独立 Config（`find_dependency(cyberrt)`），A 包定义、
     B 包 `find_package(A_msgs)` 复用同一类型。
2. `cyberidl` 是真正的小工具（C++，随包装到 `bin/`）：
   - `cyberidl check <set.desc.pb>...`：**工作区消息一致性检查**。每个消息库
     把 descriptor set 汇总到 `${CMAKE_BINARY_DIR}/generated/message_descs/`，
     `cyberrt_msg_check`（ALL 目标）在全部消息库构建后运行检查：
     - 同名类型（message/enum/service 全限定名）但布局不一致 → **报错并拒绝
       编译**（列出冲突文件）；
     - 同名且字节级完全一致 → 警告（ODR 隐患，建议合并为一个类型库）；
     - 范围：单个 CMake 构建树（工作区）；各自独立 configure 的包互相不可见。
   - `cyberidl gen [-I dir]... [-o out] file.proto...`：protoc 透传，便于
     一次性手动生成。
3. 边界：CyberRT 机制要求收发两端都链接同一类型库；无类型库的动态解包
   （PyMessageWrap/动态消息）是另一条路，暂不纳入。
4. 待办：`.desc`（ProtoDesc 序列化）供后续 cyber_recorder/cyber_monitor
   工具链使用；跨独立构建树的 workspace 级检查。

## 10. 交叉编译链路（x86_64 host → aarch64 target）

规则：**构建期在 host 上运行的工具必须从 host 查找，绝不从目标 sysroot 查找**。

- **protoc**：根 CMakeLists 与 `cyberrt_add_message_library` 均强制
  `find_program(Protobuf_PROTOC_EXECUTABLE NAMES protoc
  NO_CMAKE_FIND_ROOT_PATH NO_CMAKE_PATH)`（只搜 host PATH；交叉构建时
  CMAKE_PREFIX_PATH 通常指向目标 sysroot，其 protoc 若存在也无法在 host 运行）。
  需要自定义时传 `-DProtobuf_PROTOC_EXECUTABLE=/host/path/protoc`。
- **CycloneDDS idlc**：`NO_CMAKE_FIND_ROOT_PATH` host 查找（已有）。
- **cyberidl**：
  - 树内 target 构建的 cyberidl 用于目标设备；构建期 `cyberrt_msg_check`
    在交叉构建时优先 `CYBERRT_HOST_CYBERIDL`（显式覆盖），否则只搜 host
    PATH；找不到则**警告并跳过一致性检查**（不阻断交叉构建）。
  - 目标是 sysroot 里安装的 cyberidl（`CYBERRT_CYBERIDL_EXECUTABLE`）不能
    用于 host 构建期检查。
- **vendored Fast-RTPS**：`third_party/fastrtps/<arch>/` 按架构取库，aarch64
    prebuilt 缺失时配置期 FATAL 并给出下载指引；`INSTALL_RPATH` 按
    `CMAKE_SYSTEM_PROCESSOR` 生成，安装布局一致。
- **汇编上下文切换**：按架构选择 `swap_x86_64.S` / `swap_aarch64.S`。

验证方式：`/tmp/toolchains/aarch64-mock.cmake`（CMAKE_SYSTEM_PROCESSOR=aarch64 +
严格 PROGRAM 查找模式 + host 编译器）做配置/构建期逻辑验证；真实交叉需要
aarch64 工具链 + 目标 sysroot 的依赖包（protobuf/glog/spdlog/CycloneDDS 等）
及对应架构的 fastrtps prebuilt。
