// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <vector>
#include <unordered_map>
#include <mutex>
#include <map>

#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/utils/enable_shared_from_base.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/node_info/node_info.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/transport/deliver.h"
#include "include/cubenet/transport/transport.h"
#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/bloom_filter/bloom_filter.h"
#include "include/cubenet/transport/connection_manager_wrapper.h"
#include "include/cubenet/utils/memory_stat.h"
#include "src/schema/cubenet.ssz.h"

namespace bp = boost::property_tree;

namespace cubenet {

using AddNodeCallback = std::function<bool(const NodeInfoPtr&)>;
using RemoveNodeCallback = std::function<bool(const NodeInfoPtr&)>;
using UpdateSRttCallback = std::function<bool(const std::vector<NodeInfoPtr>&)>;

class ConnectionManagerWrapper;
class CubeQuery;
class CubeAdminImpl;
using CubeAdminPtr = std::shared_ptr<CubeAdminImpl>;

struct BlackNodeInfo {
    NodeInfoPtr node_info_;
    std::chrono::steady_clock::time_point add_time_{std::chrono::steady_clock::now()};
};

class ConnectionManager : public enable_shared_from_base {
public:
    ConnectionManager(const MessageHandlerManagerPtr& message_handler,
                      const GlobalHostPtr& global_host,
                      const HostNodeInfoPtr& host_node_info,
                      const TransportPtr& transport,
                      const CubeAdminPtr& cube_admin,
                      const std::shared_ptr<ConnectionManagerWrapper>& connection_manager_wrapper);
    virtual ~ConnectionManager() = default;

    bool Initialize(const CubenetOptions& cubenet_options, const std::vector<NodeDetail>& boot_seeds, RoutingOptions routing_options);
    bool StartUp();
    bool ShutDown();

    void Bootstrap();
    void Join();
    void FindNode();
    void MetricNetwork();
    void PrintStatus();
    void CheckOutDegreeFull();
    bool UpdateNodeList(const std::vector<NodeDetail>& add_nodes, const std::vector<NodeDetail>& remove_nodes);
    bool AddNodes(const std::vector<NodeDetail>& nodes);
    bool AddNodes(const std::vector<NodeDetail>& nodes, bool call_from_findnode);
    bool RemoveNodes(const std::vector<NodeDetail>& nodes);
    // bool SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message, const NodeInfoPtr& node_info);
    // bool SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message, const KadKeyPtr& kadkey);
    // bool SendTransportMessage(std::shared_ptr<DeliverSession> session, const std::shared_ptr<types::TransportMessage>& message);
    void RegisterAddNodeCallback(const AddNodeCallback& cb);
    void RegisterRemoveNodeCallback(const RemoveNodeCallback& cb);
    void RegisterUpdateSRtt(const UpdateSRttCallback& cb);
    void OnHeartbeatFailed(const std::string& nid);
    void OnSessionDown(const std::string& nid, NetworkType type, NetworkPriority priority);
    void OnHandshakeNidmismatch(const std::string& nid);

    void UpAndDown();
    void PingNode(const std::vector<std::string>& ping_nodes);
    void NeighborCheck();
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
    void RemoveFromWorking(const std::vector<std::string>& all_remove_working);
    void RemoveFromWorkingWithoutSessionDown(const std::vector<std::string>& all_remove_working);

    std::vector<NodeEndPoint> GetNodeEndPoints() const;
    DeliverPtr GetDeliver(const std::string& nid);
    bool DisconnectNode(const NodeInfoPtr& node_info, const std::set<NetworkPriority>& priority_list);
    bool CheckSRtt();
    bool CheckHeartBeat();
    bool CheckWaitingConnect();
    std::vector<NodeInfoPtr> GetBestConnections();
    std::vector<NodeInfoPtr> GetWorkingOutNodes();
    TransportPtr GetTransport() { return transport_; }

    std::vector<std::string> GetFailedPingNodes();
    void AddFailedPingNode(const std::string& nid);
    void DelFailedPingNode(const std::string& nid);
    void ClearFailedPingNode();

    void HandleBootstrapJoinRequest(const std::shared_ptr<DeliverSession>& session, const std::shared_ptr<types::TransportMessage>& message);
    void HandleBootstrapJoinResponse(const std::shared_ptr<DeliverSession>& session, const std::shared_ptr<types::TransportMessage>& message);
    void HandleFindNodeRequest(const std::shared_ptr<DeliverSession>& session, const std::shared_ptr<types::TransportMessage>& message);
    void HandleFindNodeResponse(const std::shared_ptr<DeliverSession>& session, const std::shared_ptr<types::TransportMessage>& message);
    P2pMeshType GetMeshType() const;
    std::map<std::string, NodeInfoPtr> GetAllNodes() { return all_nodes_; }

