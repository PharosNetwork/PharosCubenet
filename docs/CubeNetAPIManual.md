# CubeNet 对外 API 接口说明
本文档描述 CubeNet 库对业务方暴露的 C++ API，供其他程序员接入时参考。所有接口均位于命名空间 `cubenet` 下。

---

## 1. 概述
### 1.1 核心类
+ `cubenet::P2pNetwork`：P2P 网络主入口。负责初始化、启停、子网与节点管理、单播/组播/广播消息的收发及网络信息查询。

### 1.2 头文件
接入时通常只需包含：

```cpp
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/common/struct_define.h"
```

如需使用工具函数或常量，可再按需包含：

+ `include/cubenet/utils/p2p_utils_struct.h` — 节点/地址/错误码等结构体与枚举
+ `include/cubenet/common/const_define.h` — 常量（如 `MAX_HOP_NUM`）
+ `include/cubenet/log/logging.h` — 日志（可选）

### 1.3 基本流程
1. 创建 `P2pNetwork` 实例（如 `std::make_shared<P2pNetwork>()`）
2. 调用 `RegisterMessageHandler` 注册收消息回调
3. 调用 `Initialize` 或 `InitializeWithContent` 完成配置
4. 调用 `Startup` 启动网络
5. 按需调用 `AddNetwork` / `AddNodeList` / `UpdateNodeList` / `RemoveNodeList` / `RemoveNetwork` 管理网络与节点
6. 使用 `SendMessage` / `SendDirectMessage` / `BroadcastMessage` / `MulticastMessage` 发消息
7. 在回调中处理收到的消息
8. 退出前调用 `Shutdown` 关闭网络

---

## 2. P2pNetwork 接口
### 2.1 类型定义
```cpp
using P2pNetworkPtr = std::shared_ptr<P2pNetwork>;
```

### 2.2 生命周期与初始化
#### 构造函数与析构
```cpp
P2pNetwork();
virtual ~P2pNetwork();
```

+ 实例通过 `std::make_shared<P2pNetwork>()` 创建即可。

#### RegisterMessageHandler
```cpp
virtual bool RegisterMessageHandler(MessageHandlerFunc handler);
```

+ **说明**：注册全局消息回调，所有应用层收到的消息都会调用该回调。应在 `Initialize` 之前调用。
+ **参数**：`handler` — 回调函数，类型见下文「消息回调类型」。
+ **返回**：注册成功返回 `true`，否则 `false`。

#### RegisterErasureCodeShardHandler
```cpp
virtual bool RegisterErasureCodeShardHandler(ErasureCodeShardHandlerFunc handler,
                                             uint32_t msg_type = kCubeNetMsg);
```

+ **说明**：在广播策略为 **`erasure-code-shard`**（`kGossipErasureCodeShard`）时，对**第一跳单播分片**在本地凑齐 **k** 片并 EC 解码成功后调用；用于共识等场景决定是否发起**第二跳**（将本节点已校验分片再广播给邻居）。与 `RegisterMessageHandler` 按相同 `msg_type` 维度注册；未注册时，单播纠删路径解码后仍会走普通 `MessageHandlerFunc` 投递明文。
+ **返回值语义**：回调返回 **`0`** 表示允许第二跳；**非 0** 表示不发起第二跳。广播路径（第二跳）解码成功后只调用 `RegisterMessageHandler` 注册的回调，**不**调用本纠删回调。
+ **应在 `Initialize` 之前**注册。

#### UnregisterErasureCodeShardHandler
```cpp
virtual bool UnregisterErasureCodeShardHandler(uint32_t msg_type = kCubeNetMsg);
```

+ **说明**：按 `msg_type` 移除已注册的纠删分片回调；成功移除返回 **true**，该 `msg_type` 下原本无回调则返回 **false**。

