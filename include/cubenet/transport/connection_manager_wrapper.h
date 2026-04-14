// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <map>
#include <mutex>
#include <vector>

#include "include/cubenet/transport/connection_manager.h"
#include "include/cubenet/utils/p2p_utils_struct.h"
#include "include/cubenet/utils/enable_shared_from_base.h"
#include "include/cubenet/utils/memory_stat.h"


namespace cubenet {

using AddNodeCallback = std::function<bool(const NodeInfoPtr&)>;
using RemoveNodeCallback = std::function<bool(const NodeInfoPtr&)>;
using UpdateSRttCallback = std::function<bool(const std::vector<NodeInfoPtr>&)>;

class CubeAdminImpl;
using CubeAdminPtr = std::shared_ptr<CubeAdminImpl>;
using ConnectionManagerPtr = std::shared_ptr<ConnectionManager>;

class ConnectionManagerWrapper : public std::enable_shared_from_this<ConnectionManagerWrapper> {
public:
    ConnectionManagerWrapper(const std::shared_ptr<MessageHandlerManager>& message_handler,
                             const std::shared_ptr<GlobalHost>& global_host,
                             const CubeAdminPtr& cube_admin);
    virtual ~ConnectionManagerWrapper();

    bool Initialize(const CubenetOptions& cubenet_options, const std::vector<NodeDetail>& boot_seeds);
    bool StartUp();
    bool ShutDown();

    bool AddNetwork(const KadKeyPrefix& kadkey_prefix, const HostNodeInfoPtr& host_node_info,
                    const std::vector<NodeDetail>& seeds, RoutingOptions routing_options);
    bool RemoveNetwork(const KadKeyPrefix& kadkey_prefix);
    bool AddNodeList(const KadKeyPrefix& kadkey_prefix, const std::vector<NodeDetail>& add_nodes);
    bool RemoveNodeList(const KadKeyPrefix& kadkey_prefix,
                        const std::vector<NodeDetail>& remove_nodes);
    bool UpdateNodeList(const KadKeyPrefix& kadkey_prefix, const std::vector<NodeDetail>& add_nodes,
                        const std::vector<NodeDetail>& remove_nodes);
    void RegisterVerifyNetworkAccessCallback(const OnVerifyNetworkAccessCallback& cb);
    void RegisterAddNodeCallback(const AddNodeCallback& cb, const std::string& kadkey_prefix);
    void RegisterRemoveNodeCallback(const RemoveNodeCallback& cb, const std::string& kadkey_prefix);
    void RegisterUpdateSRtt(const UpdateSRttCallback& cb, const std::string& kadkey_prefix);

    uint32_t SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message,
                              const NodeInfoPtr& node_info);
    uint32_t SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message, const NodeInfoPtr& node_info,
                              uint32_t most_specversion, const std::shared_ptr<bytes>& bytes_msg_ptr);
    uint32_t SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message, const KadKeyPtr& kadkey,
                              uint32_t most_specversion, const std::shared_ptr<bytes>& bytes_msg_ptr);
    uint32_t SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message,
                              const KadKeyPtr& kadkey);
    uint32_t SendTransportMessage(std::shared_ptr<DeliverSession> session,
                              const std::shared_ptr<types::TransportMessage>& message);

    std::vector<NodeEndPoint> GetNodeEndPoints() const;
    // for unit test
    TransportPtr GetTransport() const;
    std::vector<std::shared_ptr<ConnectionManager>> GetAllConnectionManager() const;
    std::shared_ptr<ConnectionManager> GetConnectionManager(const std::string& kadkey_prefix);
    bool OnCheckFullMeshExist();
    bool OnVerifyNetworkAccess(const std::string& nid, const std::string& pubkey, uint32_t priority);
    uint32_t GetLowerSpecversionFromNodeInfo(const NodeInfoPtr& node_info, uint32_t priority = 0);
    bool SetMemoryStat(const MemoryStatPtr& mem_stat);
    bool DisconnectNode(const NodeInfoPtr& node_info, const std::set<NetworkPriority>& priority_list);

   private:
    void AddInnerHandler();
    void HandleBootstrapJoinRequest(const std::shared_ptr<DeliverSession>& session,
                                    const std::shared_ptr<types::TransportMessage>& message);
    void HandleBootstrapJoinResponse(const std::shared_ptr<DeliverSession>& session,
                                     const std::shared_ptr<types::TransportMessage>& message);
    void HandleFindNodeRequest(const std::shared_ptr<DeliverSession>& session,
                               const std::shared_ptr<types::TransportMessage>& message);
    void HandleFindNodeResponse(const std::shared_ptr<DeliverSession>& session,
                                const std::shared_ptr<types::TransportMessage>& message);
    void HandlePingNode(const std::shared_ptr<DeliverSession>& session,
                        const std::shared_ptr<types::TransportMessage>& message);
    void HandlePongNode(const std::shared_ptr<DeliverSession>& session,
                        const std::shared_ptr<types::TransportMessage>& message);
    void HandleDropNode(const std::shared_ptr<DeliverSession>& session,
                        const std::shared_ptr<types::TransportMessage>& message);
    void HandleNeighborCheckRequest(const std::shared_ptr<DeliverSession>& session,
                                    const std::shared_ptr<types::TransportMessage>& message);
    void HandleNeighborCheckResponse(const std::shared_ptr<DeliverSession>& session,
                                     const std::shared_ptr<types::TransportMessage>& message);
    void DumpNetworks();
    void MetricNetwork();

private:
    CubenetOptions cubenet_options_;

    mutable std::mutex conn_mgr_mutex_;
    std::map<std::string /*KadKeyPrefix*/, std::shared_ptr<ConnectionManager>> conn_mgr_;
    TransportPtr transport_{nullptr};
    GlobalHostPtr global_host_{nullptr};
    MessageHandlerManagerPtr message_handler_{nullptr};
    std::vector<NodeDetail> boot_seeds_;

    std::shared_ptr<IoCtxThreadGroup> connection_thread_group_;
    std::shared_ptr<Timer> dump_networks_timer_;
    std::shared_ptr<Timer> metric_network_timer_;

    std::chrono::milliseconds metric_network_interval_ = std::chrono::milliseconds(DEFAULT_METRIC_NETWORK_INTERVAL_MS);

    std::atomic<bool> started_{false};
    CubeAdminPtr cube_admin_{nullptr};

    MemoryStatPtr mem_stat_{nullptr};
};

using ConnectionManagerWrapperPtr = std::shared_ptr<ConnectionManagerWrapper>;

}  // namespace cubenet
