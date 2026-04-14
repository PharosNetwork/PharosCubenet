

本文档基于代码分析，详细说明 CubeNet P2P 网络的配置文件 `cubenet.conf` 的各项参数、类型、默认值及作用。

## 配置文件概览
```json
{
  "cubenet": {
    "p2p": {
      "nid": "3036616166626432383738303036343564643562336530316436356334343837",
      "host": [...],
      "seeds": [...],
      "key_passwd": "123abc",
      "private_key_file": "../certs/server_l7.key",
      "secret": {...},
      "noise_cipher_suite": {...},
      "disable_tls_cert": false,
      "loadcache_nodes": true,
      "enable_compress": false,
      "compress_size_limit": 1024,
      "compress_type": "snappy",
      "connect_timeout": 5000,
      "connect_direction_limit": false,
      "max_message_size": 16777216,
      "cert_crl_file": "",
      "handler_thread_cnt": 2,
      "worker_thread_cnt": 2,
      "inner_worker_thread_cnt": 2,
      "memory_options": {...},
      "alive_check_options": {...},
      "routing_options": {...},
      "unicast_options": {...},
      "broadcast_options": {...},
      "connection_options": {...},
      "extra": {...}
    },
    "admin": {...},
    "metrics": {...}
  }
}
```

> **注意**：`nid`、`key_passwd`、`private_key_file`、`private_key_content`、`verification_info`、`tcp_port` 等参数也可以通过 `InitializeWithContent` API 的参数传入，无需在配置文件中设置。
>

---

## P2P 配置部分
P2P 部分是 CubeNet 配置的核心，包含节点标识、网络监听、种子节点、传输参数、路由策略等所有 P2P 网络相关配置。

### 基本参数
| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.nid | string | - | optional* | 节点唯一标识符，hex编码64字符。*备注：若未通过API传入则必须在配置文件提供 |
| cubenet.p2p.key_passwd | string | - | optional | TLS私钥文件的解密密码，可通过API传入 |
| cubenet.p2p.private_key_file | string | - | optional | noise_tcp协议使用的私钥文件路径，可通过API传入 |
| cubenet.p2p.loadcache_nodes | bool | - | optional | 启动时是否读取持久化的节点缓存文件 |
| cubenet.p2p.disable_tls_cert | bool | false | optional | 是否跳过TLS证书校验以兼容不同CA |
| cubenet.p2p.connect_timeout | uint32_t | - | optional | 连接建立和会话初始化的最大等待时间（来自transport层默认值） |
| cubenet.p2p.connect_direction_limit | bool | false | optional | 开启时限制只能单向连接避免双向连接冲突 |
| cubenet.p2p.max_message_size | uint64_t | 16777216 | optional | 单条消息最大字节数限制，防止内存问题 |
| cubenet.p2p.cert_crl_file | string | "" | optional | 证书吊销列表文件路径 |
| cubenet.p2p.handler_thread_cnt | uint32_t | - | optional | socket连接处理线程数，由transport层设置 |
| cubenet.p2p.worker_thread_cnt | uint32_t | - | optional | 消息处理工作线程数，由transport层设置 |
| cubenet.p2p.inner_worker_thread_cnt | uint32_t | - | optional | 内部消息处理线程数，由transport层设置 |
| cubenet.p2p.enable_compress | bool | - | optional | 是否启用消息压缩以减少网络传输开销，由transport层设置 |
| cubenet.p2p.compress_size_limit | uint32_t | - | optional | 消息超过此大小时才进行压缩，由transport层设置 |
| cubenet.p2p.compress_type | string | - | optional | 压缩算法类型，支持zlib/snappy，由transport层设置 |


### Host 配置（本地监听地址）
Host 配置定义了本地节点的监听信息，支持配置多个监听地址实现多协议支持。若配置文件中不提供或tcp_port参数不为0，会使用默认值。