#### Initialize
```cpp
virtual bool Initialize(
    const std::string& config_path,
    uint64_t network_id = 0,
    const std::string& verification_info = "",
    const std::string& private_key_file = "",
    const std::string& private_key_content = "",
    const std::string& key_passwd = "",
    const std::string& nid = "",
    uint16_t tcp_port = 0);
```

+ **说明**：从配置文件路径初始化。配置文件为 JSON，需包含 `cubenet.p2p` 等字段（参考 `conf/cubenet.conf`）。
+ **参数**：
    - `config_path`：配置文件路径
    - `network_id`：网络 ID，默认 0
    - `verification_info`：校验信息（可选）
    - `private_key_file`：私钥文件路径（可选）
    - `private_key_content`：私钥内容（可选，与文件二选一）
    - `key_passwd`：私钥密码（可选）
    - `nid`：本节点 NID，空则从配置或密钥推导
    - `tcp_port`：TCP 监听端口，0 表示使用配置
+ **返回**：成功返回 `true`。

#### InitializeWithContent
```cpp
virtual bool InitializeWithContent(
    const std::string& config_str,
    uint64_t network_id = 0,
    const std::string& verification_info = "",
    const std::string& private_key_file = "",
    const std::string& private_key_content = "",
    const std::string& key_passwd = "",
    const std::string& nid = "",
    uint16_t tcp_port = 0);
```

+ **说明**：与 `Initialize` 相同，但配置从内存字符串 `config_str`（JSON）读取，不从文件加载。
+ **参数**：与 `Initialize` 一一对应，仅首参数为配置字符串。
+ **返回**：成功返回 `true`。

#### Startup / Shutdown
```cpp
virtual bool Startup();
virtual bool Shutdown();
```

+ **说明**：`Startup` 在 `Initialize` 之后调用，真正启动网络与监听；`Shutdown` 关闭网络并释放资源。
+ **返回**：成功为 `true`。

---

### 2.3 节点与子网管理
#### AddNodeList
```cpp
virtual bool AddNodeList(
    const std::vector<NodeDetail>& add_nodes,
    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
```

+ **说明**：向指定子网添加节点列表。可多次调用追加节点。
+ **参数**：`add_nodes` — 节点列表；`kad_prefix` — 子网前缀，默认 `DefaultKadKeyPrefix`。
+ **返回**：成功为 `true`。

#### RemoveNodeList
```cpp
virtual bool RemoveNodeList(
    const std::vector<NodeDetail>& remove_nodes,
    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
```

+ **说明**：从指定子网移除节点列表。
+ **参数**：`remove_nodes` — 要移除的节点；`kad_prefix` — 子网前缀。
+ **返回**：成功为 `true`。

#### UpdateNodeList
```cpp
virtual bool UpdateNodeList(
    const std::vector<NodeDetail>& add_nodes,
    const std::vector<NodeDetail>& remove_nodes,
    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
```

+ **说明**：一次性增加并移除节点。推荐优先使用 `AddNodeList` / `RemoveNodeList`。
+ **返回**：成功为 `true`。

#### AddNetwork
```cpp
virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds,
                        const SubNetworkRoutingOptions& subnet_routing_options);
```

+ **说明**：添加一个子网，并指定该子网的种子节点；第二版可指定子网路由选项（如 mesh 类型、度限制等）。
+ **参数**：`kad_prefix` — 子网前缀；`seeds` — 种子节点列表；`subnet_routing_options` — 可选路由参数。
+ **返回**：成功为 `true`。

#### RemoveNetwork
```cpp
virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
```

+ **说明**：移除指定子网（含其路由与连接）。
+ **返回**：成功为 `true`。

---

### 2.4 消息发送
以下接口中：

+ `address` / `address_list` 中的地址为 **NID**，长度为 **NID_SIZE（32 字节）**。
+ `msg` 为应用层负载，由业务自行序列化/反序列化。
+ `priority` 使用 `NetworkPriority` 枚举（见下文）。
+ `ctx` 为可选上下文字段（如 trace_id、block_height 等）。

