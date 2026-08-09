# CyberRT ↔ ROS 2 DDS 互通方案

> 目标：CyberRT 节点与 ROS 2 节点在同一个 DDS 域内**直接互相灌话题**
> （同主题互发互收，无需中间桥进程）。本文是方案，先不改代码。

## 1. 现状与差距

### 1.1 两边的 DDS 形态

| | CyberRT（我们） | ROS 2 |
|---|---|---|
| 话题类型 | protobuf 消息（或 RawMessage 字节） | rosidl 消息（.msg 生成） |
| DDS 类型 | **单一通用类型** `apollo_cyber::UnderlayMessage`（octet[] 载荷，见 cmake/underlay_message.idl） | **每个话题一个 DDS 类型**，命名 `pkg::msg::dds_::Type_` |
| 序列化 | protobuf（载荷在 underlay 的 data 字段里） | CDR/XCDR（rosidl typesupport） |
| 默认域 | `domain_id = 80`（dds_types.h:76） | `ROS_DOMAIN_ID`（默认 0） |
| QoS | best-effort 类默认 | reliable/volatile 类默认 |

### 1.2 差距本质

RTPS 发现协议是跨厂商通用的（FastDDS/CycloneDDS/RTI 能互相发现），但：

1. **域不同**：cyberrt 默认 80，ROS 2 默认 0 → 双方根本不在一个域；
2. **DDS 类型不同**：cyberrt 在 `/foo` 上注册的是 `UnderlayMessage`，ROS 2 注册的是
   `std_msgs::msg::dds_::String_` → 即使同域同主题，类型不匹配也不通；
3. **载荷格式不同**：cyberrt 载荷是 protobuf 编码，ROS 2 是 CDR。

所以"直接灌话题"= 让 cyberrt 侧**按 ROS 2 的类型名注册类型 + 按 CDR 编解码载荷**。

## 2. 互通层次（三种可选）

### A. 桥接进程（应用层转发）

一个进程里同时起 ROS 2 节点（rmw）和 CyberRT 节点，订阅一边转发到另一边。

- 优点：零核心改动，最快落地；
- 缺点：多一跳延迟/拷贝，需要 ROS 2 运行时，消息生命周期不同步。

### B. 原生 DDS 类型互通（推荐）

cyberrt 的 DDS 后端**按话题注册 ROS 2 类型**（与 rosidl 命名一致），读写 CDR 载荷。

- 优点：**零桥接、直接灌**，与 ROS 2 节点完全对等；发现/QoS 由 DDS 层保证；
- 代价：后端需要 per-topic 类型注册 + CDR 序列化支持（中等工作量）。

### C. 混合

默认话题继续用 underlay（cyberrt 原生 protobuf），需要互通的话题显式声明为
"ros2 模式"（注册 rosidl 类型）。同一话题两种模式并存时用不同 topic 名或配置区分。

## 3. 原生互通（方案 B）的关键件

### 3.1 类型注册

后端从"启动时注册一个 UnderlayMessage"扩展为**按话题注册类型**：

- ROS 2 类型名：`<pkg>::<module>::dds_::<Type>_`（如 `std_msgs::msg::dds_::String_`）；
- 先明确"复用 ROS 2 的什么"：
  - **要复用的是 vendor 侧 IDL**：ROS 2 安装里每个消息包都带厂商适配后的
    类型定义——`share/<pkg>/msg/dds_cyclonedds/<Type>_.idl`（CycloneDDS）与
    `share/<pkg>/msg/dds_fastrtps/<Type>_.idl`（FastDDS）。这是 rosidl 从
    .msg 转出、可直接喂给厂商 idlc 的中间产物；
  - **不是 rmw 层的 typesupport 代码**：`*_rosidl_typesupport_fastrtps_cpp` /
    `*_rosidl_typesupport_cyclonedds_c` 那套 `get_type_name`/`serialize`/
    `deserialize` 包装（即 `*_type_support.c/cpp`）属于 rmw 层，绑定 ROS 2
    运行时，互通不需要它；
  - **光有 IDL 文本也不够**：`.msg → .idl` 只是类型定义，话题上跑的是 CDR
    字节流，IDL 必须经过厂商 idlc 编译出**运行时类型描述 + CDR 编解码代码**
    才能注册（CycloneDDS：`dds_create_topic(&Type_desc…)`；FastDDS：
    `TypeSupport` 类）。
- 落地形态（推荐第一种）：
  1. **复用 IDL，自编译**：构建期从 ROS 2 安装的
     `share/<pkg>/msg/dds_cyclonedds|dds_fastrtps/` 读取 `.idl`，走我们已有的
     vendor idlc 流程编译成类型支持链接进 cyberrt。与 underlay 的 idlc 链路
     同构，零 ROS 2 运行时依赖，musl 场景同样成立；唯一外部产物是 `.idl`
     纯文本，可以 vendored 进仓库，也可以按安装目录/版本在构建时读取；
  2. **链接 rosidl typesupport 动态库**：直接调 rmw 层 C API，最省事，但
     要求目标机装有 ROS 2（或 vendored 全部生成物），且耦合 rmw 版本，
     musl 场景基本不可用。

