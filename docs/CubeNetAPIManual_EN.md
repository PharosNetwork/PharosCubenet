# CubeNet External API Interface Documentation

This document describes the C++ API exposed by the CubeNet library to external services, for reference by other developers during integration. All interfaces are under the `cubenet` namespace.

---

## 1. Overview
### 1.1 Core Classes
+ `cubenet::P2pNetwork`: Main entry point for P2P network. Responsible for initialization, start/stop, subnet and node management, unicast/multicast/broadcast message sending/receiving, and network information queries.

### 1.2 Header Files
For integration, you typically only need to include:

```cpp
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/common/struct_define.h"
```

If you need utility functions or constants, include as needed:

+ `include/cubenet/utils/p2p_utils_struct.h` — Node/address/error code structures and enums
+ `include/cubenet/common/const_define.h` — Constants (e.g., `MAX_HOP_NUM`)
+ `include/cubenet/log/logging.h` — Logging (optional)

### 1.3 Basic Flow
1. Create a `P2pNetwork` instance (e.g., `std::make_shared<P2pNetwork>()`)
2. Call `RegisterMessageHandler` to register message callback
3. Call `Initialize` or `InitializeWithContent` to complete configuration
4. Call `Startup` to start the network
5. As needed, call `AddNetwork` / `AddNodeList` / `UpdateNodeList` / `RemoveNodeList` / `RemoveNetwork` to manage networks and nodes
6. Use `SendMessage` / `SendDirectMessage` / `BroadcastMessage` / `MulticastMessage` to send messages
7. Process received messages in the callback
8. Call `Shutdown` to close the network before exiting

---

## 2. P2pNetwork Interface
### 2.1 Type Definitions
```cpp
using P2pNetworkPtr = std::shared_ptr<P2pNetwork>;
```

### 2.2 Lifecycle and Initialization
#### Constructor and Destructor
```cpp
P2pNetwork();
virtual ~P2pNetwork();
```

+ Create instances via `std::make_shared<P2pNetwork>()`.

#### RegisterMessageHandler
```cpp
virtual bool RegisterMessageHandler(MessageHandlerFunc handler);
```

+ **Description**: Register a global message callback. All application-layer received messages will invoke this callback. Should be called before `Initialize`.
+ **Parameters**: `handler` — Callback function, type defined below in "Message Callback Types".
+ **Returns**: `true` if registration succeeds, otherwise `false`.

#### RegisterErasureCodeShardHandler
```cpp
virtual bool RegisterErasureCodeShardHandler(ErasureCodeShardHandlerFunc handler,
                                             uint32_t msg_type = kCubeNetMsg);
```

+ **Description**: When broadcast strategy is **`erasure-code-shard`** (`kGossipErasureCodeShard`), invoked after **k** verified shards are assembled and EC-decoded on a **first-hop unicast** receiver. Use it (e.g. consensus) to decide whether to start **second-hop** gossip relay of held shards. Register per `msg_type` like `RegisterMessageHandler`. If not registered, decoded plaintext is still delivered via the normal `MessageHandlerFunc` on the unicast path.
+ **Return value**: callback returns **`0`** to allow second hop; **non-zero** suppresses second hop. On the **broadcast** (second-hop) path, only `RegisterMessageHandler` is invoked after decode, **not** this callback.
+ **Call before** `Initialize`.

#### UnregisterErasureCodeShardHandler
```cpp
virtual bool UnregisterErasureCodeShardHandler(uint32_t msg_type = kCubeNetMsg);
```

+ **Description**: Removes the registered erasure-shard handler for `msg_type`. Returns **true** if a handler was removed, **false** if none was registered.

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

+ **Description**: Initialize from a configuration file path. The configuration file is JSON and must contain fields such as `cubenet.p2p` (reference `conf/cubenet.conf`).
+ **Parameters**:
    - `config_path`: Configuration file path
    - `network_id`: Network ID, default 0
    - `verification_info`: Verification info (optional)
    - `private_key_file`: Private key file path (optional)
    - `private_key_content`: Private key content (optional, choose one with file)
    - `key_passwd`: Private key password (optional)
    - `nid`: Local node NID, empty means derived from config or key
    - `tcp_port`: TCP listening port, 0 means use config
+ **Returns**: `true` on success.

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