#### SendMessage（按 NID 单播）
```cpp
virtual uint32_t SendMessage(
    const KadKeyPrefix& dest_prefix,
    const bytes& address,
    std::shared_ptr<bytes> msg,
    uint32_t priority = NetworkPriority::kLEVEL0,
    P2pContext ctx = P2pContext());
```

+ **说明**：向子网 `dest_prefix` 下指定 NID（`address`）单播。由库内路由到目标节点。
+ **返回**：`CubeErrorCode`（见下文），如 `kSuccess` 表示接受发送。

#### SendDirectMessage（直连单播）
```cpp
virtual uint32_t SendDirectMessage(
    const KadKeyPrefix& dest_prefix,
    const bytes& address,
    std::shared_ptr<bytes> msg,
    uint32_t priority = NetworkPriority::kLEVEL0,
    P2pContext ctx = P2pContext());
```

+ **说明**：在已有直连会话时直接发送，不经过路由查找。要求与目标已有连接。
+ **返回**：`CubeErrorCode`。

#### BroadcastMessage（广播）
```cpp
virtual uint32_t BroadcastMessage(
    const KadKeyPrefix& dest_prefix,
    std::shared_ptr<bytes> msg,
    uint32_t priority = NetworkPriority::kLEVEL0,
    const std::vector<bytes>& address_list = {},
    P2pContext ctx = P2pContext(),
    const ReturnCodesMapPtr& return_codes_map = nullptr);
```

+ **说明**：在子网 `dest_prefix` 内广播。可选 `address_list` 限制接收范围；可选 `return_codes_map` 用于收集各节点返回码。
+ **返回**：一般为 `kSuccess` 表示请求已提交，具体到达情况可通过 `return_codes_map` 或后续查询了解。

#### MulticastMessage（组播）
```cpp
virtual uint32_t MulticastMessage(
    const KadKeyPrefix& dest_prefix,
    std::shared_ptr<bytes> msg,
    uint32_t priority = NetworkPriority::kLEVEL0,
    const std::vector<bytes>& address_list = {},
    P2pContext ctx = P2pContext(),
    const ReturnCodesMapPtr& return_codes_map = nullptr);
```

+ **说明**：向子网内一组节点（如通过 `address_list` 指定）组播。
+ **返回**：同上。

---

### 2.5 查询与配置
#### QueryNetworkInfo
```cpp
virtual bool QueryNetworkInfo(CubeInfo& cube_info);
```

+ **说明**：查询当前节点的多子网网络信息（含各子网的 KadKey 与邻居等），结果写入 `cube_info`。
+ **返回**：成功为 `true`。

#### QueryNeighborsInfo
```cpp
virtual bool QueryNeighborsInfo(CubeInfo& cube_info);
```

+ **说明**：查询邻居信息，结果写入 `cube_info`。
+ **返回**：成功为 `true`。

#### CheckNodeExistAndReachable
```cpp
virtual bool CheckNodeExistAndReachable(const std::string& nid) const;
```

+ **说明**：检查指定 NID（字符串形式）是否存在于路由且可达。
+ **返回**：存在且可达为 `true`。

#### GetCubenetOptions / GetBpCubenetOptions
```cpp
virtual CubenetOptions GetCubenetOptions();
virtual bp::ptree GetBpCubenetOptions();
```

+ **说明**：获取当前生效的 Cubenet 配置（结构体或 Boost.PropertyTree 形式）。可用于诊断或展示配置。
+ **命名空间**：`bp` 为 `boost::property_tree`。

---

## 3. 消息回调类型
应用层通过 `RegisterMessageHandler` 注册的回调类型为：

```cpp
using MessageHandlerFunc = std::function<void(
    const KadKeyPrefix& kadkey_prefix,
    const bytes& src_nid,
    std::shared_ptr<bytes> raw_data)>;
```

+ **kadkey_prefix**：来源子网前缀。
+ **src_nid**：发送方 NID（32 字节）。
+ **raw_data**：消息体（应用层自行解析）。

