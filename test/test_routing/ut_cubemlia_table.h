// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_TEST_UT_P2P_NETWORK_IMPL_H_
#define CUBENET_TEST_UT_P2P_NETWORK_IMPL_H_

#include "include/cubenet/routing/cubemlia_table.h"
#include "include/cubenet/routing/neighbor_table_impl.h"

namespace cubenet {

class UnitTestCubemliaTable : public CubemliaTable {
public:
    UnitTestCubemliaTable(const HostNodeInfoPtr& host_node_info,
                          const ConnectionManagerWrapperPtr& conn_mgr_wrapper,
                          const CubeAdminPtr& cube_admin);
    // just trun protected function to public function
    std::vector<NodeInfoPtr> PickRandomNodes(uint32_t node_size) const override;
    // std::vector<NodeInfoPtr> PickRandomNodes(uint32_t node_size,
    //                                          const std::shared_ptr<BloomFilter>& filter,
    //                                          bool include_ping_nodes = false) const override;

    bool AddNode(const NodeInfoPtr& ninfo) override;

    // sync routing info in timer
    void UpdateRoutingTable() override;
    // RoutingExchangeMessage for whole routing table to random neighbor
    bool SendWholeRoutingMessage() override;
    // remove node will trigger RoutingExchangeDelNodeMessage
    bool SendDelNodeRoutingMessage(const std::vector<NodeInfoPtr>& node_info_list) override;
    // add node will trigger RoutingExchangeAddNodeMessage
    bool SendAddNodeRoutingMessage(const std::vector<NodeInfoPtr>& node_info_list) override;
};
using UnitTestCubemliaTablePtr = std::shared_ptr<UnitTestCubemliaTable>;

class UnitTestNeighborTableImpl : public NeighborTableImpl {
private:
    std::vector<NodeInfoPtr> empty_neighbor_vec_;
public:
    void Bootstrap() { NeighborTableImpl::Bootstrap(); }

    bool AddNode(const NodeInfoPtr& ninfo) { return NeighborTableImpl::AddNode(ninfo); }

    bool RemoveNode(const NodeInfoPtr& ninfo) { return NeighborTableImpl::RemoveNode(ninfo); }

    bool Initialize(const std::vector<NodeDetail>& boot_seeds,
                    RoutingOptions routing_options) override {
        return true;
    }
    bool Initialize(const std::vector<NodeDetail>& boot_seeds,
                    RoutingOptions routing_options, UnicastOptions unicast_options) override {
        return true;
    }
    bool Startup() override { return true; }
    bool Shutdown() override { return true; }
    void HandleRoutingExchangeMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message) override {
        return;
    }
    const HostNodeInfoPtr& GetHostNodeInfo() const override { return host_node_info_; }
    uint32_t SendMessage(KadKey dest_node, std::shared_ptr<bytes> msg, uint32_t raw_data_type,
                     uint32_t priority = 0, uint32_t msg_id = 0, P2pContext ctx = P2pContext()) override {
        return 0;
    }
    uint32_t SendDirectMessage(KadKey dest_node, std::shared_ptr<bytes> msg, uint32_t raw_data_type,
                           uint32_t priority = 0, uint32_t msg_id = 0, P2pContext ctx = P2pContext()) override {
        return 0;
    }
    uint32_t SendToClosestNode(const std::shared_ptr<types::TransportMessage>& message) override {
        return 0;
    }
    const std::vector<NodeInfoPtr>& GetAllNeighborRef() const override {
      return empty_neighbor_vec_;
    }
    std::vector<NodeInfoPtr> GetAllNeighbor() const override {
      std::vector<NodeInfoPtr> v;
      return v;
    }
    std::vector<NodeInfoPtr> GetAllNetNode() const override { return {}; }
    uint32_t GetNeighborSize() const override { return 0; }
    uint32_t GetAllNetNodeSize() const override { return 0; }
    std::vector<NodeInfoPtr> GetRandomNeighbor(uint32_t number_to_get) const override { return {}; }
    std::vector<NodeInfoPtr> GetDijkstraSubNeighbor(const std::string& from) override { return {}; }
    NodeInfoPtr QueryNode(const std::string& xid, bool use_xid = true) const override {
        return nullptr;
    }
    bool CheckNodeExistAndReachable(const std::string& nid) const override { return true; }
    bool CheckAllowNode(const std::string& nid, const std::string& pub_key) override {
        return true;
    }
    RoutingStrategyPtr GetRoutingStrategy() const override { return nullptr; };
    float GetRoutePathRtt(const std::string& to) const override { return 0.0; }
    P2pMeshType GetMeshType() const override { return P2pMeshType::kFullMesh; }

   public:
    HostNodeInfoPtr host_node_info_;
};

}  // namespace cubenet

#endif  // CUBENET_TEST_UT_P2P_NETWORK_IMPL_H_
