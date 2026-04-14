// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_GOSSIP_CUBE_BROADCAST_IMPL_H_
#define CUBENET_INCLUDE_GOSSIP_CUBE_BROADCAST_IMPL_H_

#include <memory>
#include <string>
#include <vector>

#include "include/cubenet/routing/neighbor_table_manager.h"
#include "include/cubenet/transport/connection_manager_wrapper.h"
#include "include/cubenet/bloom_filter/bloom_filter.h"
#include "include/cubenet/transport/deliver_session.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/routing/neighbor_table.h"
#include "include/cubenet/utils/enable_shared_from_base.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/gossip/gossip_filter.h"

namespace cubenet {

class CubeBroadastImpl : public enable_shared_from_base {
public:
    CubeBroadastImpl() = default;
    virtual ~CubeBroadastImpl() = default;

public:
    virtual bool Initialize(const BroadcastOptions& broadcast_options) = 0;
    virtual uint32_t BroadcastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list, uint32_t priority = 0,
                                  uint32_t msg_id = 0, P2pContext ctx = P2pContext(), const ReturnCodesMapPtr& return_codes_map = nullptr) = 0;

    virtual uint32_t BroadcastMessage(std::shared_ptr<DeliverSession> session,
                                  const std::shared_ptr<types::TransportMessage>& message,
                                  const std::shared_ptr<GossipInfo>& gossip_info) = 0;

    virtual uint32_t MulticastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list, uint32_t priority = 0,
                                  uint32_t msg_id = 0, P2pContext ctx = P2pContext(), const ReturnCodesMapPtr& return_codes_map = nullptr) = 0;

    virtual uint32_t MulticastMessage(std::shared_ptr<DeliverSession> session,
                                  const std::shared_ptr<types::TransportMessage>& message,
                                  const std::shared_ptr<GossipInfo>& gossip_info) = 0;

};

using CubeBroadastImplPtr = std::shared_ptr<CubeBroadastImpl>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_GOSSIP_CUBE_BROADCAST_IMPL_H_