示例：

```cpp
void OnMessage(const KadKeyPrefix& kadkey_prefix,
               const bytes& src_nid,
               std::shared_ptr<bytes> raw_data) {
    // 使用 kadkey_prefix 区分子网，根据 src_nid 和 raw_data 处理业务
}

// 在 Initialize 之前
p2p_network->RegisterMessageHandler(OnMessage);
```

---

## 4. 常用数据结构
### 4.1 节点与地址（p2p_utils_struct.h / struct_define.h）
+ `bytes`：`std::vector<uint8_t>`，用于 NID、消息体等。
+ `NID_SIZE`：32，NID 字节长度。

#### NodeEndPoint
```cpp
struct NodeEndPoint {
    std::string ip_;           // IPv4 / IPv6 / 域名
    uint16_t port_;
    uint32_t protocol_;        // NetworkType：kTLS, kNOISETCP 等
    uint32_t address_type_;   // AddressType：kIPV4, kIPV6, kDOMAIN
};
```

#### NodeDetail
```cpp
struct NodeDetail {
    std::string nid_;                      // 节点 ID（ hex 字符串等）
    std::vector<NodeEndPoint> endpoints_;  // 端点列表
    std::string pubkey_;                   // 公钥（可选）
};
```

常用构造方式：`NodeDetail(nid, ip, port)` 或带 `protocol`/`address_type`/`pubkey` 的重载。

#### KadKeyPrefix
子网前缀，包含 network/group/role/地域等位域，默认使用 `DefaultKadKeyPrefix` 即可。

#### KadKey
完整路由键（前缀 + NID），可从字符串解析（`FromString`）或转字符串（`ToString()`、`GetNid()` 等）。

#### P2pContext
```cpp
struct P2pContext {
    uint64_t trace_id_        = 0;
    uint64_t block_height_    = 0;
    uint64_t consensus_round_ = 0;
    uint32_t priority_        = 0;
};
```

用于在发送接口中传递链路追踪、区块高度等业务上下文。

#### SubNetworkRoutingOptions
```cpp
struct SubNetworkRoutingOptions {
    std::string p2p_mesh_type_{"full"};  // "partial" / "full"
    uint32_t max_in_degree_nodes_{1000};
    uint32_t max_out_degree_nodes_{1000};
};
```

在 `AddNetwork(..., SubNetworkRoutingOptions)` 时使用。

#### CubeInfo / P2pNetworkInfo
```cpp
struct P2pNetworkInfo {
    KadKey kad_key_;
    std::vector<NodeDetail> neighbors_;
};
struct CubeInfo {
    std::vector<P2pNetworkInfo> multi_cubeinfo_;
};
```

用于 `QueryNetworkInfo` / `QueryNeighborsInfo` 的返回。

---

### 4.2 枚举与常量
#### NetworkType（协议）
+ `kTCP`, `kTLS`, `kNOISETCP`, `kHTTP`, `kHTTPS` 等。

#### NetworkPriority（优先级）
+ `kLEVEL0` ~ `kLEVEL3`，数值递增，用于发送接口的 `priority` 参数。

#### CubeErrorCode（p2p_utils_struct.h）
发送接口返回的错误码，例如：

+ `kSuccess` — 成功
+ `kInvalidKadKeyPrefix` / `kInvalidAddress` — 参数错误
+ `kSendToSelf` — 发给自身
+ `kRouteNotFound` — 路由未找到
+ `kSessionNotFound` / `kSessionNotOk` — 会话异常
+ `kBadMessage` / `kBadMessageTooLarge` — 消息非法或过大
+ `kNotEnoughWriteMemory` — 写缓冲不足
+ 以及其它广播/组播相关错误。

#### 其它常量（const_define.h）
+ `MAX_HOP_NUM`：默认最大跳数（如 5）。
+ `DefaultKadKeyPrefix`：默认子网前缀。

