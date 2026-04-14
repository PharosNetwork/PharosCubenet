# CubeNet - 去中心化高性能网络库

[![License](https://img.shields.io/badge/License-Apache%202.0-blue.svg)](https://opensource.org/licenses/Apache-2.0)
[![Language](https://img.shields.io/badge/Language-C++14-orange.svg)](https://isocpp.org/)

## 项目简介

CubeNet 是自研的去中心化高性能网络库，专为区块链和分布式系统设计。它提供模块化、可扩展、可插拔的网络架构，支持大规模节点的高效组网通信，具备弹性网络拓扑能力和自适应网络节点规模特性。

### 核心特性

- **高性能路由协议** - 自研 Cubemlia 协议，基于通信时延的最短路径算法，相比传统 Kademlia 协议性能更优
- **多种广播策略** - 支持 SPT（最短路径树）、BFS、Gossip、Multicast 等多种广播算法
- **多协议支持** - 集成 TCP、TLS、Noise、WebSocket 等多种传输协议
- **结构化 P2P 网络** - 支持 Kademlia/Cubemlia DHT，适用于千级节点规模
- **多层网络** - 支持节点多身份、同构多链隔离
- **安全通信** - Noise 协议框架、TLS 加密传输、身份认证
- **智能路由** - Dijkstra 最短路径算法，自动避免网络分区
- **连接管理** - 心跳检测、自动重连、黑白名单管理

## 架构设计

CubeNet 采用分层模块化架构设计：

```
┌─────────────────────────────────────────────────────────┐
│                   应用层 (Application)                   │
├─────────────────────────────────────────────────────────┤
│                   P2P网络层 (P2pNetwork)                 │
│  ┌──────────────┬─────────────┬──────────────────────┐  │
│  │   Gossip     │   Routing   │    Admin/Metrics     │  │
│  ├──────────────┼─────────────┴──────────────────────┤  │
│  │  Broadcast   │  Unicast/Multicast                 │  │
│  ├──────────────┴────────────────────────────────────┤  │
│  │         Connection Manager                        │  │
│  ├───────────────────────────────────────────────────┤  │
│  │    Transport Layer (Transport/Deliver/Session)    │  │
│  ├───────────────────────────────────────────────────┤  │
│  │    Network Layer (TCP/TLS/Noise/WebSocket)        │  │
│  └───────────────────────────────────────────────────┘  │
├─────────────────────────────────────────────────────────┤
│               base (Crypto/Utils/Log)                   │
└─────────────────────────────────────────────────────────┘
```

### 核心模块

| 模块 | 功能描述 |
|------|----------|
| **P2pNetwork** | P2P 网络主接口，提供节点管理、消息收发等功能 |
| **Routing** | 路由策略管理，支持 Dijkstra、BFS、Kademlia 等算法 |
| **Gossip** | 广播协议实现，支持多种广播策略 |
| **Transport** | 传输层抽象，管理节点连接和消息传递 |
| **ConnectionManager** | 连接管理器，处理节点发现、心跳、重连等 |
| **Noise** | Noise 协议框架实现，提供安全的加密通信 |

## 主要功能

### 1. 节点发现与管理

CubeNet 实现了完整的 P2P 节点发现协议：

- **Bootstrap**: 初始节点引导接入网络
- **FindNode**: 从邻居节点发现新节点（使用 Bloom Filter 过滤）
- **PingNode**: 检测节点可达性和网络延迟
- **AddNode**: 将新节点加入邻居表

### 2. 路由协议

#### Cubemlia vs Kademlia

| 特性 | Kademlia | Cubemlia |
|------|----------|----------|
| 距离算法 | XOR 逻辑距离 | 通信时延 |
| 查询复杂度 | O(log N) | O(log N) |
| 路由效率 | 适用于公链 | 更适合联盟链 |
| 时延优化 | 无 | 自动优化网络拓扑 |

#### 路由策略

- **Unicast**: 基于 Dijkstra 最短路径算法的单播路由
- **Broadcast**:
  - SPT (Shortest Path Tree): 最短路径树广播
  - BFS (Breadth-First Search): 广度优先搜索广播
  - Gossip: 随机传播协议
- **Multicast**: 组播消息传递

### 3. 安全机制

- **Noise 协议**: 现代加密通信协议框架
  - 支持 X25519 密钥交换
  - ChaCha20-Poly1305 加密
  - SHA256 哈希

- **TLS/SSL**: 传统 TLS 加密通道
- **身份认证**: 基于公钥的节点身份验证

### 4. 多层网络

支持构建多层 P2P 网络，实现：
- 节点多身份管理
- 物理资源有效利用
- 同构多链网络隔离

## 性能特性

- **节点规模**: 支持千级节点稳定组网
- **消息延迟**: 基于 Cubemlia 协议优化，网络时延最优化
- **吞吐量**: 支持高并发消息传递
- **容错性**: 自动处理节点动态加入/退出
- **弹性拓扑**: 自适应网络规模变化

## 应用场景

CubeNet 已被应用于多个生产系统：

- **分布式密钥系统**: 安全多方计算网络
- **隐私协作计算平台**: 隐私保护计算网络
- **去中心化应用**: DAPP 后端网络层

## 快速开始

### 环境要求

- **操作系统**: Linux (CentOS 7+, Ubuntu 24.04+)
- **编译器**: GCC 7.0+
- **构建工具**: Bazel 1.2.1
- **依赖库**: OpenSSL, Boost 1.67.0+

> **注意**: 由于 `cpp-thirdparty` 依赖库尚未开源，目前无法独立编译构建 CubeNet。编译环境需要内部网络访问权限。

#### p2p node(基于cubenet的p2p节点示例)

##### 编译安装

1. **克隆代码库**

```bash
git clone https://github.com/<REPO_NAME>/CubeNet.git
cd CubeNet
```

2. **编译项目**

```bash
# 编译所有目标
sh build.sh all

# 编译p2p node程序
sh build.sh p2p_node

```
3. **运行4节点p2p node**

```bash
cd integration_test
# 运行p2p node程序
sh local_deploy.sh run deploy

# 初始化网络
python3 main.py --case_id case01_p2p_network_initialize
# 启动网络
python3 main.py --case_id case02_p2p_network_startup
# 发送单播消息
python3 main.py --case_id case03_send_unicast
# 发送广播消息
python3 main.py --case_id case04_send_broadcast
......
```

#### 作为第三方库使用

CubeNet 可以作为静态库（.a 文件）或动态库（.so 文件）编译，供其他项目引用。

##### 编译静态库

使用 Bazel 编译静态库：

```bash
# 编译静态库（.a 文件）
bazel build //src/p2p_network:p2p_network

# 编译动态库（.so 文件）
bazel build //src/p2p_network:libcubenet.so
```

编译完成后，库文件位于：
- **静态库**: `bazel-bin/src/p2p_network/p2p_network.a`
- **动态库**: `bazel-bin/src/p2p_network/libcubenet.so`

##### 在其他项目中引用

###### 方法一：作为 Bazel 依赖

在您的项目 WORKSPACE 文件中添加：

```python
http_archive(
    name = "cubenet",
    urls = ["https://xxxxxx/archive/<commit-hash>.tar.gz"],
    strip_prefix = "CubeNet-<commit-hash>",
)
```

然后在 BUILD 文件中引用：

```python
cc_library(
    name = "your_library",
    srcs = ["your_source.cpp"],
    deps = [
        "@cubenet//src/p2p_network:p2p_network",
    ],
)
```

###### 方法二：手动链接静态库

1. **复制头文件和库文件**：

```bash
# 创建安装目录
mkdir -p /usr/local/include/cubenet
mkdir -p /usr/local/lib

# 复制头文件
cp -r include/cubenet/* /usr/local/include/cubenet/

# 复制静态库
cp bazel-bin/src/p2p_network/p2p_network.a /usr/local/lib/
```

2. **在项目中使用**：

```cpp
#include "include/cubenet/p2p_network/p2p_network.h"

int main() {
    auto p2p_network = std::make_shared<cubenet::P2pNetwork>();
    // 您的代码...
    return 0;
}
```

3. **编译链接**：

```bash
g++ your_program.cpp -o your_program \
    -I/usr/local/include \
    -L/usr/local/lib \
    -lp2p_network \
    -lssl -lcrypto \
    -lboost_system -lboost_thread -lboost_filesystem \
    -lpthread -lrt -ldl -lm
```

##### 依赖说明

CubeNet 静态库依赖以下库，需要在链接时一起引入：

- **OpenSSL/Tongsuo**: SSL/TLS 加密支持
- **Boost 1.67.0+**: boost_system, boost_thread, boost_filesystem
- **spdlog**: 日志库
- **jsoncpp**: JSON 处理
- **系统库**: pthread, rt, dl, m


##### 安装脚本示例

以下是一个完整的安装脚本示例：

```bash
#!/bin/bash

# 编译 CubeNet
bazel build //src/p2p_network:p2p_network

# 创建安装目录
INSTALL_DIR=${1:-/usr/local}
mkdir -p $INSTALL_DIR/include/cubenet
mkdir -p $INSTALL_DIR/lib

# 安装头文件
cp -r include/cubenet/* $INSTALL_DIR/include/cubenet/

# 安装静态库
cp bazel-bin/src/p2p_network/p2p_network.a $INSTALL_DIR/lib/

echo "CubeNet installed to $INSTALL_DIR"
echo "Include path: $INSTALL_DIR/include/cubenet"
echo "Library: $INSTALL_DIR/lib/p2p_network.a"
```

使用方法：
```bash
chmod +x install.sh
sudo ./install.sh /usr/local
```

## 开发指南

### 目录结构

```
CubeNet/
├── include/cubenet/    # 公共头文件
│   ├── p2p_network/    # P2P 网络接口
│   ├── routing/        # 路由策略
│   ├── gossip/         # 广播协议
│   ├── transport/      # 传输层
│   ├── network/        # 网络层
│   ├── noise/          # Noise 协议
│   └── utils/          # 工具库
├── src/                # 实现文件
├── example/            # 示例代码
│   ├── p2p_node/       # P2P 节点示例
│   ├── tcp_server/     # TCP 服务器示例
│   └── tcp_client/     # TCP 客户端示例
├── test/               # 单元测试
├── integration_test/   # 集成测试
├── conf/               # 配置文件示例
└── third_party/        # 第三方依赖

```

### 运行测试

```bash
# 运行所有单元测试
cd tools/test
sh test_all_without_cov.sh

# 运行集成测试
cd integration_test
sh build_image.sh p2p_node
sh local_deploy.sh run deploy
sh local_deploy.sh integration_test

```

### 代码风格

项目遵循 Google C++ 代码规范，使用 `cpplint` 进行检查：

```bash
# 检查代码风格
python tools/cpplint/cpplint.py <file>
```

## 技术文档

接口文档请参考：
- [接口文档](docs/CubeNetAccessManual.md) - 详细接口说明
- [配置文件示例](./conf/cubenet.conf) - 详细配置说明
- [示例代码](./example/) - 各类使用场景示例
- [配置文件说明](docs%2FCubeNetConfigDescription.md) - 配置文件说明


### 贡献规范

- 遵循代码风格规范
- 添加必要的单元测试
- 更新相关文档
- 确保所有测试通过


## 开源协议

本项目采用 [Apache 2.0](LICENSE) 协议开源。

