// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "test/test_routing/ut_cubemlia_table.h"

namespace cubenet {

UnitTestCubemliaTable::UnitTestCubemliaTable(const HostNodeInfoPtr& host_node_info,
                                             const ConnectionManagerWrapperPtr& conn_mgr_wrapper,
                                             const CubeAdminPtr& cube_admin)
    : CubemliaTable(host_node_info, conn_mgr_wrapper, cube_admin) {}

std::vector<NodeInfoPtr> UnitTestCubemliaTable::PickRandomNodes(uint32_t node_size) const {
    return CubemliaTable::PickRandomNodes(node_size);
}

bool UnitTestCubemliaTable::AddNode(const NodeInfoPtr& ninfo) {
    return CubemliaTable::AddNode(ninfo);
}

// std::vector<NodeInfoPtr> UnitTestCubemliaTable::PickRandomNodes(
//     uint32_t node_size, const std::shared_ptr<BloomFilter>& filter, bool include_ping_nodes) const {
//     return CubemliaTable::PickRandomNodes(node_size, filter, include_ping_nodes);
// }

// sync routing info in timer
void UnitTestCubemliaTable::UpdateRoutingTable() { CubemliaTable::UpdateRoutingTable(); }

// RoutingExchangeMessage for whole routing table to random neighbor
bool UnitTestCubemliaTable::SendWholeRoutingMessage() {
    return CubemliaTable::SendWholeRoutingMessage();
}

// remove node will trigger RoutingExchangeDelNodeMessage
bool UnitTestCubemliaTable::SendDelNodeRoutingMessage(
    const std::vector<NodeInfoPtr>& node_info_list) {
    return CubemliaTable::SendDelNodeRoutingMessage(node_info_list);
}

// add node will trigger RoutingExchangeAddNodeMessage
bool UnitTestCubemliaTable::SendAddNodeRoutingMessage(
    const std::vector<NodeInfoPtr>& node_info_list) {
    return CubemliaTable::SendAddNodeRoutingMessage(node_info_list);
}


}  // namespace cubenet