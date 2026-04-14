# CubeNet Configuration Guide

This document provides detailed explanation of all parameters, types, default values, and usage in the CubeNet P2P network configuration file `cubenet.conf` based on code analysis.

## Configuration File Overview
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

> **Note**: Parameters like `nid`, `key_passwd`, `private_key_file`, `private_key_content`, `verification_info`, `tcp_port` can also be passed via the `InitializeWithContent` API parameters, rather than being set in the configuration file.
>

---

## P2P Configuration Section
The P2P section is the core of CubeNet configuration, containing all P2P network related settings including node identification, network listening, seed nodes, transport parameters, and routing strategies.

### Basic Parameters
| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.nid | string | - | optional* | Node unique identifier, hex-encoded 64 characters. *Note: Required in config file if not passed via API |
| cubenet.p2p.key_passwd | string | - | optional | Decryption password for TLS private key file, can be passed via API |
| cubenet.p2p.private_key_file | string | - | optional | Private key file path for noise_tcp protocol, can be passed via API |
| cubenet.p2p.loadcache_nodes | bool | - | optional | Whether to read persisted node cache file at startup |
| cubenet.p2p.disable_tls_cert | bool | false | optional | Whether to skip TLS certificate verification for CA compatibility |
| cubenet.p2p.connect_timeout | uint32_t | - | optional | Maximum wait time for connection establishment and session initialization (from transport layer default) |
| cubenet.p2p.connect_direction_limit | bool | false | optional | When enabled, restricts to one-way connections to avoid bidirectional connection conflicts |
| cubenet.p2p.max_message_size | uint64_t | 16777216 | optional | Maximum byte size limit for a single message to prevent memory issues |
| cubenet.p2p.cert_crl_file | string | "" | optional | Certificate revocation list file path |
| cubenet.p2p.handler_thread_cnt | uint32_t | - | optional | Number of socket connection handling threads, set by transport layer |
| cubenet.p2p.worker_thread_cnt | uint32_t | - | optional | Number of message processing worker threads, set by transport layer |
| cubenet.p2p.inner_worker_thread_cnt | uint32_t | - | optional | Number of internal message processing threads, set by transport layer |
| cubenet.p2p.enable_compress | bool | - | optional | Whether to enable message compression to reduce network transfer overhead, set by transport layer |
| cubenet.p2p.compress_size_limit | uint32_t | - | optional | Message size threshold for compression, set by transport layer |
| cubenet.p2p.compress_type | string | - | optional | Compression algorithm type, supports zlib/snappy, set by transport layer |


### Host Configuration (Local Listening Address)
Host configuration defines the local node's listening information, supporting multiple listen addresses for multi-protocol support. If not provided in config file or tcp_port is not 0, default values will be used.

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

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.host[].protocol | string | "noise_tcp" | optional | Listening protocol: ssl/tcp/ltp/noise_tcp. Default is noise_tcp |
| cubenet.p2p.host[].ip | string | "0.0.0.0" | optional | Local listening IP address, supports IPv4/IPv6. Default is 0.0.0.0 |
| cubenet.p2p.host[].port | uint16_t | 19000 | optional | Local listening port number. Default is 19000 |
| cubenet.p2p.host[i].public_address[].ip | string | - | optional | Domain or IP address exposed by the node externally |
| cubenet.p2p.host[i].public_address[].port | uint16_t | - | optional | Port exposed by the node externally |


### Seeds Configuration (Seed Nodes)
Seed nodes are used for initial connections when new nodes join the network. If not provided in config file or passed via API's AddNodeList, values from config file will not be used.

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

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.seeds[].protocol | string | - | optional | Protocol used by seed node. NodeEndPoint constructor defaults to kTLS=1 |
| cubenet.p2p.seeds[].ip | string | - | optional | Seed node IP address. Required if seed is provided |
| cubenet.p2p.seeds[].port | uint16_t | - | optional | Seed node listening port. Required if seed is provided |
| cubenet.p2p.seeds[].nid | string | "" | optional | Seed node ID, hex-encoded for node identity verification. Required if seed is provided (empty default for match check) |


