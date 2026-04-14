// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "test/test_p2p_network_impl/ut_p2p_network_impl.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

void UnitTestP2pNetworkImpl::HandleP2pNetworkMessage(
    const std::shared_ptr<DeliverSession>& session,
    const std::shared_ptr<types::TransportMessage>& message) {
    // just for coverage
    auto d = session->GetDeliver();

    session->GetNodeId();
    session->GetNetworkType();
    auto src_xid = message->src_node.Acquire<std::string>();
    auto node_info = std::make_shared<NodeInfo>();
    node_info->SetXid(src_xid);

    d->GetSession();
    d->GetSession(node_info);
    d->GetSession(NetworkType::kTLS);
    d->GetSession(NetworkType::kTCP);
    d->GetSession(NetworkType::kNOISETCP);
    d->GetSession(NetworkPriority::kLEVEL0, true);
    d->GetSession(NetworkPriority::kLEVEL0, false);
    d->GetSession(NetworkType::kNOISETCP, NetworkPriority::kLEVEL0);
    d->GetSessionSize();
    d->GetAllSession();

    P2pNetworkImpl::HandleP2pNetworkMessage(session, message);
}

bool UnitTestP2pNetworkImpl::LoadCacheNeighbors(std::vector<NodeDetail>& cache_seeds) {
    return P2pNetworkImpl::LoadCacheNeighbors(cache_seeds);
}

}  // namespace cubenet