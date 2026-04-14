// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_IMPL_H_
#define CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_IMPL_H_

#include <memory>
#include <string>
#include <vector>

#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/routing/neighbor_table.h"
#include "include/cubenet/routing/routing_strategy.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/common/struct_define.h"

namespace cubenet {

class DeliverSession;

class NeighborTableImpl : public NeighborTable {
public:
    NeighborTableImpl() = default;
    virtual ~NeighborTableImpl() = default;

public:
    virtual bool Initialize(const std::vector<NodeDetail>& boot_seeds,
                            RoutingOptions routing_options) = 0;
    virtual bool Initialize(const std::vector<NodeDetail>& boot_seeds,
                            RoutingOptions routing_options, UnicastOptions unicast_options) = 0;
    virtual bool Startup() = 0;
    virtual bool Shutdown() = 0;
    virtual void HandleRoutingExchangeMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message) = 0;
    virtual const HostNodeInfoPtr& GetHostNodeInfo() const = 0;
    virtual uint32_t SendMessage(KadKey dest_node, std::shared_ptr<bytes> msg, uint32_t raw_data_type,
                             uint32_t priority = 0, uint32_t msg_id = 0, P2pContext ctx = P2pContext()) = 0;
    virtual uint32_t SendDirectMessage(KadKey dest_node, std::shared_ptr<bytes> msg,
                                   uint32_t raw_data_type, uint32_t priority = 0,
                                   uint32_t msg_id = 0, P2pContext ctx = P2pContext()) = 0;
    virtual uint32_t SendToClosestNode(const std::shared_ptr<types::TransportMessage>& message) = 0;
    virtual const std::vector<NodeInfoPtr>& GetAllNeighborRef() const = 0;
    virtual std::vector<NodeInfoPtr> GetAllNeighbor() const = 0;
    virtual std::vector<NodeInfoPtr> GetAllNetNode() const = 0;
    virtual uint32_t GetNeighborSize() const = 0;
    virtual uint32_t GetAllNetNodeSize() const = 0;
    virtual std::vector<NodeInfoPtr> GetRandomNeighbor(uint32_t number_to_get) const = 0;
    virtual std::vector<NodeInfoPtr> GetDijkstraSubNeighbor(const std::string& from) = 0;
    virtual NodeInfoPtr QueryNode(const std::string& xid, bool use_xid = true) const = 0;
    virtual bool CheckNodeExistAndReachable(const std::string& nid) const = 0;
    virtual bool CheckAllowNode(const std::string& nid, const std::string& pub_key) = 0;
    virtual RoutingStrategyPtr GetRoutingStrategy() const = 0;
    virtual float GetRoutePathRtt(const std::string& to) const = 0;
    virtual P2pMeshType GetMeshType() const = 0;

protected:
    void Bootstrap() override { return; }
    bool AddNode(const NodeInfoPtr& ninfo) override { return true; }
    bool RemoveNode(const NodeInfoPtr& ninfo) override { return true; }
};
using NeighborTableImplPtr = std::shared_ptr<NeighborTableImpl>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_IMPL_H_
