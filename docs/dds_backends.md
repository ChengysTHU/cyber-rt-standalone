# CyberRT 可选 DDS 后端

CyberRT 的 RTPS 传输层把 DDS 实现抽象为可插拔后端：应用代码只依赖
`cyber/transport/dds/dds_types.h` 里的 `DdsParticipant` / `DdsPublisher` /
`DdsSubscriber` 接口，具体 DDS 实现由构建期选择，并在编译时直接并入
`libcyber`。所有选择与依赖查找逻辑集中在 `cmake/CyberRTDdsBackend.cmake`；
`third_party/` 只存放三方库（如 Fast-RTPS 预编译包），不存编译查找逻辑。

## 后端一览

| 后端 | `CYBERRT_DDS_BACKEND` | 依赖来源 | 源码目录 |
|---|---|---|---|
| Fast-RTPS 1.x | `fastrtps1`（默认） | Apollo 预编译二进制（vendored，`third_party/fastrtps/<arch>/`） | `cyber/transport/dds/backend/fastrtps/` |
| FastDDS 2.x | `fastdds2` | Ubuntu 系统包 `libfastrtps-dev` `libfastcdr-dev` | `cyber/transport/dds/backend/fastrtps/`（legacy fastrtps API，与 fastrtps1 共享源码） |
| CycloneDDS | `cyclonedds` | Ubuntu 系统包 `cyclonedds-dev` `cyclonedds-tools` | `cyber/transport/dds/backend/cyclonedds/` |

只编译选中后端目录下的 `.cc`（主 CMake 的递归 glob 会排除
`cyber/transport/dds/backend/`），未选中的后端不参与构建，也不引入其依赖。

## 选择后端

```sh
# 默认即 fastrtps1
cmake -B build

# 显式选择
cmake -B build -DCYBERRT_DDS_BACKEND=fastdds2
cmake -B build -DCYBERRT_DDS_BACKEND=cyclonedds
```

合法取值：`fastrtps1` / `fastdds2` / `cyclonedds`。三套后端的行为对外一致，
同一份应用代码无需修改即可切换。

## 各后端说明

### Fast-RTPS 1.x（默认）

- 使用 Apollo 6.0 预编译二进制（`fast-rtps-1.5.0-1.prebuilt.<arch>.tar.gz`，
  解压到 `third_party/fastrtps/<arch>/{include,lib}`）；
- 支持 `x86_64` 与 `aarch64`；
- 头文件依赖 asio（header-only），由 `find_path` 定位；
- 构建/安装 RPATH 指向 vendored `lib` 目录，运行时无需额外 `LD_LIBRARY_PATH`。

### FastDDS 2.x

- 使用 Ubuntu 系统包（legacy fastrtps API），与 Fast-RTPS 1.x 共享同一套后端
  源码，API 差异由 `CYBERRT_FASTRTPS_MAJOR` 区分；
- 依赖 `find_package(fastrtps CONFIG REQUIRED)` / `find_package(fastcdr CONFIG REQUIRED)`。

### CycloneDDS

- 使用 Ubuntu 系统包（已验证 jammy 0.8.2 / noble 0.10.4）；
- underlay 消息类型支持由 **构建期 idlc 生成**（`cmake/underlay_message.idl` →
  `build/generated/cyclonedds/underlay/`），始终与安装的 ddsc 版本匹配，
  仓库不存任何版本相关生成物；
- `idlc` 是宿主工具，查找时强制 `NO_CMAKE_FIND_ROOT_PATH`，保证交叉编译时
  使用 host 架构的 idlc；
- **`dds_take` 用法注意**：`buf` 首元素必须初始化为 `NULL`，libddsc 才会为
  读取分配 loan；传入未初始化的栈指针会被误认为调用方自带样本存储，导致
  `dds_take` 把样本拷进垃圾地址而段错误。`bufsz` 参数是缓冲区**字节数**
  （`sizeof(buf)`），`maxs` 是最大样本数。

## 跨平台

目前仅支持 Linux `x86_64` 与 `aarch64`；Fast-RTPS 1.x 为 vendored 二进制，
其余两套走系统包。
