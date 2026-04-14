# SSZ 兼容性说明
## 兼容性说明
SSZ 的设计初衷是为了简单性和确定性，而不是像 Protobuf 或 JSON 那样内置复杂的版本控制和向后兼容机制。因此，SSZ 本身并没有直接提供“动态兼容性”的功能（例如字段标记或可选字段）。它的兼容性更多依赖于协议层面的约定和实现策略，而不是编码格式本身的灵活性。



1. 固定 schema 的强一致性

+ SSZ 的编码是基于预定义的 schema（模式），schema 描述了数据的结构（如字段类型、顺序、长度限制等）。
+ 任何 schema 的更改（例如添加字段、改变类型）都会导致编码结果的二进制数据发生变化。
+ 旧版本的解码器（基于旧 schema）无法直接解析新 schema 生成的二进制数据，因为 SSZ 不携带运行时的元信息（如字段名或版本号）。

2. 向后兼容性的挑战

+ 如果新版本的 schema 在旧 schema 的基础上添加了字段（例如从 struct {a: uint32} 变为 struct {a: uint32, b: uint16}），旧版本解码器会因为数据长度不匹配而失败。
+ 如果新版本改变了字段类型或顺序，旧版本解码器同样无法正确解析。
+ 因此，**SSZ 本身不保证新 schema 的二进制数据能被旧版本直接解包**。



## 如何在实际中保证兼容性？
在以太坊 2.0 等使用 SSZ 的系统中，兼容性并不是靠 SSZ 编码层单独解决的，而是通过协议设计和实现策略来实现的。以下是常见的解决方案：

1. 协议层面的版本控制

+ 硬分叉（Hard Fork）：当 schema 发生不兼容的更改时，网络会通过硬分叉升级，所有节点必须同步更新到新版本。这种方式直接放弃了对旧版本的兼容性，要求所有参与者使用新 schema。
+ 版本标识：在 SSZ 数据之外，协议通常会附加一个版本号或标识（例如在消息头中），旧节点看到不认识的版本号时会拒绝处理，而不是尝试解包。这样可以避免错误解析的风险。

2. 向前兼容的 schema 设计

+ 在设计 schema 时，可以预留扩展空间。例如：
    - 使用变长列表（List）而不是固定向量（Vector），允许在未来添加更多元素。
    - 在结构末尾预留“保留字段”（如 reserved: List[byte, N]），新版本可以用这些字段扩展功能，而旧版本只需忽略多余的数据。
+ 这种方式需要在初始设计时就考虑未来的扩展需求，否则仍需硬分叉。

3. 分层数据结构

+ 将数据分为“核心部分”和“扩展部分”，核心部分的 schema 保持稳定，扩展部分用新 schema 编码。旧版本节点只解析核心部分，忽略扩展部分。
+ 例如，以太坊 2.0 的 Beacon Chain 中，某些字段被设计为可选或可扩展，旧节点可以跳过不认识的数据。

4. 双版本支持

+ 在过渡期，新版本的节点可以同时支持旧 schema 和新 schema 的编码与解码。例如：
    - 发送数据时，根据接收方的版本选择对应的 schema。
    - 接收数据时，尝试用新 schema 解码，如果失败则回退到旧 schema。
+ 这种方式增加了实现的复杂性，但在升级期间可以平滑过渡。

# SSZ 兼容性说明
  是开源 ssz 协议的改良，支持 version_after 等特性来实现向后兼容。具体而言，针对如下的结构体：

```shell
container TestA {
    field1: uint32;
}

```

如果新版本增加了一个字段为：

```shell
container TestA {
    field1: uint32;
    field2: uint64(version_after: 1);
}
```

对于新添加的字段 field2 需要使用  version_after 特性，version_after: 1 表示该字段在 specversion >= 1 时支持。


**新版本二进制打包时需要使用老版本 specversion = 0 进行序列化，老版本二进制能正常解析除 field2 之外的字段；老版本打包的数据包，新版本也能正常解开，只不过没有 field2 字段。**

****

# CubeNet SSZ 兼容性设计
CubeNet 组网流程大致如下：

+ (noise) handshake 阶段：建立连接后首先进行的过程，3 次握手
+ cubenet p2p 组网阶段：bootstrap、findnode、ping、pong 等消息，进行组网（只会在互连节点间发送，不会 relay)
+ cubenet 上层应用通信阶段（可能会 relay）



### (noise) handshake 阶段
**为了实现 ssz 兼容性，需要对 handshake 阶段进行一下改造。在所有 ssz 数据包发送之前需要，需要首先进行 2 次握手，把自己的 specversion 发送给对方，以便后续使用对方的 specversion 进行 ssz 序列化**。



如下图所示，黑色实线为原本 noise 握手的3个消息包，需要在 noise 原本的握手消息包之前添加2个包，用来传递本节点的 specversion 给对方。