---

## 5. 工具函数（p2p_utils.h）
```cpp
std::string KadKeyPrefixToString(const KadKeyPrefix& kadkey_prefix);
std::string KadKeyNidToString(const KadKeyNid& kadkey_nid);
std::string GetNidFromXid(const std::string& xid);
bool IsBroadcastAddr(const std::string& xid);
KadKey CreateBroadcastAddr(const KadKey& other);
```

+ 用于把前缀/NID 转字符串、从 xid 取 NID、判断是否为广播地址及创建广播地址等。

---

## 6. 日志（可选）
若需统一日志行为，可实现 `cubenet::Logger` 并通过 `LogUtil::SetLogger` 注入：

```cpp
#include "include/cubenet/log/logging.h"

class MyLogger : public cubenet::Logger {
    // 实现 log_trace, log_debug, log_info, log_warn, log_error, log_fatal, log_level
};
cubenet::LogUtil::SetLogger(std::make_shared<MyLogger>());
```

不设置时，库内可能使用默认或空日志实现。

---

## 7. 配置说明（与 API 配合）
+ 初始化使用 **JSON**：要么从文件（`Initialize`），要么从字符串（`InitializeWithContent`）。
+ 配置根下需有 `cubenet.p2p`，常见字段包括：
    - `nid`、`host`（本机监听）、`seeds`（种子节点）
    - `private_key_file` / `key_passwd`、`noise_cipher_suite`
    - `handler_thread_cnt`、`worker_thread_cnt`、`inner_worker_thread_cnt`
    - `routing_options`（mesh、findnode、ping 等）
    - `broadcast_options`、`unicast_options`、`memory_options` 等

完整示例见工程内 `conf/cubenet.conf`。  
若启用管理/运维能力，还会在配置中增加 HTTP/HTTPS 管理服务（由库内部根据配置启动，对外为 HTTP 接口，非本 C++ API 文档范围）。

---

## 8. 简单接入示例
```cpp
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/common/struct_define.h"

void OnMessage(const cubenet::KadKeyPrefix& kadkey_prefix,
               const cubenet::bytes& src_nid,
               std::shared_ptr<cubenet::bytes> raw_data) {
    (void)kadkey_prefix;
    (void)src_nid;
    (void)raw_data;
    // 处理 raw_data
}

int main() {
    auto p2p = std::make_shared<cubenet::P2pNetwork>();
    p2p->RegisterMessageHandler(OnMessage);
    if (!p2p->Initialize("/path/to/cubenet.conf")) return -1;
    if (!p2p->Startup()) return -1;

    cubenet::KadKeyPrefix prefix = cubenet::DefaultKadKeyPrefix;
    cubenet::NodeDetail seed("...nid...", "127.0.0.1", 19000);
    p2p->AddNetwork(prefix, {seed});

    auto msg = std::make_shared<cubenet::bytes>(...);
    cubenet::bytes dest_nid(32, 0);  // 目标 NID
    uint32_t ret = p2p->SendMessage(prefix, dest_nid, msg);

    // ...
    p2p->Shutdown();
    return 0;
}
```

---

## 9. 附录：头文件与依赖
| 头文件 | 用途 |
| --- | --- |
| `include/cubenet/p2p_network/p2p_network.h` | P2pNetwork 类 |
| `include/cubenet/utils/p2p_utils.h` | MessageHandlerFunc、工具函数 |
| `include/cubenet/utils/p2p_utils_struct.h` | NodeDetail、KadKey、CubeErrorCode 等 |
| `include/cubenet/common/struct_define.h` | P2pContext、CubeInfo、配置相关结构体 |
| `include/cubenet/common/type_define.h` | bytes 等类型（被 struct_define 等引用） |
| `include/cubenet/common/const_define.h` | 常量 |


编译与链接需依赖 Boost（如 asio、filesystem、property_tree）、以及工程内已使用的加解密/网络库（按构建系统配置）。