+ **Description**: Same as `Initialize`, but configuration is read from an in-memory string `config_str` (JSON) instead of from a file.
+ **Parameters**: Same as `Initialize`, only the first parameter is a configuration string.
+ **Returns**: `true` on success.

#### Startup / Shutdown
```+C++
virtual bool Startup();
virtual bool Shutdown();
```

+ **Description**: `Startup` is called after `Initialize` to actually start the network and listening; `Shutdown` closes the network and releases resources.
+ **Returns**: `true` on success.

---

### 2.3 Node and Subnet Management
#### AddNodeList
```cpp
virtual bool AddNodeList(
    const std::vector<NodeDetail>& add_nodes,
    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
```

+ **Description**: Add a list of nodes to a specified subnet. Can be called multiple times to append nodes.
+ **Parameters**: `add_nodes` — Node list; `kad_prefix` — Subnet prefix, default `DefaultKadKeyPrefix`.
+ **Returns**: `true` on success.

#### RemoveNodeList
```cpp
virtual bool RemoveNodeList(
    const std::vector<NodeDetail>& remove_nodes,
    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
```

+ **Description**: Remove a list of nodes from a specified subnet.
+ **Parameters**: `remove_nodes` — Nodes to remove; `kad_prefix` — Subnet prefix.
+ **Returns**: `true` on success.

#### UpdateNodeList
```cpp
virtual bool UpdateNodeList(
    const std::vector<NodeDetail>& add_nodes,
    const std::vector<NodeDetail>& remove_nodes,
    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
```

+ **Description**: Add and remove nodes in one operation. It is recommended to use `AddNodeList` / `RemoveNodeList` instead when possible.
+ **Returns**: `true` on success.

#### AddNetwork
```cpp
virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds,
                        const SubNetworkRoutingOptions& subnet_routing_options);
```

+ **Description**: Add a subnet and specify seed nodes for that subnet; the second version allows specifying subnet routing options (such as mesh type, degree limits, etc.).
+ **Parameters**: `kad_prefix` — Subnet prefix; `seeds` — Seed node list; `subnet_routing_options` — Optional routing parameters.
+ **Returns**: `true` on success.

#### RemoveNetwork
```cpp
virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
```

+ **Description**: Remove the specified subnet (including its routing and connections).
+ **Returns**: `true` on success.

---

### 2.4 Message Sending
In the following interfaces:

+ `address` / `address_list` in is in **NID** format, with length **NID_SIZE (32 bytes)**.
+ `msg` is the application layer payload, which the business layer serializes/deserializes.
+ `priority` uses the `NetworkPriority` enum (see below).
+ `ctx` is an optional context field (such as trace_id, block_height, etc.).

#### SendMessage (Unicast by NID)
```cpp
virtual uint32_t SendMessage(
    const KadKeyPrefix& dest_prefix,
    const bytes& address,
    std::shared_ptr<bytes> msg,
    uint32_t priority = NetworkPriority::kLEVEL0,
    P2pContext ctx = P2pContext());
```

+ **Description**: Unicast to a specified NID (`address`) in subnet `dest_prefix`. Routed to the target node internally.
+ **Returns**: `CubeErrorCode` (see below), e.g., `kSuccess` means the send was accepted.

#### SendDirectMessage (Direct Unicast)
```cpp
virtual uint32_t SendDirectMessage(
    const KadKeyPrefix& dest_prefix,
    const bytes& address,
    std::shared_ptr<bytes> msg,
    uint32_t priority = NetworkPriority::kLEVEL0,
    P2pContext ctx = P2pContext());
```

+ **Description**: Send directly when a direct session already exists, without routing lookup. Requires an existing connection to the target.
+ **Returns**: `CubeErrorCode`.

#### BroadcastMessage (Broadcast)
```cpp
virtual uint32_t BroadcastMessage(
    const KadKeyPrefix& dest_prefix,
    std::shared_ptr<bytes> msg,
    uint32_t priority = NetworkPriority::kLEVEL0,
    const std::vector<bytes>& address_list = {},
    P2pContext ctx = P2pContext(),
    const ReturnCodesMapPtr& return_codes_map = nullptr);
```

+ **Description**: Broadcast within subnet `dest_prefix`. Optional `address_list` to limit recipients; optional `return_codes_map` to collect return codes from each node.
+ **Returns**: Usually `kSuccess` means the request was submitted; specific delivery status can be tracked via `return_codes_map` or subsequent queries.

