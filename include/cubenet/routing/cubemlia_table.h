// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ROUTING_CUBEMLIA_TABLE_H_
#define CUBENET_INCLUDE_ROUTING_CUBEMLIA_TABLE_H_

#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "include/cubenet/bloom_filter/bloom_filter.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/network/channel.h"
#include "include/cubenet/transport/deliver_session.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/routing/neighbor_table_impl.h"
#include "include/cubenet/routing/routing_strategy.h"
#include "include/cubenet/transport/transport.h"
#include "include/cubenet/transport/connection_manager_wrapper.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/routing/routing_utils.h"

namespace cubenet {

class CubeQuery;

struct NodeInfoCmpLesser {
    bool operator()(const NodeInfoPtr& na, const NodeInfoPtr& nb) const {
        return na->Xid() < nb->Xid();
    }
};
using SendAllNeighborsCallback = std::function<uint32_t(const NodeInfoPtr& next_node)>;

class CubeAdminImpl;
using CubeAdminPtr = std::shared_ptr<CubeAdminImpl>;

class CubemliaTable : public NeighborTableImpl {
public:
    CubemliaTable(const HostNodeInfoPtr& host_node_info,
                  const ConnectionManagerWrapperPtr& connection_manager_wrapper,
                  const CubeAdminPtr& cube_admin);
    virtual ~CubemliaTable();

public:
    bool Initialize(const std::vector<NodeDetail>& boot_seeds, RoutingOptions routing_options) override;
    bool Initialize(const std::vector<NodeDetail>& boot_seeds, RoutingOptions routing_options,
                    UnicastOptions unicast_options) override;
    bool Startup() override;
    bool Shutdown() override;

    void HandleRoutingExchangeMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message) override;

    const HostNodeInfoPtr& GetHostNodeInfo() const override;
    uint32_t SendMessage(KadKey dest_node, std::shared_ptr<bytes> msg, uint32_t raw_data_type,
                     uint32_t priority = 0, uint32_t msg_id = 0, P2pContext ctx = P2pContext()) override;
    uint32_t SendDirectMessage(KadKey dest_node, std::shared_ptr<bytes> msg, uint32_t raw_data_type,
                           uint32_t priority = 0, uint32_t msg_id = 0, P2pContext ctx = P2pContext()) override;
    uint32_t SendToClosestNode(const std::shared_ptr<types::TransportMessage>& message) override;

    // only focus nodes which connected with host
    const std::vector<NodeInfoPtr>& GetAllNeighborRef() const override;
    std::vector<NodeInfoPtr> GetAllNeighbor() const override;
    std::vector<NodeInfoPtr> GetRandomNeighbor(uint32_t number_to_get) const override;
    std::vector<NodeInfoPtr> GetDijkstraSubNeighbor(const std::string& from) override;
    NodeInfoPtr QueryNode(const std::string& xid, bool use_xid = true) const override;
    // focus nodes which is in this network, regardless of connection state
    std::vector<NodeInfoPtr> GetAllNetNode() const override;

    // nodes in neighbor_table(connecting with local host)
    uint32_t GetNeighborSize() const override;
    // nodes in routing_table(may not connecting with local host)
    uint32_t GetAllNetNodeSize() const override;

    std::vector<NodeInfoPtr> GetMstSubNodes();

    // Check whether the node exists on the network and is reachable
    bool CheckNodeExistAndReachable(const std::string& nid) const override;
    // check nid exist in allow_nodes_map
    bool CheckAllowNode(const std::string& nid, const std::string& pub_key) override;
    RoutingStrategyPtr GetRoutingStrategy() const override;

    float GetRoutePathRtt(const std::string& to) const override;
    P2pMeshType GetMeshType() const override;
    void CalculateMostSpecversionFromNodes();
    uint32_t GetMostSpecversionFromNodes();
    uint32_t TraverseNeighborAndRun(SendAllNeighborsCallback callback);
    void CheckDijkstraTable();

protected:
    // void Bootstrap() override;
    bool AddNode(const NodeInfoPtr& ninfo) override;
    bool RemoveNode(const NodeInfoPtr& ninfo) override;
    bool RemoveNode(const std::string& xid);

    virtual NodeInfoPtr PickRandomNode() const;
    virtual std::vector<NodeInfoPtr> PickRandomNodes(uint32_t node_size) const;

    // sync routing info in timer
    virtual void UpdateRoutingTable();
    virtual void PrintRoutingTable();
    virtual void CheckDijkstraTableAndAllNodes();
    // RoutingExchangeMessage for whole routing table to random neighbor
    virtual bool SendWholeRoutingMessage();
    // remove node will trigger RoutingExchangeDelNodeMessage
    virtual bool SendDelNodeRoutingMessage(const std::vector<NodeInfoPtr>& node_info_list);
    // add node will trigger RoutingExchangeAddNodeMessage
    virtual bool SendAddNodeRoutingMessage(const std::vector<NodeInfoPtr>& node_info_list);
    // ProtoProtoRoutingExchangeHashReqMessage to random neighbor