### 3.2 载荷编解码

- **订阅方向（读 ROS 2 话题）**：dds_take 拿到 CDR 字节 → 直接作为
  `RawMessage` 投递（schema 由接收端按 ROS 2 消息类型解析），或按 proto↔msg
  映射转成 protobuf 消息；
- **发布方向（写 ROS 2 话题）**：把载荷序列化成该 ROS 2 类型的 CDR 再发布。
  - 字节级：消息内容已是 CDR（如桥接场景）→ 直接发；
  - 类型化：proto 消息 ↔ ROS 2 消息字段映射后序列化（见 3.4）。

### 3.3 域与 QoS 对齐

- 域：cyberrt 侧可配 `ROS_DOMAIN_ID`（读取环境变量或参数，默认对齐 ROS 2）；
- QoS：默认差异（best-effort vs reliable）在 DDS 里大多兼容（reliable reader +
  best-effort writer 会退化接收），但仍需逐话题验证；durability/volatile 需一致。

### 3.4 proto ↔ .msg 映射（类型化互通的基座）

定义一份"话题 ↔ ROS2 类型 ↔ proto 类型"的映射配置（或生成器）：

```yaml
topics:
  - channel: /chatter
    ros2_type: std_msgs/msg/String
    proto_type: demo.chat.ChatMessage   # 可选，字节级可省略
```

类型化场景需要字段级映射（proto field ↔ .msg field），可作为后续生成器
（proto 与 .msg 双向往返）——对应之前规划的 cyberidl 生态。

## 4. 推荐架构（落地形态）

```
cyberrt 节点                         ROS 2 节点
  CreateReader<RawMessage>("/chatter", ros2_mode)
      │  dds 类型: std_msgs::msg::dds_::String_
      ▼
  DDS 后端（CycloneDDS/FastDDS）
      ▲
  CreateWriter<RawMessage>("/chatter", ros2_mode)
          │  载荷: CDR
          ▼
    同域 RTPS（跨厂商发现）
```

后端改动：

- `dds_types.h`：类型注册接口扩展（per-topic type + 编解码器回调）；
- 参与者：按映射配置为每个 ros2 话题注册类型（类型由构建期 idlc 从复用的
  vendor IDL 编译，见 3.1）；
- 收发：ros2 模式话题走 CDR 编解码路径，默认话题仍走 underlay；
- 配置：`cyber.pb.conf` 增加 `ros2_interop` 段（域、话题映射、QoS 覆盖）。

## 5. 分阶段路线

| 阶段 | 内容 | 产出/验证 |
|---|---|---|
| P0 | 环境对拍：域对齐（ROS_DOMAIN_ID）、QoS 对齐、跨厂商发现 | 同域内双方 `ros2 topic list` 能看到 cyberrt 的 underlay 话题 |
| P1 | **桥接 demo**（方案 A）：一个进程双栈转发 | 端到端消息内容互通（最快证明可行） |
| P2 | 原生订阅：复用 vendor IDL（idlc 编译）按 rosidl 类型注册，读 ROS 2 话题 → RawMessage | cyberrt 节点收到 ROS 2 节点的消息 |
| P3 | 原生发布：CDR 序列化（同一 idlc 生成物），cyberrt 写 ROS 2 话题 | ROS 2 节点收到 cyberrt 节点的消息 |
| P4 | proto ↔ .msg 生成器 + 类型化互通（对接 cyberidl） | 类型安全互灌 |

## 6. 依赖与决策点

1. **类型支持来源**：复用 ROS 2 产出的 vendor IDL + 自编译（推荐，零 rmw
   依赖）vs 链接 rosidl typesupport 库（rmw 层，耦合 ROS 2 运行时）；
2. **互通形态**：字节级 RawMessage（先做）vs 类型化 proto↔msg（后做）；
3. **后端范围**：建议先做 CycloneDDS（与 musl 方向一致），再补 FastDDS 2.x；
4. **域策略**：cyberrt 增加可配域/读 `ROS_DOMAIN_ID`，默认值是否跟随 ROS 2 需要定。

## 7. 风险

- 类型名/序列化版本差异（FastDDS XCDR2 vs CycloneDDS CDR）→ 复用 ROS 2 安装里的
  vendor IDL、由厂商 idlc 编译即可对齐；只有自写 .msg→.idl 生成器才需逐厂商对齐；
- QoS 不匹配导致发现但收不到 → 对拍阶段逐话题验证；
- 消息类型 schema 漂移（proto 与 .msg 不一致）→ 需要映射表/生成器维护；
- musl 部署下 ROS 2 运行时本身的可用性（ROS 2 在 musl/Alpine 生态较弱）→
  原生互通优先在 glibc 场景验证，musl 场景只保证 DDS 层互通。
