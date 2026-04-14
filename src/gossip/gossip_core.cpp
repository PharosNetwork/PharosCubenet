// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/gossip/gossip_core.h"

#include <memory>
#include <string>
#include <vector>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

GossipCore::GossipCore(const NeighborTableManagerPtr& network_manager,
                       const std::shared_ptr<ConnectionManagerWrapper>& connection_manager_wrapper)
    : thread_group_(std::make_shared<IoCtxThreadGroup>()), network_manager_(network_manager) {
    shortest_path_tree_broadcast_ =
        std::make_shared<ShortestPathTreeBroadcast>(network_manager, connection_manager_wrapper);
    simple_broadcast_ = std::make_shared<SimpleBroadcast>(network_manager, connection_manager_wrapper);
    bfs1_path_tree_broadcast_ =
        std::make_shared<Bfs1PathTreeBroadcast>(network_manager, connection_manager_wrapper);
    multilayer_multicast_ = std::make_shared<MultilayerBroadcast>(network_manager, connection_manager_wrapper);

    gossip_filter_ = std::make_shared<GossipFilter>(thread_group_);
}

GossipCore::~GossipCore() { CUBE_LOG_WARN("~GossipCore"); }

bool GossipCore::Initialize(const BroadcastOptions& broadcast_options) {
    broadcast_options_ = broadcast_options;
    CUBE_LOG_DEBUG("GossipCore repeat_count:%u", broadcast_options_.mul_multicast_.relay_repeat_count_);
    if (!thread_group_->Initialize("cube_gossip", 1)) {
        CUBE_LOG_WARN("GossipCore thread_group init failed");
        return false;
    }

    shortest_path_tree_broadcast_->Initialize(broadcast_options_);
    simple_broadcast_->Initialize(broadcast_options_);
    bfs1_path_tree_broadcast_->Initialize(broadcast_options_);
    multilayer_multicast_->Initialize(broadcast_options_);

    gossip_filter_->Initialize();

    return true;
}

// cubenet.p2p.broadcast_options.strategy: spt
bool GossipCore::ModifyConfig(const std::map<std::string, std::string>& new_config_map) {
    auto ifind = new_config_map.find("cubenet.p2p.broadcast_options.strategy");
    if (ifind != new_config_map.end()) {
        auto strategy = ifind->second;
        if (strategy == "spt") {
            broadcast_options_.type_ = kGossipShortestPathTree;
        } else if (strategy == "bfs1") {
            broadcast_options_.type_ = kGossipBfs1PathTree;
        } else if (strategy == "bfs2") {
            broadcast_options_.type_ = kGossipBfs2PathTree;
        } else if (strategy == "bfs3") {
            broadcast_options_.type_ = kGossipBfs3PathTree;
        } else if (strategy == "sptbfs") {
            broadcast_options_.type_ = kGossipShortestBfsPathTree;
        } else if (strategy == "simple") {
            broadcast_options_.type_ = kGossipSimple;
        } else {
            CUBE_LOG_WARN("Invalid broadcast_options.stategy %s", strategy.c_str());
            return false;
        }
        CUBE_LOG_INFO("gossipcore modifyconfig ok, reset cubenet.p2p.broadcast_options.strategy:%s",
                      strategy);

    }  // end ifind()

    return true;
}

bool GossipCore::Startup() {
    if (!thread_group_->Startup()) {
        CUBE_LOG_WARN("GossipCore thread_group startup failed");
        return false;
    }

    gossip_filter_->Startup();

    return true;
}

bool GossipCore::Shutdown() {
    if (gossip_filter_) {
        gossip_filter_->Shutdown();
    }
    if (thread_group_) {
        // attention: do not set xxx_broadcast nullptr
        thread_group_->Shutdown();
    }

    return true;
}

bool GossipCore::FilterMessage(const std::shared_ptr<types::TransportMessage>& message,
                               std::shared_ptr<GossipInfo>& gossip_info) {
    if (!gossip_filter_) {
        // if gossip_filter not exist, then return false, meaning not been filtered
        return false;
    }

    return gossip_filter_->FilterMessage(message, gossip_info);
}

