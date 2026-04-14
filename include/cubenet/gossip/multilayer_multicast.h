// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_GOSSIP_MULTILAYER_BROADCAST_H_
#define CUBENET_INCLUDE_GOSSIP_MULTILAYER_BROADCAST_H_

#include <memory>
#include <string>
#include <vector>

#include "include/cubenet/gossip/cube_broadcast_impl.h"
#include "include/cubenet/utils/p2p_utils.h"

namespace cubenet {

class MultilayerBroadcast : public CubeBroadastImpl {
public:
    MultilayerBroadcast(const NeighborTableManagerPtr& network_manager,
                              const ConnectionManagerWrapperPtr& connetion_manager);
    virtual ~MultilayerBroadcast();

public:
    bool Initialize(const BroadcastOptions& broadcast_options) override;
    uint32_t BroadcastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
                          uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list,
                          uint32_t priority = 0, uint32_t msg_id = 0, P2pContext ctx = P2pContext(),
                          const ReturnCodesMapPtr& return_codes_map = nullptr) override;
    uint32_t BroadcastMessage(std::shared_ptr<DeliverSession> session,
                          const std::shared_ptr<types::TransportMessage>& message,
                          const std::shared_ptr<GossipInfo>& gossip_info) override;

    uint32_t MulticastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
                            uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list, uint32_t priority = 0,
                            uint32_t msg_id = 0, P2pContext ctx = P2pContext(),
                            const ReturnCodesMapPtr& return_codes_map = nullptr) override;

    uint32_t MulticastMessage(std::shared_ptr<DeliverSession> session,
                            const std::shared_ptr<types::TransportMessage>& message,
                            const std::shared_ptr<GossipInfo>& gossip_info)  override;

private:
    GossipType gossip_type_{kGossipMultilayerMulticast};
    NeighborTableManagerPtr network_manager_{nullptr};
    ConnectionManagerWrapperPtr connection_manager_wrapper_{nullptr};
    BroadcastOptions broadcast_options_;
};

using MultilayerBroadcastPtr = std::shared_ptr<MultilayerBroadcast>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_GOSSIP_MULTILAYER_BROADCAST_H_