```json
  "host": [
    {
      "protocol": "ssl",
      "ip": "0.0.0.0",
      "port": 18230,
      "public_address": [
        {
          "ip": "example.com",
          "port": 18230
        }
      ]
    },
    {
      "protocol": "noise_tcp",
      "ip": "0.0.0.0",
      "port": 19330
    }
  ]
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.host[].protocol | string | "noise_tcp" | optional | 监听协议：ssl/tcp/ltp/noise_tcp。默认使用noise_tcp |
| cubenet.p2p.host[].ip | string | "0.0.0.0" | optional | 本地监听IP地址，支持IPv4/IPv6。默认0.0.0.0 |
| cubenet.p2p.host[].port | uint16_t | 19000 | optional | 本地监听端口号。默认19000 |
| cubenet.p2p.host[i].public_address[].ip | string | - | optional | 节点对外暴露使用的域名或IP地址 |
| cubenet.p2p.host[i].public_address[].port | uint16_t | - | optional | 节点对外暴露的端口号 |


### Seeds 配置（种子节点）
种子节点用于新节点加入网络时的初始连接。若配置文件中不提供或通过API的AddNodeList传入，则不使用配置文件中的值。

```json
  "seeds": [
    {
      "protocol": "ssl",
      "ip": "127.0.0.1",
      "port": 18230,
      "nid": "3036616166626432383738303036343564643562336530316436356334343665"
    }
  ]
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.seeds[].protocol | string | - | optional | 种子节点使用的协议类型。NodeEndPoint构造默认kTLS=1 |
| cubenet.p2p.seeds[].ip | string | - | optional | 种子节点IP地址。若提供种子则必须 |
| cubenet.p2p.seeds[].port | uint16_t | - | optional | 种子节点监听端口。若提供种子则必须 |
| cubenet.p2p.seeds[].nid | string | "" | optional | 种子节点ID，hex编码用于验证节点身份。若提供种子则必须（默认空值用于匹配检查） |


---

### TLS 配置（secret）
TLS 配置用于 SSL/TLS 协议的加密通信。配置文件解析不直接处理这些字段，但在使用TLS通信时需要提供。