    virtual NodeInfoPtr QueryNextRouteNode(const NodeInfoPtr& node_info,
                                           UnicastType unicast_type = kUnicastShortestPathTree);
    virtual NodeInfoPtr QueryNextRouteNode(const std::string& xid,
                                           UnicastType unicast_type = kUnicastShortestPathTree);

    // recalculate routing path in timer
    virtual void RecalculateRouting();

    bool OnAddNode(const NodeInfoPtr node_info);
    bool OnRemoveNode(const NodeInfoPtr node_info);
    bool OnUpdateSRtt(const std::vector<NodeInfoPtr>& node_infos);
    bool UpdatePathSRtt(const std::vector<NodeInfoPtr>& node_infos);

    void HandleRoutingExchangeAddMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message);
    void HandleRoutingExchangeDelMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message);
    void HandleRoutingExchangeSyncMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message);
    void HandleRoutingExchangeHashReqMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message);
    void HandleRoutingExchangeHashRspMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message);

private:
    bool SendRoutingExchangeSyncMessage(const NodeInfoPtr& node_info);
    bool SendRoutingExchangeHashReqMessage(const NodeInfoPtr& node_info);

    // Dual-confirmation handshake functions
    // Send handshake message to a specific target node (for dual-confirmation)
    bool SendAddNodeRoutingHandshakeMessage(const types::SszWeightPath& edge, const NodeInfoPtr& target_node);
    // Broadcast fully signed edge to all neighbors (after handshake complete or for old version)
    bool SendAddNodeRoutingBroadcast(const std::vector<NodeInfoPtr>& node_info_list,
                                      const types::SszWeightPath* signed_edge = nullptr);
    // Handle handshake request (to_node signs and returns to from_node)
    void HandleHandshakeRequest(const std::shared_ptr<DeliverSession>& session,
                                 const types::SszWeightPath& edge);
    // Handle handshake response (from_node broadcasts to all neighbors)
    void HandleHandshakeResponse(const std::shared_ptr<DeliverSession>& session,
                                  const types::SszWeightPath& edge);
    // Verify both edge signatures
    bool VerifyEdgeSignatures(const std::string& from_node, const std::string& to_node,
                               float weight, float rtt, uint64_t timestamp,
                               const bytes& from_node_sig, const bytes& to_node_sig);

    // Get node pubkey by xid - tries neighbor table first, then all known nodes
    // Returns empty string if node not found or has no pubkey
    std::string GetNodePubkey(const std::string& node_xid);

    // Security violation handling - remove neighbor and disconnect
    // Parameters:
    //   node_xid: the node that caused the security violation
    //   reason: description of the violation
    //   remove_from_pending: whether to remove from pending_handshakes_ (default true)
    void HandleSecurityViolation(const std::string& node_xid, const std::string& reason,
                                  bool remove_from_pending = true);

    // Check and cleanup expired pending handshakes
    void CheckPendingHandshakes();

private:
    std::chrono::time_point<std::chrono::system_clock> start_time_;
    // record last update neighbors timestamp
    std::chrono::time_point<std::chrono::system_clock> last_update_neighbors_time_;
    HostNodeInfoPtr host_node_info_;
    ConnectionManagerWrapperPtr connection_manager_wrapper_;
    std::shared_ptr<RoutingStrategy> routing_strategy_;
    RoutingOptions routing_options_;
    UnicastOptions unicast_options_;
    std::vector<NodeDetail> boot_seeds_;
    std::mutex boot_seeds_mutex_;
    std::atomic<bool> joined_{false};
    std::atomic<uint32_t> in_nodes_count_;
    std::atomic<uint32_t> out_nodes_count_;
    // key is xid, contain gid and nid, nodes_map store neighbors which connected with host
    std::map<std::string, NodeInfoPtr> nodes_map_;
    // nodes_vec store neighbors which connected with host, same with nodes_map_, using same mutex
    std::vector<NodeInfoPtr> nodes_vec_;
    std::atomic<uint32_t> most_specversion_;
    mutable std::mutex nodes_map_mutex_;

    // Pending handshakes for dual-confirmation mechanism
    // Key: to_node xid, Value: timestamp when handshake was initiated
    std::map<std::string, std::chrono::time_point<std::chrono::system_clock>> pending_handshakes_;
    mutable std::mutex pending_handshakes_mutex_;
    // Handshake timeout in seconds
    static constexpr uint32_t kHandshakeTimeoutSeconds = 30;
    // Signature max age in milliseconds (for replay attack prevention)
    // Note: System uses millisecond timestamps, so this is in milliseconds
    static constexpr uint32_t kSignatureMaxAgeMs = 300000;  // 5 minutes = 300 * 1000 ms

    // mutable std::mutex allow_nodes_map_mutex_;
    std::shared_ptr<IoCtxThreadGroup> cube_thread_group_;
    std::shared_ptr<Timer> routing_sync_timer_;
    std::shared_ptr<Timer> routing_calculate_timer_;
    std::shared_ptr<Timer> print_routing_table_timer_;
    std::shared_ptr<Timer> check_dijjkstra_timer_;
    CubeAdminPtr cube_admin_{nullptr};

    friend class CubeQuery;
};

using CubemliaTablePtr = std::shared_ptr<CubemliaTable>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ROUTING_CUBEMLIA_TABLE_H_