    bool ModifyConfig(const std::map<std::string, std::string>& new_config_map);
    bool AddBlackLists(const std::set<std::string>& blacklists_set);
    bool RemoveBlackLists(const std::set<std::string>& blacklists_set);

    // get all seeds
    std::vector<NodeDetail> GetAllSeeds();
    bool SetMemoryStat(const MemoryStatPtr& mem_stat);
    bool VerifyNetworkAccess(const std::string& nid, const std::string& pubkey, uint32_t priority);
    NodeInfoPtr QueryNeighborNode(const std::string& nid) const;

    bp::ptree TraverseNetworkInfo();
    bool IsInWorkingConnection(const std::string& nid);

private:
    float GetSRttByRtt(float srtt, float rtt);
    bool IsOutFull();
    // bool IsInFull();
    void AddConnectedNode(NodeInfoPtr node_info);
    bool AddWorkingNode(NodeInfoPtr node_info);
    NodeInfoPtr GetNodeInfoByNid(const std::string& nid) const;

    virtual bool SendBootstrapJoinMessage(std::shared_ptr<DeliverSession> session, const NodeInfoPtr& node_info);
    virtual bool SendFindNodeMessage(const NodeInfoPtr& node_info, uint32_t node_size);
    virtual bool SendFindNodeMessage(const NodeInfoPtr& node_info);
    NodeInfoPtr PickRandomConnectedNode();
    std::vector<NodeInfoPtr> PickRandomNodesInBloomFilter(uint32_t update_endpoint_node_size, const std::shared_ptr<BloomFilter>& filter);
    std::vector<NodeInfoPtr> PickRandomNodes(uint32_t node_size, const std::shared_ptr<BloomFilter>& filter);
    std::vector<NodeInfoPtr> PickRandomNodes(uint32_t node_size);
    void CacheAppNodes();
    bool LoadRuntimeBlackLists();
    void CacheRuntimeBlackLists();
    bool IsWorkingEmpty();
    bool GetDegreeByDeliverSession(const std::string& nid, InOutDegree& degree_type);
    void UpdateNodeEndpoint(NodeInfoPtr to_node_info, const types::NodeDetail& from_node_info, std::shared_ptr<DeliverSession> session);
    bool UpdateHostNodeEndpoints(const std::vector<NodeDetail>& add_nodes);

    void PrintStatusAppNodesMap();
    void PrintStatusAllNodes();
    void PrintStatusWaitingConnectNodes();
    void PrintStatusWaitingRemoveNodes();
    void PrintStatusAllConnections();
    void PrintStatusWaitingUpDownNodes();
    void PrintStatusWorkingConnections();
    void PrintMemoryStat();
    void PrintBlackLists();
    bool RemoveNodeFromNetwork(const NodeInfoPtr& node_info);
    bool CheckSeeds(const NodeInfoPtr& node_info);
    bool MergeNodeEndpoints(const NodeInfoPtr& node_infoa, const NodeInfoPtr& node_infob);
    bool CheckBlacklists(const NodeInfoPtr& node_info);
    bool CheckBlacklists(const std::string& nid);
    bool CheckInAppNodes(const std::string& nid);
    bool VerifyNetworkAccess(const NodeInfoPtr& node_info);
    void PushWorkingMetrics();
    void OnAddNodeAfterConnected(uint32_t lower_spec_version, const std::string& nid, const std::string& pubkey = "");

private:
    // worked connection : <nid, deliverPtr>
    // include : my out connections, my in connection
    std::map<std::string, NodeInfoPtr> working_connections_;
    // waiting pingpong & remove from working
    std::vector<std::string> waiting_up_nodes_;
    std::vector<std::string> waiting_down_nodes_;
    std::vector<std::string> failed_ping_nodes_;
    // waiting connect nodes
    std::unordered_map<std::string, NodeInfoPtr> waiting_connect_nodes_;
    // waiting remove nodes
    std::unordered_map<std::string, NodeInfoPtr> waiting_remove_nodes_;
    // all nodes. map<nid, NodeDetail>
    std::map<std::string, NodeInfoPtr> all_nodes_;
    // node from application layer
    std::map<std::string, NodeDetail> app_nodes_map_;
    std::map<std::string, BlackNodeInfo> black_list_nodes_map_;

    TransportPtr transport_{nullptr};