#### MulticastMessage (Multicast)
```cpp
virtual uint32_t MulticastMessage(
    const KadKeyPrefix& dest_prefix,
    std::shared_ptr>bytes> msg,
    uint32_t priority = NetworkPriority::kLEVEL0,
    const std::vector<bytes>& address_list = {},
    P2pContext ctx = P2pContext(),
    const ReturnCodesMapPtr& return_codes_map = nullptr);
```

+ **Description**: Multicast to a group of nodes in the subnet (e.g., specified via `address_list`).
+ **Returns**: Same as above.

---

### 2.5 Queries and Configuration
#### QueryNetworkInfo
```cpp
virtual bool QueryNetworkInfo(CubeInfo& cube_info);
```

+ **Description**: Query multi-subnet network information for the current node (including KadKey and neighbors for each subnet), result written to `cube_info`.
+ **Returns**: `true` on success.

#### QueryNeighborsInfo
```cpp
virtual bool QueryNeighborsInfo(CubeInfo& cube_info);
```

+ **Description**: Query neighbor information, result written to `cube_info`.
+ **Returns**: `true` on success.

#### CheckNodeExistAndReachable
```cpp
virtual bool CheckNodeExistAndReachable(const std::string& nid) const;
```

+ **Description**: Check if a specified NID (string format) exists in routing and is reachable.
+ **Returns**: `true` if exists and reachable.

#### GetCubenetOptions / GetBpCubenetOptions
```cpp
virtual CubenetOptions GetCubenetOptions();
virtual bp::ptree GetBpCubenetOptions();
```

+ **Description**: Get current effective Cubenet configuration (as struct or Boost.PropertyTree). Can be used for diagnostics or displaying configuration.
+ **Namespace**: `bp` is `boost::property_tree`.

---

## 3. Message Callback Types
The callback type registered via `RegisterMessageHandler` is:

```cpp
using MessageHandlerFunc = std::function<void(
    const KadKeyPrefix& kadkey_prefix,
    const bytes& src_nid,
    std::shared_ptr<bytes> raw_data)>;
```

+ **kadkey_prefix**: Source subnet prefix.
+ **src_nid**: Sender's NID (32 bytes).
+ **raw_data**: Message body (parsed by application layer).

Example:

```cpp
void OnMessage(const KadKeyPrefix& kadkey_prefix,
               const bytes& src_nid,
               std::shared_ptr<bytes> raw_data) {
    // Use kadkey_prefix to distinguish subnets, handle business based on src_nid and raw_data
}

// Before Initialize
p2p_network->RegisterMessageHandler(OnMessage);
```

---

## 4. Common Data Structures
### 4.1 Nodes and Addresses (p2p_utils_struct.h / struct_define.h)
+ `bytes`: `std::vector<uint8_t>`, used for NID, message body, etc.
+ `NID_SIZE`: 32, NID byte length.

#### NodeEndPoint
```cpp
struct NodeEndPoint {
    std::string ip_;           // IPv4 / IPv6 / domain
    uint16_t port_;
    uint32_t protocol_;        // NetworkType: kTLS, kNOISETCP, etc.
    uint32_t address_type_;   // AddressType: kIPV4, kIPV6, kDOMAIN
};
```

#### NodeDetail
```cpp
struct NodeDetail {
    std::string nid_;                      // Node ID (hex string, etc.)
    std::vector<NodeEndPoint> endpoints_;  // Endpoint list
    std::string pubkey_;                   // Public key (optional)
};
```

Common constructors: `NodeDetail(nid, ip, port)` or overloads with `protocol`/`address_type`/`pubkey`.

#### KadKeyPrefix
Subnet prefix containing network/group/role/region bitfields. Use `DefaultKadKeyPrefix` by default.

#### KadKey
Complete routing key (prefix + NID). Can be parsed from string (`FromString`) or converted to string (`ToString()`, `GetNid()`, etc.).

#### P2pContext
```cpp
struct P2pContext {
    uint64_t trace_id_        = 0;
    uint64_t block_height_    = 0;
    uint64_t consensus_round_ = 0;
    uint32_t priority_        = 0;
};
```

Used to pass business context such as trace ID and block height in send interfaces.

#### SubNetworkRoutingOptions
```cpp
struct SubNetworkRoutingOptions {
    std::string p2p_mesh_type_{"full"};  // "partial" / "full"
    uint32_t max_in_degree_nodes_{1000};
    uint32_t max_out_degree_nodes_{1000};
};
```