uint32_t GossipCore::BroadcastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list, uint32_t priority,
                                  uint32_t msg_id, P2pContext ctx, const ReturnCodesMapPtr& return_codes_map) {
    if (!network_manager_) {
        CUBE_LOG_WARN("invalid network_manager, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    if (broadcast_options_.type_ == kGossipShortestPathTree) {
        return shortest_path_tree_broadcast_->BroadcastMessage(dest_prefix, msg, raw_data_type,
                                                               dest_node_list, priority, msg_id, ctx, return_codes_map);
    } else if (broadcast_options_.type_ == kGossipSimple) {
        return simple_broadcast_->BroadcastMessage(dest_prefix, msg, raw_data_type, dest_node_list, priority, msg_id, ctx, return_codes_map);
    } else if (broadcast_options_.type_ == kGossipBfs1PathTree) {
        return bfs1_path_tree_broadcast_->BroadcastMessage(dest_prefix, msg, raw_data_type,
                                                               dest_node_list, priority, msg_id, ctx, return_codes_map);
    } else if (broadcast_options_.type_ == kGossipShortestBfsPathTree) {

        uint32_t broadcast_status = CubeErrorCode::kSuccess;
        ReturnCodesMapPtr shortest_map = nullptr;
        ReturnCodesMapPtr bfs1_map = nullptr;
        if (return_codes_map) {
            shortest_map = std::make_shared<ReturnCodesMap>();
            bfs1_map = std::make_shared<ReturnCodesMap>();
        }
        auto resulta = shortest_path_tree_broadcast_->BroadcastMessage(dest_prefix, msg, raw_data_type,
                                                               dest_node_list, priority, msg_id, ctx, shortest_map);
        auto resultb = bfs1_path_tree_broadcast_->BroadcastMessage(dest_prefix, msg, raw_data_type,
                                                               dest_node_list, priority, msg_id, ctx, bfs1_map);
        if (resulta != CubeErrorCode::kSuccess) {
            broadcast_status = resulta;
        }
        if (resultb != CubeErrorCode::kSuccess) {
            broadcast_status = resultb;
        }
        if (shortest_map && bfs1_map && return_codes_map) {
            // merge two map
            *return_codes_map = *shortest_map;
            for (const auto& pair : *bfs1_map) {
                auto it = return_codes_map->find(pair.first);
                if (it == return_codes_map->end()) {
                    (*return_codes_map)[pair.first] = pair.second;
                } else {
                    // why use std::min? because if one is kSuccess(0), than use kSuccess
                    it->second = std::min(it->second, pair.second);
                }
            }
        }
        return broadcast_status;
    } else {
        CUBE_LOG_WARN("invalid gossip_type:%u, broadcast failed", broadcast_options_.type_);
    }

    return CubeErrorCode::kError;
}


uint32_t GossipCore::MulticastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
    uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list,
    uint32_t priority, uint32_t msg_id, P2pContext ctx, const ReturnCodesMapPtr& return_codes_map) {
    return multilayer_multicast_->MulticastMessage(dest_prefix, msg, raw_data_type, dest_node_list, priority, msg_id, ctx, return_codes_map);
}

uint32_t GossipCore::MulticastMessage(std::shared_ptr<DeliverSession> session,
                                  const std::shared_ptr<types::TransportMessage>& message,
                                  const std::shared_ptr<GossipInfo>& gossip_info) {
    auto gossip = message->gossip;
    auto gossip_type = gossip->gossip_type;
    if (gossip_type != kGossipMultilayerMulticast) {
        CUBE_LOG_WARN("gossip core broadcast failed, invalid gossip_type:%u", gossip_type);
        return CubeErrorCode::kError;
    }

    return multilayer_multicast_->MulticastMessage(session, message, gossip_info);
}

bool GossipCore::AddData(const std::shared_ptr<types::TransportMessage>& message, std::shared_ptr<GossipInfo>& gossip_info) {
    return gossip_filter_->AddData(message, gossip_info);

}

bool GossipCore::TryMarkHandlerExecuting(const std::shared_ptr<types::TransportMessage>& message) {
    return gossip_filter_->TryMarkHandlerExecuting(message);
}


uint32_t GossipCore::BroadcastMessage(std::shared_ptr<DeliverSession> session,
                                  const std::shared_ptr<types::TransportMessage>& message,
                                  const std::shared_ptr<GossipInfo>& gossip_info) {
    auto gossip = message->gossip;
    auto gossip_type = gossip->gossip_type;
    switch (gossip_type) {
        case kGossipSimple: {
            if (simple_broadcast_) {
                return simple_broadcast_->BroadcastMessage(session, message, gossip_info);
            }
            break;
        }

        case kGossipShortestPathTree: {
            if (shortest_path_tree_broadcast_) {
                return shortest_path_tree_broadcast_->BroadcastMessage(session, message, gossip_info);
            }
            break;
        }

        case kGossipBfs1PathTree: {
            if (bfs1_path_tree_broadcast_) {
                return bfs1_path_tree_broadcast_->BroadcastMessage(session, message, gossip_info);
            }
            break;
        }

        default: {
            CUBE_LOG_WARN("gossip core broadcast failed, invalid gossip_type:%u", gossip_type);
            return CubeErrorCode::kError;
        }
    }

    return CubeErrorCode::kError;
}

}  // namespace cubenet
