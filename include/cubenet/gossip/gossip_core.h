// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_GOSSIP_GOSSIP_CORE_H_
#define CUBENET_INCLUDE_GOSSIP_GOSSIP_CORE_H_

#include <memory>
#include <string>
#include <vector>

#include "include/cubenet/gossip/gossip_filter.h"
#include "include/cubenet/gossip/shortest_path_tree_broadcast.h"
#include "include/cubenet/gossip/simple_broadcast.h"
#include "include/cubenet/gossip/bfs_path_tree_broadcast.h"
#include "include/cubenet/gossip/multilayer_multicast.h"
#include "include/cubenet/utils/p2p_utils.h"

namespace cubenet {

class GossipCore : public enable_shared_from_base {
public:
    GossipCore(const NeighborTableManagerPtr& network_manager, const std::shared_ptr<ConnectionManagerWrapper>& connection_manager_wrapper);
    virtual ~GossipCore();

public:
    // the first node
    virtual uint32_t BroadcastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list,
                                  uint32_t priority = 0, uint32_t msg_id = 0, P2pContext ctx = P2pContext(),
                                  const ReturnCodesMapPtr& return_codes_map = nullptr);

    virtual uint32_t MulticastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list,
                                  uint32_t priority = 0, uint32_t msg_id = 0, P2pContext ctx = P2pContext(),
                                  const ReturnCodesMapPtr& return_codes_map = nullptr);

    // continue relay
    virtual uint32_t BroadcastMessage(std::shared_ptr<DeliverSession> session,
                                  const std::shared_ptr<types::TransportMessage>& message,
                                  const std::shared_ptr<GossipInfo>& bloom_filter);


    virtual uint32_t MulticastMessage(std::shared_ptr<DeliverSession> session,
                                  const std::shared_ptr<types::TransportMessage>& message,
                                  const std::shared_ptr<GossipInfo>& bloom_filter);

    virtual bool FilterMessage(const std::shared_ptr<types::TransportMessage>& message,
                               std::shared_ptr<GossipInfo>& bloom_filter);

    // Atomically mark whether handler has been executed, prevent concurrent duplicate execution
    // Returns true if this thread obtains execution right (first execution), false if another thread is executing or has executed
    virtual bool TryMarkHandlerExecuting(const std::shared_ptr<types::TransportMessage>& message);

    virtual bool AddData(const std::shared_ptr<types::TransportMessage>& message,
                               std::shared_ptr<GossipInfo>& gossip_info);

   public:
    virtual bool Initialize(const BroadcastOptions& broadcast_options);
    virtual bool Startup();
    virtual bool Shutdown();
    virtual bool ModifyConfig(const std::map<std::string, std::string>& new_config_map);

private:
    std::shared_ptr<IoCtxThreadGroup> thread_group_{nullptr};
    NeighborTableManagerPtr network_manager_{nullptr};
    BroadcastOptions broadcast_options_;
    CubeBroadastImplPtr shortest_path_tree_broadcast_{nullptr};
    CubeBroadastImplPtr simple_broadcast_{nullptr};
    CubeBroadastImplPtr bfs1_path_tree_broadcast_{nullptr};
    CubeBroadastImplPtr multilayer_multicast_{nullptr};
    GossipFilterPtr gossip_filter_{nullptr};
};

using GossipCorePtr = std::shared_ptr<GossipCore>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_GOSSIP_GOSSIP_CORE_H_