    // mutex
    mutable std::mutex working_connections_mutex_;
    mutable std::mutex waiting_up_and_down_nodes_mutex_;
    mutable std::mutex all_node_info_mutex_;
    mutable std::mutex waiting_connect_nodes_mutex_;
    mutable std::mutex waiting_remove_nodes_mutex_;
    mutable std::mutex all_nodes_mutex_;
    mutable std::mutex app_nodes_map_mutex_;
    mutable std::mutex black_list_nodes_map_mutex_;

    std::shared_ptr<IoCtxThreadGroup> connection_thread_group_;
    std::shared_ptr<IoCtxThreadGroup> metrics_connection_thread_group_;

    // timer
    std::shared_ptr<Timer> check_conn_timer_;
    std::shared_ptr<Timer> check_remove_timer_;
    std::shared_ptr<Timer> heartbeat_timer_;
    std::shared_ptr<Timer> bootstrap_timer_;
    std::shared_ptr<Timer> find_node_timer_;
    std::shared_ptr<Timer> metric_network_timer_;
    std::shared_ptr<Timer> up_and_down_timer_;
    std::shared_ptr<Timer> pick_good_nodes_timer_;
    std::shared_ptr<Timer> print_timer_;
    std::shared_ptr<Timer> check_out_degree_empty_timer_;
    std::shared_ptr<Timer> delay_callonce_timer_;
    std::shared_ptr<Timer> neighbor_check_timer_;

    std::chrono::milliseconds heartbeat_interval_ = std::chrono::milliseconds(DEFAULT_HEARTBEAT_INTERVAL_MS);
    std::chrono::milliseconds check_connect_interval_ = std::chrono::milliseconds(DEFAULT_CHECK_CONN_INTERVAL_MS);
    std::chrono::milliseconds check_remove_interval_ = std::chrono::milliseconds(DEFAULT_CHECK_CONN_INTERVAL_MS);
    std::chrono::milliseconds check_srtt_interval_ = std::chrono::milliseconds(10 * DEFAULT_HEARTBEAT_INTERVAL_MS);
    std::chrono::milliseconds check_srtt_interval_quick_ = std::chrono::milliseconds(DEFAULT_HEARTBEAT_INTERVAL_MS);
    std::chrono::milliseconds print_interval_ = std::chrono::milliseconds(15000);
    std::chrono::milliseconds check_out_degree_empty_interval_ = std::chrono::milliseconds(3000);
    std::chrono::milliseconds bootstrap_interval_ = std::chrono::milliseconds(DEFAULT_BOOTSTRAP_INTERVAL_MS);
    std::chrono::milliseconds find_node_interval_ = std::chrono::milliseconds(DEFAULT_FINDNODE_INTERVAL_MS);
    std::chrono::milliseconds pingnode_interval_ = std::chrono::milliseconds(DEFAULT_PINGNODE_INTERVAL_MS);
    std::chrono::milliseconds neighbor_check_interval_ = std::chrono::milliseconds(DEFAULT_NEIGHBOR_CHECK_INTERVAL_MS);

    MessageHandlerManagerPtr message_handler_{nullptr};
    GlobalHostPtr global_host_{nullptr};
    HostNodeInfoPtr host_node_info_{nullptr};

    // bootstrap
    std::atomic<bool> joined_{false};  // bootstrap finished
    std::vector<NodeDetail> boot_seeds_;
    std::mutex boot_seeds_mutex_;

    // callback
    AddNodeCallback add_node_callback_{nullptr};
    RemoveNodeCallback remove_node_callback_{nullptr};
    UpdateSRttCallback update_srtt_callback_{nullptr};

    uint32_t max_in_degree_;
    uint32_t max_out_degree_;
    CubenetOptions cubenet_options_;
    ConnectionOptions connection_options_;
    RoutingOptions routing_options_;
    std::unique_ptr<BloomFilter> find_nodes_bloom_filter_;
    mutable std::mutex find_nodes_bloom_filter_mutex_;
    uint64_t conn_counter_;

    std::weak_ptr<ConnectionManagerWrapper> connection_manager_wrapper_;
    CubeAdminPtr cube_admin_{nullptr};
    MemoryStatPtr mem_stat_{nullptr};
    std::mutex runtime_mutex_;
    std::set<std::string> runtime_blacklists_;

    // for unit test
    friend class TestConnectionManagerFixture;

    // for admin
    friend class CubeQuery;

};

using ConnectionManagerPtr = std::shared_ptr<ConnectionManager>;

}  // namespace cubenet