Used when calling `AddNetwork(..., SubNetworkRoutingOptions)`.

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

Used for return values of `QueryNetworkInfo` / `QueryNeighborsInfo`.

---

### 4.2 Enums and Constants
#### NetworkType (Protocol)
+ `kTCP`, `kTLS`, `kNOISETCP`, `kHTTP`, `kHTTPS`, etc.

#### NetworkPriority (Priority)
+ `kLEVEL0` ~ `kLEVEL3`, values increase, used for `priority` parameter in send interfaces.

#### CubeErrorCode (p2p_utils_struct.h)
Error codes returned by send interfaces, for example:

+ `kSuccess` — Success
+ `kInvalidKadKeyPrefix` / `kInvalidAddress` — Invalid parameters
+ `kSendToSelf` — Sending to self
+ `kRouteNotFound` — Route not found
+ `kSessionNotFound` / `kSessionNotOk` — Session error
+ `kBadMessage` / `kBadMessageTooLarge` — Invalid or too large message
+ `kNotEnoughWriteMemory` — Insufficient write buffer
+ And other broadcast/multicast related errors.

#### Other Constants (const_define.h)
+ `MAX_HOP_NUM`: Default max hop count (e.g., 5).
+ `DefaultKadKeyPrefix`: Default subnet prefix.

---

## 5. Utility Functions (p2p_utils.h)
```cpp
std::string KadKeyPrefixToString(const KadKeyPrefix& kadkey_prefix);
std::string KadKeyNidToString(const KadKeyNid& kadkey_nid);
std::string GetNidFromXid(const std::string& xid);
bool IsBroadcastAddr(const std::string& xid);
KadKey CreateBroadcastAddr(const KadKey& other);
```

+ Used for converting prefix/NID to strings, extracting NID from xid, checking if an address is broadcast, and creating broadcast addresses.

---

## 6. Logging (Optional)
To unify logging behavior, implement `cubenet::Logger` and inject via `LogUtil::SetLogger`:

```cpp
#include "include/cubenet/log/logging.h"

class MyLogger : public cubenet::Logger {
    // Implement log_trace, log_debug, log_info, log_warn, log_error, log_fatal, log_level
};
cubenet::LogUtil::SetLogger(std::make_shared<MyLogger>());
```

If not set, the library may use default or null logging implementation.

---

## 7. Configuration Description (with API Integration)
+ Initialize using **JSON**: either from file (`Initialize`) or from string (`InitializeWithContent`).
+ The configuration root must have `cubenet.p2p`. Common fields include:
    - `nid`, `host` (local listen), `seeds` (seed nodes)
    - `private_key_file` / `key_passwd`, `noise_cipher_suite`
    - `handler_thread_cnt`, `worker_thread_cnt`, `inner_worker_thread_cnt`
    - `routing_options` (mesh, findnode, ping, etc.)
    - `broadcast_options`, `unicast_options`, `memory_options`, etc.

For complete examples, see `conf/cubenet.conf` in the project.  
If management/ops capability is enabled, HTTP/HTTPS management service will be added to the configuration (started internally by the library based on configuration, exposed as HTTP interface, outside the scope of this C++ API documentation).

---

## 8. Simple Integration Example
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
    // Process raw_data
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
    cubenet::bytes dest_nid(32, 0);  // Target NID
    uint32_t ret = p2p->SendMessage(prefix, dest_nid, msg);

    // ...
    p2p->Shutdown();
    return 0;
}
```

---

## 9. Appendix: Header Files and Dependencies
| Header File | Purpose |
| --- | --- |
| `include/cubenet/p2p_network/p2p_network.h` | P2pNetwork class |
| `include/cubenet/utils/p2p_utils.h` | MessageHandlerFunc, utility functions |
| `include/cubenet/utils/p2p_utils_struct.h` | NodeDetail, KadKey, CubeErrorCode, etc. |
| `include/cubenet/common/struct_define.h` | P2pContext, CubeInfo, configuration-related structures |
| `include/cubenet/common/type_define.h` | bytes type (referenced by struct_define, etc.) |
| `include/cubenet/common/const_define.h` | Constants |

Compilation and linking require Boost (such as asio, filesystem, property_tree), plus encryption/network libraries already used in the project (according to build system configuration).