```json
  "secret": {
    "ca_cert_file": "../certs/ca.crt",
    "cert_file": "../certs/server.crt",
    "key_file": "../certs/server.key"
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.secret.ca_cert_file | string | "" | optional | CA根证书文件路径，用于验证对端证书 |
| cubenet.p2p.secret.cert_file | string | "" | optional | 本地TLS证书文件路径，发送给对端验证 |
| cubenet.p2p.secret.key_file | string | "" | optional | 本地TLS私钥文件路径，使用key_passwd解密 |


---

### Noise Cipher Suite 配置
Noise 协议加密套件配置（用于 noise_tcp 协议）。配置文件解析不直接处理这些字段，但在使用noise_tcp时需要根据默认配置来设置。

```json
  "noise_cipher_suite": {
    "dh": "X25519",
    "hash": "SHA256",
    "aead": "ChaCha20Poly1305"
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.noise_cipher_suite.dh | string | X25519 | optional | 密钥交换算法，用于握手阶段密钥协商。来自常量DEFAULT_NOISE_CIPHER_SUITE_DH |
| cubenet.p2p.noise_cipher_suite.hash | string | SHA256 | optional | 哈希算法，用于数据完整性校验。来自常量DEFAULT_NOISE_CIPHER_SUITE_HASH |
| cubenet.p2p.noise_cipher_suite.aead | string | ChaCha20Poly1305 | optional | 带关联数据的认证加密算法。来自常量DEFAULT_NOISE_CIPHER_SUITE_AEAD |


---

### Memory Options（内存选项）
内存管理相关配置，控制系统内存使用量。若不提供则使用结构体初始化的默认值。

```json
  "memory_options": {
    "max_mem_limit": 0,
    "min_one_channel_mem_limit": 0,
    "min_one_channel_mem_limit_step_percentage": 90,
    "read_mem_limit_percentage": 10
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.memory_options.max_mem_limit | uint64_t | 0 | optional | 总内存上限，0表示不限制。来自常量DEFAULT_MAX_MEM_LIMIT |
| cubenet.p2p.memory_options.min_one_channel_mem_limit | uint32_t | 0 | optional | 单通道最小内存限制，0表示不限制。来自常量DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT |
| cubenet.p2p.memory_options.min_one_channel_mem_limit_step_percentage | uint32_t | 90 | optional | 内存分配步进百分比（范围50-99）。来自常量DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT_STEP_PERCENTAGE |
| cubenet.p2p.memory_options.read_mem_limit_percentage | uint32_t | 10 | optional | 读操作内存限制百分比（范围1-90）。来自常量DEFAULT_READ_MEM_LIMIT_PERCENTAGE |


---

### Alive Check Options（存活检查选项）
线程存活检测和死锁检查配置，保障系统稳定运行。若不提供则使用结构体初始化的默认值。

```json
  "alive_check_options": {
    "alive_check_interval": 30000,
    "deadlock_check": 180000
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.alive_check_options.alive_check_interval | uint32_t | 30000 | optional | 工作线程存活检查间隔，默认30秒。来自常量DEFAULT_ALIVE_CHECK_INTERVAL_MS |
| cubenet.p2p.alive_check_options.deadlock_check | uint32_t | 180000 | optional | 线程死锁检测阈值，超时则判定死锁。来自常量DEFAULT_DEADLOCK_CHECK_MS |


---

### Routing Options（路由配置选项）
路由表管理和节点发现相关配置，维护网络拓扑和路由信息。若不提供则使用结构体初始化的默认值。

```json
  "routing_options": {
    "mesh": "partial",
    "bootstrap_interval": 2000,
    "findnode_interval": 3000,
    "find_node_policy": 1,
    "findnode_limit_size": 30,
    "pingnode_interval": 5000,
    "pingnode_begin_wait": 10,
    "pingnode_wait_max_cnt": 100,
    "routing_exchange_interval": 2000,
    "routing_calculate_interval": 2000,
    "routing_check_dijkstra_interval": 20000,
    "max_in_degree_nodes": 300,
    "max_out_degree_nodes": 300,
    "find_nodes_step_size": 64,
    "update_endpoint_node_size": 16,
    "boot_max_nodes": 8,
    "max_hop_num": 5,
    "neighbor_check_interval": 55000,
    "neighbor_check_expire_time": 5000
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.routing_options.mesh | string | partial | optional | 组网模式：partial部分连接/full全连接（连接管理覆盖此设置）。来自枚举初始值kPartialMesh |
| cubenet.p2p.routing_options.bootstrap_interval | uint32_t | 2000 | optional | 节点加入网络的重试频率，默认2秒。来自常量DEFAULT_BOOTSTRAP_INTERVAL_MS |
| cubenet.p2p.routing_options.findnode_interval | uint32_t | 3000 | optional | 定期发FindNode发现新节点，默认3秒。来自常量DEFAULT_FINDNODE_INTERVAL_MS |
| cubenet.p2p.routing_options.find_node_policy | uint32_t | 1 | optional | 节点发现策略：0-最近/1-普通/2-限制。来自枚举初始值kFindNodeNormal |
| cubenet.p2p.routing_options.findnode_limit_size | uint32_t | 30 | optional | FindNode响应最大节点数，防止返回过多。来自常量DEFAULT_FINDNODE_LIMIT_SIZE |
| cubenet.p2p.routing_options.pingnode_interval | uint32_t | 5000 | optional | 定期ping邻居检测连接状态，默认5秒。来自常量DEFAULT_PINGNODE_INTERVAL_MS |
| cubenet.p2p.routing_options.pingnode_begin_wait | uint32_t | 10 | optional | 连续ping次数后开始暂停等待。来自常量PINGNODE_BEGIN_WAIT |
| cubenet.p2p.routing_options.pingnode_wait_max_cnt | uint32_t | 100 | optional | 等待该次数后继续ping邻居。来自常量PINGNODE_WAIT_MAX_CNT |
| cubenet.p2p.routing_options.routing_exchange_interval | uint32_t | 2000 | optional | 定期与邻居同步路由表，默认2秒。来自常量DEFAULT_ROUTING_EXCHANGE_INTERVAL_MS |
| cubenet.p2p.routing_options.routing_calculate_interval | uint32_t | 2000 | optional | 定期重新计算最短路径树，默认2秒。来自常量DEFAULT_ROUTING_CALCULATE_INTERVAL_MS |
| cubenet.p2p.routing_options.routing_check_dijkstra_interval | uint32_t | 20000 | optional | Dijkstra表检查间隔，发现缺失边。来自常量DEFAULT_ROUTING_CHECK_DIJKSTRA_INTERVAL_MS |
| cubenet.p2p.routing_options.max_in_degree_nodes | uint32_t | 300 | optional | 最大入度数，限制连入此节点的数量。来自常量MAX_IN_DEGREE_NODES |
| cubenet.p2p.routing_options.max_out_degree_nodes | uint32_t | 300 | optional | 最大出度数，限制此节点外连的数量。来自常量MAX_OUT_DEGREE_NODES |
| cubenet.p2p.routing_options.find_nodes_step_size | uint32_t | 64 | optional | FindNode响应每批返回的节点数量。来自常量FIND_NODES_STEP_SIZE |
| cubenet.p2p.routing_options.update_endpoint_node_size | uint32_t | 16 | optional | 响应FindNode时从布隆过滤器筛选的节点数。来自常量UPDATE_ENDPOINT_NODE_SIZE |
| cubenet.p2p.routing_options.boot_max_nodes | uint32_t | 8 | optional | Bootstrap时作为种子节点的最大个数。来自常量BOOT_MAX_NODES |
| cubenet.p2p.routing_options.max_hop_num | uint32_t | 5 | optional | 消息转发的最大跳数限制。来自常量MAX_HOP_NUM |
| cubenet.p2p.routing_options.neighbor_check_interval | uint32_t | 55000 | optional | 邻居检查间隔，发送请求验证存活。来自常量DEFAULT_NEIGHBOR_CHECK_INTERVAL_MS |
| cubenet.p2p.routing_options.neighbor_check_expire_time | uint32_t | 5000 | optional | 邻居未响应的超时时间，默认5秒。来自常量DEFAULT_NEIGHBOR_CHECK_EXPIRE_TIME_MS |


---

### Broadcast Options（广播配置选项）
广播策略配置，支持多种广播模式控制消息转发行为。若不提供则使用结构体初始化的默认值。

```json
  "broadcast_options": {
    "strategy": "spt",
    "simple": {
      "next_relay_num": 8,
      "bloom_filter_element_num": 100,
      "bloom_filter_false_positive_rate": 0.01
    },
    "spt": {
    },
    "multicast": {
      "relay_repeat_count": 1
    },
    "erasure_code_shard": {
      "data_shards": 4,
      "parity_shards": 4,
      "shard_threshold_bytes": 102400,
      "weight_aware": true,
      "redundancy_ratio_min": 1.5,
      "redundancy_ratio_max": 3.0
    }
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.broadcast_options.strategy | string | - | optional | 广播策略：`spt` / `simple` / `multicast` / **`erasure-code-shard`**（纠删码分片两跳广播）。无效策略时解析会告警 |
| cubenet.p2p.broadcast_options.simple.next_relay_num | uint32_t | 8 | optional | Simple策略下一层中继节点个数。来自常量SIMPLE_BROADCAST_NEXT_RELAY_NUM |
| cubenet.p2p.broadcast_options.simple.bloom_filter_element_num | uint32_t | 100 | optional | BloomFilter元素数量，用于避免重复转发。来自常量BLOOM_FILTER_ELEMENT_NUM |
| cubenet.p2p.broadcast_options.simple.bloom_filter_false_positive_rate | double | 0.01 | optional | BloomFilter误判率，控制过滤器精度大小。来自常量BLOOM_FILTER_FALSE_POSITIVE_RATE |
| cubenet.p2p.broadcast_options.multicast.relay_repeat_count | uint32_t | 1 | optional | 每个目标节点分配给多少邻居节点转发。来自常量DEFAULT_RELAY_REPEAT_COUNT |
| cubenet.p2p.broadcast_options.erasure_code_shard.data_shards | uint32_t | 4 | optional | RS 数据片数 **k**（与 ISA-L Cauchy RS 一致；需满足 k+m≤255） |
| cubenet.p2p.broadcast_options.erasure_code_shard.parity_shards | uint32_t | 4 | optional | RS 校验片数 **m**；总片数 n=k+m |
| cubenet.p2p.broadcast_options.erasure_code_shard.shard_threshold_bytes | uint64_t | 102400 | optional | 明文小于该字节则**不**走纠删，回退为 `simple` 广播 |
| cubenet.p2p.broadcast_options.erasure_code_shard.threshold | uint32_t | - | optional | 与 `shard_threshold_bytes` 二选一（历史别名，解析为 `uint64_t`） |
| cubenet.p2p.broadcast_options.erasure_code_shard.weight_aware | bool | true | optional | 第一跳按邻居 **1/srtt** 权重分配分片目标；`false` 时近似均分 |
| cubenet.p2p.broadcast_options.erasure_code_shard.redundancy_ratio_min / max | double | 1.5 / 3.0 | optional | 冗余系数建议范围（当前实现主要作配置占位，便于运维对齐 design） |

**纠删分片广播补充**（与 `docs`/`specs` 设计一致）：

- 载荷为 **v1 二进制线格式**（魔数 `EC C0 5E ED`）：含 `msg_id`、`shard_index`、`data_shards`、`total_shards`、`original_len`、Merkle **root**、变长 **merkle_path**、分片 **payload**；每片 `H(Si)` 为 Merkle 叶。
- **SSZ**：`SszGossip` 可选字段 **`erasure_shard_meta`**（`SszErasureShardGossipMeta`），由发送侧根据同一片线格式填充，便于观测与对账；**校验与重组仍以 `TransportMessage.msg` 线格式为准**。若 SSZ 与线格式不一致，接收侧记告警并继续按线格式处理。
- **第一跳**：各分片 **单播**至分配节点；**第二跳**：仅当节点注册了 `RegisterErasureCodeShardHandler` 且回调返回 **0** 时，将该 `msg_id` 下已校验分片按片做 **广播中继**（`gossip_type` 仍为纠删类型）。可用 **`UnregisterErasureCodeShardHandler`** 按 `msg_type` 移除回调。
- **指标**（Cetina 名称）：`cubenet_erasure_shard_sent_num`、`cubenet_erasure_shard_recv_valid_num`、`cubenet_erasure_shard_wire_parse_fail_num`、`cubenet_erasure_shard_merkle_fail_num`、`cubenet_erasure_shard_meta_mismatch_num`、`cubenet_erasure_shard_decode_success_num`、`cubenet_erasure_shard_decode_fail_num`、`cubenet_erasure_shard_second_hop_relay_num`、`cubenet_erasure_shard_group_evicted_num`、`cubenet_erasure_shard_decode_latency_us`（直方图，微秒）。
- **构建依赖**：`//src/gossip:gossip` 依赖 Bazel 拉取的 **Intel ISA-L 最小 EC 目标**（见 `third_party/isa_l/README.md`）；无该依赖时对应 Bazel 目标无法链接成功。
- **集成测**：`test/test_p2p_network` 中 `P2pNetworkTestsErasureCodeShardBroadcastTcp` 复用多节点夹具；可通过环境变量 **`CUBENET_SKIP_ERASURE_SHARD_NET_TEST`** 跳过（慢测 / 不稳定网络环境）。

---

### Unicast Options（单播配置选项）
单播路由策略配置，决定点到点消息的路由选择。若不提供则使用结构体初始化的默认值。

```json
  "unicast_options": {
    "strategy": "spt"
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.unicast_options.strategy | string | - | optional | 单播策略：spt最短路径/bfs1/bfs2/bfs3。配置解析代码会在找不到有效策略时警告但不会使用无默认值 |


---

### Connection Options（连接管理选项）
连接管理、心跳检测、黑名单等配置。这是连接管理的核心配置。若不提供则使用结构体初始化的默认值。

```json
  "connection_options": {
    "heartbeat_interval": 3000,
    "heartbeat_lost_count": 3,
    "connection_check_interval": 5000,
    "max_connect_retry_count": 10,
    "check_srtt_interval": 3000,
    "metric_network_interval": 5000,
    "srtt_policy": 0,
    "max_priority": 3,
    "enable_dropnode": true,
    "black_list_expire_time": 300000,
    "prefer_keep_connect_seeds": true,
    "max_find_node_ip_cnt": 16,
    "get_remote_ip_from_connection": 1,
    "ignore_seeds": 0,
    "blacklists": [
      "3036616166626432383738303036343564643562336530316436356334398017"
    ],
    "network_access_verify": true,
    "max_client_connection_size": 2,
    "max_server_connection_size": 2,
    "max_connection_factor": 1,
    "zombiesession_options": {
      "zombie_action": 0,
      "max_session_idle_time": 300000,
      "all_stat_session_check_interval": 360000
    },
    "version": {
      "app_version": "2.6.19",
      "spec_version": 0
    }
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.connection_options.heartbeat_interval | uint32_t | 3000 | optional | 心跳间隔，定期发送心跳检测连接存活。来自常量DEFAULT_HEARTBEAT_INTERVAL_MS |
| cubenet.p2p.connection_options.heartbeat_lost_count | uint32_t | 3 | optional | 连续丢失心跳次数阈值，超过则断开。来自常量DEFAULT_HEARTBEAT_LOST_COUNT |
| cubenet.p2p.connection_options.connection_check_interval | uint32_t | 5000 | optional | 检查等待中连接状态并重连的间隔。来自常量DEFAULT_CONNECTION_CHECK_INTERVAL_MS |
| cubenet.p2p.connection_options.max_connect_retry_count | uint32_t | 10 | optional | 节点连接失败后的最大重试次数。来自常量DEFAULT_MAX_CONNECT_RETRY_COUNT |
| cubenet.p2p.connection_options.check_srtt_interval | uint32_t | 3000 | optional | 定期更新节点SRTT用于路由决策。来自常量DEFAULT_CHECK_SRTT_INTERVAL_MS |
| cubenet.p2p.connection_options.metric_network_interval | uint32_t | 5000 | optional | 网络指标上报到监控系统的间隔。来自常量DEFAULT_METRIC_NETWORK_INTERVAL_MS |
| cubenet.p2p.connection_options.srtt_policy | uint8_t | 0 | optional | SRTT策略：0-关闭/1-按RTT排序/2-防分区。来自枚举初始值kSRttPolicyClose |
| cubenet.p2p.connection_options.max_priority | uint32_t | 3 | optional | 最大消息优先级，控制消息发送范围。来自枚举初始值kLEVEL3 |
| cubenet.p2p.connection_options.enable_dropnode | bool | true | optional | 连接失败时是否发送消息通知对端断开。来自结构体初始化值true |
| cubenet.p2p.connection_options.black_list_expire_time | uint32_t | 300000 | optional | 节点从黑名单自动移出的过期时间。来自常量DEFAULT_BLACK_LIST_EXPIRE_TIME_MS |
| cubenet.p2p.connection_options.prefer_keep_connect_seeds | bool | true | optional | 是否优先保持与种子节点的稳定连接。来自结构体初始化值true |
| cubenet.p2p.connection_options.max_find_node_ip_cnt | uint32_t | 16 | optional | FindNode时最大IP去重数量，防止同IP过多。来自常量DEFAULT_MAX_FIND_NODE_IP_CNT |
| cubenet.p2p.connection_options.get_remote_ip_from_connection | uint32_t | 1 | optional | 是否从活跃连接中获取远程节点IP地址。来自枚举初始值kGetIpFromConnectionOn |
| cubenet.p2p.connection_options.ignore_seeds | uint32_t | 0 | optional | 忽略种子节点：0-不忽略/1-忽略应用层。来自枚举初始值kIgnoreNothing |
| cubenet.p2p.connection_options.blacklists[] | string[] | [] | optional | 禁止连接的节点ID列表，hex编码。来自结构体初始化空集合 |
| cubenet.p2p.connection_options.network_access_verify | bool | true | optional | 是否验证节点有权限访问网络。来自结构体初始化值true |
| cubenet.p2p.connection_options.max_client_connection_size | uint32_t | 2 | optional | 客户端角色连接数上限。来自常量DEFAULT_MAX_CLIENT_CONNECTION_SIZE |
| cubenet.p2p.connection_options.max_server_connection_size | uint32_t | 2 | optional | 服务端角色连接数上限。来自常量DEFAULT_MAX_SERVER_CONNECTION_SIZE |
| cubenet.p2p.connection_options.max_connection_factor | uint32_t | 1 | optional | 连接总数乘数因子，放大整体容量。来自常量DEFAULT_MAX_CONNECTION_FACTOR |


#### Zombie Session Options（僵尸会话检测选项）
```json
  "zombiesession_options": {
    "zombie_action": 0,
    "max_session_idle_time": 300000,
    "all_stat_session_check_interval": 360000
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.connection_options.zombiesession_options.zombie_action | uint32_t | 0 | optional | 僵尸会话策略：0-禁用/1-仅统计/2-清理。来自枚举初始值kDisabled |
| cubenet.p2p.connection_options.zombiesession_options.max_session_idle_time | uint32_t | 300000 | optional | 会话空闲超过此值判定为僵尸会话。来自常量DEFAULT_MAX_SESSION_IDLE_TIME_MS（5分钟） |
| cubenet.p2p.connection_options.zombiesession_options.all_stat_session_check_interval | uint32_t | 360000 | optional | 僵尸会话检查间隔，定期扫描清理。来自常量DEFAULT_ALL_STAT_SESSION_CHECK_INTERVAL_MS（6分钟） |


#### Version（版本信息）
```json
  "version": {
    "app_version": "2.6.19",
    "spec_version": 0
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.connection_options.version.app_version | string | "2.6.19" | optional | 应用版本号，用于兼容性检查。来自常量DEFAULT_APP_VERSION |
| cubenet.p2p.connection_options.version.spec_version | uint32_t | 0 | optional | 协议规范版本号。来自结构体初始化值0 |


---

### Extra Options（扩展配置选项）
其他扩展配置项。若不提供则使用结构体初始化的默认值。

```json
  "extra": {
    "pubkey_nid_verify": true
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.p2p.extra.pubkey_nid_verify | bool | true | optional | 是否验证公钥与节点ID的对应关系。来自结构体初始化值true |


---

## Admin 配置部分
Admin 部分定义了管理模块和 HTTP 服务器配置。

```json
  "admin": {
    "permit_remote_debug": false,
    "permit_remote_query": false,
    "cube_data_server": {
      "ip": "127.0.0.1",
      "port": 8864
    },
    "http_server": [
      {
        "status": true,
        "server_ip": "0.0.0.0",
        "server_port": 48080
      },
      {
        "status": false,
        "server_ip": "0.0.0.0",
        "server_port": 4433,
        "server_cert": "../certs/https_server.crt",
        "server_key": "../certs/https_server.key"
      }
    ]
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.admin.permit_remote_debug | bool | false | optional | 是否允许远程HTTP调试接口调用。来自默认初始化 |
| cubenet.admin.permit_remote_query | bool | false | optional | 是否允许远程HTTP查询接口调用。来自默认初始化 |
| cubenet.admin.cube_data_server.ip | string | "127.0.0.1" | optional | CubeData服务IP地址或域名。来自默认初始化 |
| cubenet.admin.cube_data_server.port | uint16_t | 8864 | optional | CubeData服务监听端口。来自默认初始化 |
| cubenet.admin.http_server[i].status | bool | - | optional | HTTP服务器是否启用监听。结构体中未设默认值 |
| cubenet.admin.http_server[i].server_ip | string | "127.0.0.1" | optional | HTTP服务器监听地址。来自常量DEFAULT_HTTP_SERVER_IP |
| cubenet.admin.http_server[i].server_port | uint16_t | 48080 | optional | HTTP服务器监听端口。来自常量DEFAULT_HTTP_SERVER_PORT |
| cubenet.admin.http_server[i].server_cert | string | "" | optional | HTTPS服务器证书文件路径。无默认值 |
| cubenet.admin.http_server[i].server_key | string | "" | optional | HTTPS服务器私钥文件路径。无默认值 |


---

## Metrics 配置部分
Metrics 部分配置监控指标上报。

```json
  "metrics": {
    "cetina_enable": false,
    "cetina_job_name": "cubenet_test",
    "cetina_remote_host": "xxxx"
  }
```

| 参数路径 | 参数类型 | 默认值 | 必填 | 说明 |
| --- | --- | --- | --- | --- |
| cubenet.metrics.cetina_enable | bool | false | optional | 是否启用Cetina监控指标上报。来自常量DEFAULT_METRIC_ENABLE |
| cubenet.metrics.cetina_job_name | string | "cubenet_test" | optional | 监控任务名称，用于标识数据来源。来自常量DEFAULT_METRIC_JOB_NAME |
| cubenet.metrics.cetina_remote_host | string | "" | optional | 监控服务器地址，指标上报的目标。来自常量DEFAULT_METRIC_REMOTE_HOST |


---

## 附录
### 网络类型枚举
| 值 | 枚举名 | 说明 |
| --- | --- | --- |
| 0 | kTCP | TCP协议 |
| 1 | kTLS | TLS协议 |
| 2 | kLTP | LTP协议（已不支持） |
| 3 | kKCP | KCP协议 |
| 4 | kHTTP | HTTP协议 |
| 5 | kHTTPS | HTTPS协议 |
| 6 | kNOISETCP | Noise over TCP协议 |


### 网络优先级枚举
| 值 | 枚举名 | 说明 |
| --- | --- | --- |
| 0 | kLEVEL0 | 优先级0 |
| 1 | kLEVEL1 | 优先级1 |
| 2 | kLEVEL2 | 优先级2 |
| 3 | kLEVEL3 | 优先级3 |


### SRTT策略枚举
| 值 | 枚举名 | 说明 |
| --- | --- | --- |
| 0 | kSRttPolicyClose | 关闭SRTT策略 |
| 1 | kSRttPolicyOrder | 按SRTT排序选择节点 |
| 2 | kSRttPolicyCluster | 按SRTT排序+集群策略 |


### 忽略种子节点策略枚举
| 值 | 枚举名 | 说明 |
| --- | --- | --- |
| 0 | kIgnoreNothing | 不忽略种子节点 |
| 1 | kIgnoreSeedsFromApp | 忽略应用层传入的种子节点 |
| 2 | kIgnoreSeedsFromConfig | 忽略配置文件中的种子节点 |


### FindNode策略枚举
| 值 | 枚举名 | 说明 |
| --- | --- | --- |
| 0 | kFindNodeClose | 选择距离最近的节点 |
| 1 | kFindNodeNormal | 普通选择策略 |
| 2 | kFindNodeLimitSize | 限制返回节点数量的策略 |


### 僵尸会话处理策略枚举
| 值 | 枚举名 | 说明 |
| --- | --- | --- |
| 0 | kDisabled | 禁用僵尸会话检测 |
| 1 | kOnlyStat | 仅统计僵尸会话，不清理 |
| 2 | kStatAndClean | 统计并自动清理僵尸会话 |


### 地址类型枚举
| 值 | 枚举名 | 说明 |
| --- | --- | --- |
| 0 | kIPV4 | IPv4地址 |
| 1 | kIPV6 | IPv6地址 |
| 2 | kDOMAIN | 域名地址 |


### 重要说明
1. **API 传入参数**：`InitializeWithContent` 方法允许通过 API 参数覆盖配置文件中的以下参数：
    - `network_id`（默认 0）
    - `verification_info`（默认 ""）
    - `private_key_file`（默认 ""）
    - `private_key_content`（默认 ""）
    - `key_passwd`（默认 ""）
    - `nid`（若不提供则必须从配置文件读取）
    - `tcp_port`（默认 0，若为0则使用配置文件或默认值19000）
2. **配置文件必填项**：严格来说，配置文件中唯一真正 必填（但不支持默认值）的参数只有当不通过API传入时才必须提供：
    - `nid`：若不通过 API 传入，则必须在配置文件中存在
3. **所有其他参数都是可选的**：它们都在代码中使用 `get_optional` 进行读取，若配置文件中不存在则使用结构体定义的默认值。
4. **默认值来源**：
    - 大部分默认值来自常量定义（如 `DEFAULT_HEARTBEAT_INTERVAL_MS = 3000`）
    - 部分默认值来自结构体初始化的枚举常量（如 `kPartialMesh`, `kLEVEL3`, `true`）
    - 部分参数没有默认值（如 `broadcast_options.strategy`, `unicast_options.strategy`），需要在配置文件中提供

---