```shell
container SpecVersionMessage {
    spec_version : uint32;
}
```

针对红色虚线的两次握手，由于需要传递一个正整数，**考虑到不同机器（大端小端）的差异性，还是使用  ssz 结构进行打包，只不过该结构体 SpecVersionMessage 后续不会修改，统一使用 specversion = 0 进行 pack 和 unpack**。



建立连接之后， client 和 server 双方互发 SpecVersionMessage 消息，并保存对方的 specversion 和 session 关联起来，下一步的 noise handshake 消息以及以后在这个 session 上的消息均使用**双方更小的 specversion 进行 ssz pack 和 unpack**。



其中 noise handshake 消息结构如下：

```shell
container NoiseHandshakePayload {
    nid: [byte];
    pubkey: [byte];
    sig: [byte];
    priority: uint32;
    network_id: uint64;
    reserved1: [byte];
    reserved2: [byte];
    reserved3: [byte];
}
```



### cubenet p2p 组网阶段（不会 relay)
该过程涉及到 bootstrap、findnode、ping、pong 等消息，只会在互连节点间发送，不会 relay。cubenet p2p 内部消息均会使用一个基本消息结构 TransportMessage 进行打包。

```shell
container TransportMessage {
    src_node: [byte];
    dest_node: [byte];
    msg: [byte];
    msg_type: uint32;
    msg_id: uint32;
    kadkey_prefix: [byte];
    hop_num: uint32;
    gossip: SszGossip#s;
    priority: uint32;
    send_time: uint32;
    func_queue_end_time: uint32;
    send_packet_queue_end_time: uint32;
    asio_handler_end_time: uint32;
    unicast_type: uint32;
    reserved1: [byte];
    reserved2: [byte];
}

```

由于 cubenet 内部消息不会 relay，仅会在直连的两个节点之间发送，所以在进行 ssz 打包的时候需要使用对方的 specversion 进行打包（通过 handshake 过程交换的 specversion)。具体而言：

Pack：




Unpack：




注意其中的两行代码：

```shell
// 序列化
size_t pack_size = ssz::SSZObjectView::PackedSize(*message, session->GetSpecVersion());
auto error = view.Pack(*message, session->GetSpecVersion());


// 反序列化
auto error = ssz::SSZObjectView(ssz::Buffer{packet.body_->data(), packet.body_->size()}).Unpack(*message, session->GetSpecVersion());

```

**序列化和反序列化均需要使用对方的 specversion 进行，也就是和 session 绑定的 specversion，使用 session->GetSpecVersion() 获取**。



注意，**对于其中的 msg 字段，有可能是 ssz 子结构，同样需要使用一样的版本号进行**。



### cubenet 上层应用通信阶段（可能会 relay）
cubenet 上层应用的消息也会使用 TransportMessage 基本结构进行打包，其中 msg 字段为上层需要发送的二进制。

```shell
container TransportMessage {
    src_node: [byte];
    dest_node: [byte];
    msg: [byte];
    msg_type: uint32;
    msg_id: uint32;
    kadkey_prefix: [byte];
    hop_num: uint32;
    gossip: SszGossip#s;
    priority: uint32;
    send_time: uint32;
    func_queue_end_time: uint32;
    send_packet_queue_end_time: uint32;
    asio_handler_end_time: uint32;
    unicast_type: uint32;
    reserved1: [byte];
    reserved2: [byte];
}

```

该类消息可能会存在 relay 情况，但即便 relay，relay 节点也需要正常解析该结构，因为会用到这个结构体里的一些字段进行路由和通信，比如 dest_node，gossip 等字段。所以在序列化时，依然保持和上一节 p2p 内部消息一样的处理方式，也就是节点只需要关心下一跳是谁，则用下一跳的 specversion 进行序列化就行。



注意，针对广播包，由于广播时可能会给下一级的多个节点进行发包，在当前不带有兼容性的版本之前，只需要序列化一次为二进制数据包，就可以给多个节点发送；但**有了兼容性的考虑之后，如果下一跳的多个节点 specversion 并不一致，则需要用不同的 specversion 进行多次序列化**（在滚动升级过程中可能会存在一定的性能损失）。





### 配置文件 specversion
specversion 信息通过配置文件传入，见下面的 version 配置结构：

```shell
      "connection_options": {
        "heartbeat_interval": 3000,
        "heartbeat_lost_count": 3,
        "connection_check_interval": 5000,
        "check_srtt_interval": 3000,
        "srtt_policy": 0,
        "max_priority": 3,
        "enable_dropnode": true,
        "version" : {
            "app_version": "2.2",
            "spec_version": 1
        }
```

+ app_version: 表示 cubenet 二进制的版本
+ spec_version: 表示 ssz specversion