---

### TLS Configuration (secret)
TLS configuration is used for SSL/TLS encrypted communication. These fields are not directly processed by config file parsing, but need to be provided when using TLS communication.

```json
  "secret": {
    "ca_cert_file": "../certs/ca.crt",
    "cert_file": "../certs/server.crt",
    "key_file": "../certs/server.key"
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.secret.ca_cert_file | string | "" | optional | CA root certificate file path for peer certificate verification |
| cubenet.p2p.secret.cert_file | string | "" | optional | Local TLS certificate file path, sent to peer for verification |
| cubenet.p2p.secret.key_file | string | "" | optional | Local TLS private key file path, decrypted using key_passwd |


---

### Noise Cipher Suite Configuration
Noise protocol cipher suite configuration (used for noise_tcp protocol). These fields are not directly processed by config file parsing, but need to be set according to default configuration when using noise_tcp.

```json
  "noise_cipher_suite": {
    "dh": "X25519",
    "hash": "SHA256",
    "aead": "ChaCha20Poly1305"
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.noise_cipher_suite.dh | string | X25519 | optional | Key exchange algorithm for handshake key negotiation. From constant DEFAULT_NOISE_CIPHER_SUITE_DH |
| cubenet.p2p.noise_cipher_suite.hash | string | SHA256 | optional | Hash algorithm for data integrity verification. From constant DEFAULT_NOISE_CIPHER_SUITE_HASH |
| cubenet.p2p.noise_cipher_suite.aead | string | ChaCha20Poly1305 | optional | Authenticated Encryption with Associated Data algorithm. From constant DEFAULT_NOISE_CIPHER_SUITE_AEAD |


---

### Memory Options
Memory management related configuration, controlling system memory usage. If not provided, default values from struct initialization are used.

```json
  "memory_options": {
    "max_mem_limit": 0,
    "min_one_channel_mem_limit": 0,
    "min_one_channel_mem_limit_step_percentage": 90,
    "read_mem_limit_percentage": 10
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.memory_options.max_mem_limit | uint64_t | 0 | optional | Total memory limit, 0 means unlimited. From constant DEFAULT_MAX_MEM_LIMIT |
| cubenet.p2p.memory_options.min_one_channel_mem_limit | uint32_t | 0 | optional | Minimum memory limit for single channel, 0 means unlimited. From constant DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT |
| cubenet.p2p.memory_options.min_one_channel_mem_limit_step_percentage | uint32_t | 90 | optional | Memory allocation step percentage (range 50-99). From constant DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT_STEP_PERCENTAGE |
| cubenet.p2p.memory_options.read_mem_limit_percentage | uint32_t | 10 | optional | Read operation memory limit percentage (range 1-90). From constant DEFAULT_READ_MEM_LIMIT_PERCENTAGE |


---

### Alive Check Options
Thread alive detection and deadlock check configuration to ensure system stability. If not provided, default values from struct initialization are used.

```json
  "alive_check_options": {
    "alive_check_interval": 30000,
    "deadlock_check": 180000
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.alive_check_options.alive_check_interval | uint32_t | 30000 | optional | Worker thread alive check interval, default 30 seconds. From constant DEFAULT_ALIVE_CHECK_INTERVAL_MS |
| cubenet.p2p.alive_check_options.deadlock_check | uint32_t | 180000 | optional | Thread deadlock detection threshold, timeout means deadlock. From constant DEFAULT_DEADLOCK_CHECK_MS |


---

### Routing Options
Routing table management and node discovery related configuration, maintaining network topology and routing information. If not provided, default values from struct initialization are used.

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

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.routing_options.mesh | string | partial | optional | Network mode: partial/full. Connection management overrides this setting. From enum initial value kPartialMesh |
| cubenet.p2p.routing_options.bootstrap_interval | uint32_t | 2000 | optional | Retry frequency for node joining network, default 2 seconds. From constant DEFAULT_BOOTSTRAP_INTERVAL_MS |
| cubenet.p2p.routing_options.findnode_interval | uint32_t | 3000 | optional | Periodic FindNode to discover new nodes, default 3 seconds. From constant DEFAULT_FINDNODE_INTERVAL_MS |
| cubenet.p2p.routing_options.find_node_policy | uint32_t | 1 | optional | Node discovery policy: 0-nearest/1-normal/2-limited. From enum initial value kFindNodeNormal |
| cubenet.p2p.routing_options.findnode_limit_size | uint32_t | 30 | optional | Maximum number of nodes in FindNode response to prevent too many returns. From constant DEFAULT_FINDNODE_LIMIT_SIZE |
| cubenet.p2p.routing_options.pingnode_interval | uint32_t | 5000 | optional | Periodic ping neighbors to check connection status, default 5 seconds. From constant DEFAULT_PINGNODE_INTERVAL_MS |
| cubenet.p2p.routing_options.pingnode_begin_wait | uint32_t | 10 | optional | Number of consecutive pings before starting to wait. From constant PINGNODE_BEGIN_WAIT |
| cubenet.p2p.routing_options.pingnode_wait_max_cnt | uint32_t | 100 | optional | Wait count before continuing to ping neighbors. From constant PINGNODE_WAIT_MAX_CNT |
| cubenet.p2p.routing_options.routing_exchange_interval | uint32_t | 2000 | optional | Periodic routing table synchronization with neighbors, default 2 seconds. From constant DEFAULT_ROUTING_EXCHANGE_INTERVAL_MS |
| cubenet.p2p.routing_options.routing_calculate_interval | uint32_t | 2000 | optional | Periodic shortest path tree recalculation, default 2 seconds. From constant DEFAULT_ROUTING_CALCULATE_INTERVAL_MS |
| cubenet.p2p.routing_options.routing_check_dijkstra_interval | uint32_t | 20000 | optional | Dijkstra table check interval for missing edges. From constant DEFAULT_ROUTING_CHECK_DIJKSTRA_INTERVAL_MS |
| cubenet.p2p.routing_options.max_in_degree_nodes | uint32_t | 300 | optional | Maximum in-degree, limits number of nodes connecting to this node. From constant MAX_IN_DEGREE_NODES |
| cubenet.p2p.routing_options.max_out_degree_nodes | uint32_t | 300 | optional | Maximum out-degree, limits number of outgoing connections from this node. From constant MAX_OUT_DEGREE_NODES |
| cubenet.p2p.routing_options.find_nodes_step_size | uint32_t | 64 | optional | Number of nodes returned per batch in FindNode response. From constant FIND_NODES_STEP_SIZE |
| cubenet.p2p.routing_options.update_endpoint_node_size | uint32_t | 16 | optional | Number of nodes filtered from bloom filter when responding to FindNode. From constant UPDATE_ENDPOINT_NODE_SIZE |
| cubenet.p2p.routing_options.boot_max_nodes | uint32_t | 8 | optional | Maximum number of seed nodes during Bootstrap. From constant BOOT_MAX_NODES |
| cubenet.p2p.routing_options.max_hop_num | uint32_t | 5 | optional | Maximum hop count limit for message forwarding. From constant MAX_HOP_NUM |
| cubenet.p2p.routing_options.neighbor_check_interval | uint32_t | 55000 | optional | Neighbor check interval, sends requests to verify liveness. From constant DEFAULT_NEIGHBOR_CHECK_INTERVAL_MS |
| cubenet.p2p.routing_options.neighbor_check_expire_time | uint32_t | 5000 | optional | Timeout for neighbors not responding, default 5 seconds. From constant DEFAULT_NEIGHBOR_CHECK_EXPIRE_TIME_MS |


---

### Broadcast Options
Broadcast strategy configuration, supporting multiple broadcast modes to control message forwarding behavior. If not provided, default values from struct initialization are used.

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
    }
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.broadcast_options.strategy | string | - | optional | Broadcast strategy: spt/simple/multicast. Config parsing code warns on invalid strategy but doesn't use a default value |
| cubenet.p2p.broadcast_options.simple.next_relay_num | uint32_t | 8 | optional | Number of relay nodes in next layer for Simple strategy. From constant SIMPLE_BROADCAST_NEXT_RELAY_NUM |
| cubenet.p2p.broadcast_options.simple.bloom_filter_element_num | uint32_t | 100 | optional | BloomFilter element count for avoiding duplicate forwarding. From constant BLOOM_FILTER_ELEMENT_NUM |
| cubenet.p2p.broadcast_options.simple.bloom_filter_false_positive_rate | double | 0.01 | optional | BloomFilter false positive rate to control filter accuracy. From constant BLOOM_FILTER_FALSE_POSITIVE_RATE |
| cubenet.p2p.broadcast_options.multicast.relay_repeat_count | uint32_t | 1 | optional | Number of neighbor nodes assigned to forward to each target node. From constant DEFAULT_RELAY_REPEAT_COUNT |


---

### Unicast Options
Unicast routing strategy configuration, determines point-to-point message routing. If not provided, default values from struct initialization are used.

```json
  "unicast_options": {
    "strategy": "spt"
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.unicast_options.strategy | string | - | optional | Unicast strategy: spt/bfs1/bfs2/bfs3. Config parsing code warns on invalid strategy but doesn't use a default value |


---

### Connection Options
Connection management, heartbeat detection, blacklist and other configuration. This is the core configuration for connection management. If not provided, default values from struct initialization are used.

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

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.connection_options.heartbeat_interval | uint32_t | 3000 | optional | Heartbeat interval, periodic heartbeat to check connection liveness. From constant DEFAULT_HEARTBEAT_INTERVAL_MS |
| cubenet.p2p.connection_options.heartbeat_lost_count | uint32_t | 3 | optional | Consecutive lost heartbeat threshold, disconnects if exceeded. From constant DEFAULT_HEARTBEAT_LOST_COUNT |
| cubenet.p2p.connection_options.connection_check_interval | uint32_t | 5000 | optional | Interval to check pending connection status and reconnect. From constant DEFAULT_CONNECTION_CHECK_INTERVAL_MS |
| cubenet.p2p.connection_options.max_connect_retry_count | uint32_t | 10 | optional | Maximum retry attempts after node connection failure. From constant DEFAULT_MAX_CONNECT_RETRY_COUNT |
| cubenet.p2p.connection_options.check_srtt_interval | uint32_t | 3000 | optional | Periodic update of node SRTT for routing decisions. From constant DEFAULT_CHECK_SRTT_INTERVAL_MS |
| cubenet.p2p.connection_options.metric_network_interval | uint32_t | 5000 | optional | Interval for reporting network metrics to monitoring system. From constant DEFAULT_METRIC_NETWORK_INTERVAL_MS |
| cubenet.p2p.connection_options.srtt_policy | uint8_t | 0 | optional | SRTT policy: 0-off/1-sort by RTT/2-prevent partition. From enum initial value kSRttPolicyClose |
| cubenet.p2p.connection_options.max_priority | uint32_t | 3 | optional | Maximum message priority to control message sending scope. From enum initial value kLEVEL3 |
| cubenet.p2p.connection_options.enable_dropnode | bool | true | optional | Whether to send message to peer notifying disconnection on connection failure. From struct initial value true |
| cubenet.p2p.connection_options.black_list_expire_time | uint32_t | 300000 | optional | Expiration time for node to be automatically removed from blacklist. From constant DEFAULT_BLACK_LIST_EXPIRE_TIME_MS |
| cubenet.p2p.connection_options.prefer_keep_connect_seeds | bool | true | optional | Whether to prefer keeping stable connections with seed nodes. From struct initial value true |
| cubenet.p2p.connection_options.max_find_node_ip_cnt | uint32_t | 16 | optional | Maximum IP deduplication count for FindNode to prevent too many from same IP. From constant DEFAULT_MAX_FIND_NODE_IP_CNT |
| cubenet.p2p.connection_options.get_remote_ip_from_connection | uint32_t | 1 | optional | Whether to get remote node IP address from active connections. From enum initial value kGetIpFromConnectionOn |
| cubenet.p2p.connection_options.ignore_seeds | uint32_t | 0 | optional | Ignore seed nodes: 0-don't ignore/1-ignore from app layer. From enum initial value kIgnoreNothing |
| cubenet.p2p.connection_options.blacklists[] | string[] | [] | optional | List of node IDs (hex-encoded) that are prohibited from connecting. From struct initial empty set |
| cubenet.p2p.connection_options.network_access_verify | bool | true | optional | Whether to verify node has permission to access network. From struct initial value true |
| cubenet.p2p.connection_options.max_client_connection_size | uint32_t | 2 | optional | Upper limit for client role connection count. From constant DEFAULT_MAX_CLIENT_CONNECTION_SIZE |
| cubenet.p2p.connection_options.max_server_connection_size | uint32_t | 2 | optional | Upper limit for server role connection count. From constant DEFAULT_MAX_SERVER_CONNECTION_SIZE |
| cubenet.p2p.connection_options.max_connection_factor | uint32_t | 1 | optional | Total connection count multiplier to scale overall capacity. From constant DEFAULT_MAX_CONNECTION_FACTOR |


#### Zombie Session Options
```json
  "zombiesession_options": {
    "zombie_action": 0,
    "max_session_idle_time": 300000,
    "all_stat_session_check_interval": 360000
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.connection_options.zombiesession_options.zombie_action | uint32_t | 0 | optional | Zombie session strategy: 0-disabled/1-stat only/2-cleanup. From enum initial value kDisabled |
| cubenet.p2p.connection_options.zombiesession_options.max_session_idle_time | uint32_t | 300000 | optional | Session idle time threshold to be considered zombie session. From constant DEFAULT_MAX_SESSION_IDLE_TIME_MS (5 minutes) |
| cubenet.p2p.connection_options.zombiesession_options.all_stat_session_check_interval | uint32_t | 360000 | optional | Zombie session check interval for periodic cleanup. From constant DEFAULT_ALL_STAT_SESSION_CHECK_INTERVAL_MS (6 minutes) |


#### Version
```json
  "version": {
    "app_version": "2.6.19",
    "spec_version": 0
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.connection_options.version.app_version | string | "2.6.19" | optional | Application version number for compatibility checking. From constant DEFAULT_APP_VERSION |
| cubenet.p2p.connection_options.version.spec_version | uint32_t | 0 | optional | Protocol specification version number. From struct initial value 0 |


---

### Extra Options
Other extended configuration options. If not provided, default values from struct initialization are used.

```json
  "extra": {
    "pubkey_nid_verify": true
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.p2p.extra.pubkey_nid_verify | bool | true | optional | Whether to verify correspondence between public key and node ID. From struct initial value true |


---

## Admin Configuration Section
Admin section defines the admin module and HTTP server configuration.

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

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.admin.permit_remote_debug | bool | false | optional | Whether to allow remote HTTP debug interface calls. From default initialization |
| cubenet.admin.permit_remote_query | bool | false | optional | Whether to allow remote HTTP query interface calls. From default initialization |
| cubenet.admin.cube_data_server.ip | string | "127.0.0.1" | optional | CubeData service IP address or domain. From default initialization |
| cubenet.admin.cube_data_server.port | uint16_t | 8864 | optional | CubeData service listening port. From default initialization |
| cubenet.admin.http_server[i].status | bool | - | optional | Whether HTTP server is enabled for listening. No default value set in struct |
| cubenet.admin.http_server[i].server_ip | string | "127.0.0.1" | optional | HTTP server listening address. From constant DEFAULT_HTTP_SERVER_IP |
| cubenet.admin.http_server[i].server_port | uint16_t | 48080 | optional | HTTP server listening port. From constant DEFAULT_HTTP_SERVER_PORT |
| cubenet.admin.http_server[i].server_cert | string | "" | optional | HTTPS server certificate file path. No default value |
| cubenet.admin.http_server[i].server_key | string | "" | optional | HTTPS server private key file path. No default value |


---

## Metrics Configuration Section
Metrics section configures monitoring metric reporting.

```json
  "metrics": {
    "cetina_enable": false,
    "cetina_job_name": "cubenet_test",
    "cetina_remote_host": ""
  }
```

| Parameter Path | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| cubenet.metrics.cetina_enable | bool | false | optional | Whether to enable Cetina monitoring metric reporting. From constant DEFAULT_METRIC_ENABLE |
| cubenet.metrics.cetina_job_name | string | "cubenet_test" | optional | Monitoring job name for identifying data source. From constant DEFAULT_METRIC_JOB_NAME |
| cubenet.metrics.cetina_remote_host | string | "" | optional | Monitoring server address for metric reporting. From constant DEFAULT_METRIC_REMOTE_HOST |


---

## Appendix
### Network Type Enum
| Value | Enum Name | Description |
| --- | --- | --- |
| 0 | kTCP | TCP protocol |
| 1 | kTLS | TLS protocol |
| 2 | kLTP | LTP protocol (no longer supported) |
| 3 | kKCP | KCP protocol |
| 4 | kHTTP | HTTP protocol |
| 5 | kHTTPS | HTTPS protocol |
| 6 | kNOISETCP | Noise over TCP protocol |


### Network Priority Enum
| Value | Enum Name | Description |
| --- | --- | --- |
| 0 | kLEVEL0 | Priority 0 |
| 1 | kLEVEL1 | Priority 1 |
| 2 | kLEVEL2 | Priority 2 |
| 3 | kLEVEL3 | Priority 3 |


### SRTT Policy Enum
| Value | Enum Name | Description |
| --- | --- | --- |
| 0 | kSRttPolicyClose | SRTT policy disabled |
| 1 | kSRttPolicyOrder | Sort nodes by SRTT |
| 2 | kSRttPolicyCluster | Sort and cluster by SRTT |


### Ignore Seeds Policy Enum
| Value | Enum Name | Description |
| --- | --- | --- |
| 0 | kIgnoreNothing | Do not ignore seed nodes |
| 1 | kIgnoreSeedsFromApp | Ignore seed nodes from app layer |
| 2 | kIgnoreSeedsFromConfig | Ignore seed nodes from config file |


### FindNode Policy Enum
| Value | Enum Name | Description |
| --- | --- | --- |
| 0 | kFindNodeClose | Select nearest nodes |
| 1 | kFindNodeNormal | Normal selection strategy |
| 2 | kFindNodeLimitSize | Limit returned node count strategy |


### Zombie Session Handling Policy Enum
| Value | Enum Name | Description |
| --- | --- | --- |
| 0 | kDisabled | Disable zombie session detection |
| 1 | kOnlyStat | Only count zombie sessions, do not clean up |
| 2 | kStatAndClean | Count and automatically clean up zombie sessions |


### Address Type Enum
| Value | Enum Name | Description |
| --- | --- | --- |
| 0 | kIPV4 | IPv4 address |
| 1 | kIPV6 | IPv6 address |
| 2 | kDOMAIN | Domain address |


### Important Notes
1. **API Passed Parameters**: The `InitializeWithContent` method allows the following parameters from config file to be overridden via API parameters:
    - `network_id` (default 0)
    - `verification_info` (default "")
    - `private_key_file` (default "")
    - `private_key_content` (default "")
    - `key_passwd` (default "")
    - `nid` (must be provided in config if not provided via API)
    - `tcp_port` (default 0, if 0 uses config file or default 19000)
2. **Required Config File Items**: Strictly speaking, the only truly required (but doesn't support default value) parameter in config file is:
    - `nid`: Must exist in config file if not passed via API
3. **All other parameters are optional**: They are all read using `get_optional` in code, and if not present in config file, default values defined in the struct are used.
4. **Default Value Sources**:
    - Most default values come from constant definitions (e.g., `DEFAULT_HEARTBEAT_INTERVAL_MS = 3000`)
    - Some default values come from struct-initialized enum constants (e.g., `kPartialMesh`, `kLEVEL3`, `true`)
    - Some parameters have no default values (e.g., `broadcast_options.strategy`, `unicast_options.strategy`), need to be provided in config file

---
