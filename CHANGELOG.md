# Changelog

All notable changes to the CubeNet project will be documented in this file.

[1.0.0] - 2025-04-14

Added

First open source release of CubeNet, a high-performance decentralized network library designed specifically for blockchain and distributed systems.

Core Features

- **High-Performance Routing Protocol**: Self-developed Cubemlia protocol, using communication latency-based shortest path algorithm, outperforms traditional Kademlia protocol
- **Multiple Broadcast Strategies**: Support for SPT (Shortest Path Tree), BFS (Breadth-First Search), Gossip, and Multicast broadcast algorithms
- **Multi-Protocol Support**: Integrated TCP, TLS, Noise, and WebSocket transport protocols
- **Structured P2P Network**: Supports Kademlia/Cubemlia DHT, suitable for thousand-node scale
- **Multi-Layer Network**: Supports multi-identity nodes and homogeneous multi-chain isolation
- **Secure Communication**: Noise protocol framework, TLS encrypted transport, identity authentication
- **Smart Routing**: Dijkstra shortest path algorithm, automatic avoidance of network partitions
- **Connection Management**: Heartbeat detection, automatic reconnection, whitelist/blacklist management

Architecture

- Modular, extensible, and pluggable network architecture
- Layered design: Application Layer, P2P Network Layer, Transport Layer, Network Layer
- Support for large-scale node efficient network communication
- Elastic network topology with adaptive network node scale

Performance Characteristics

- Supports thousand-node scale stable networking
- Latency optimization based on Cubemlia protocol
- High-concurrency message delivery support
- Automatic handling of dynamic node join/leave

Project Information

CubeNet is self-developed high-performance decentralized network library, designed specifically for blockchain and distributed systems. It has been applied to multiple production systems including blockchain consensus networks , distributed key systems, privacy-preserving computing platforms, and decentralized application backend network layers.
