// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/gossip/shortest_path_tree_broadcast.h"

#include <cassert>
#include <memory>
#include <string>
#include <vector>

#include <boost/functional/hash.hpp>

#include "include/cubenet/bloom_filter/bloom_filter.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/routing/cubemlia_table.h"
#include "include/cubenet/transport/connection_manager_wrapper.h"
#include "include/cubenet/transport/node_session.h"
#include "include/cubenet/utils/utils.h"
#include "pamir/cetina/cetina.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

ShortestPathTreeBroadcast::ShortestPathTreeBroadcast(
    const NeighborTableManagerPtr& network_manager,
    const ConnectionManagerWrapperPtr& connection_manager_wrapper)
    : network_manager_(network_manager), connection_manager_wrapper_(connection_manager_wrapper) {}

ShortestPathTreeBroadcast::~ShortestPathTreeBroadcast() {
    CUBE_LOG_WARN("~ShortestPathTreeBroadcast");
}

bool ShortestPathTreeBroadcast::Initialize(const BroadcastOptions& broadcast_options) { return true; }

uint32_t ShortestPathTreeBroadcast::BroadcastMessage(KadKeyPrefix dest_prefix,
                                                 std::shared_ptr<bytes> msg, uint32_t raw_data_type,
                                                 std::vector<KadKeyPtr> dest_node_list,
                                                 uint32_t priority, uint32_t msg_id, P2pContext ctx,
                                                 const ReturnCodesMapPtr& return_codes_map) {
    if (!network_manager_) {
        CUBE_LOG_WARN("ShortestPathTreeBroadcast invalid network_manager, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    if (!connection_manager_wrapper_) {
        CUBE_LOG_WARN(
            "ShortestPathTreeBroadcast invalid connection_manager_wrapper, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }


    auto base_neighbor_table =
        network_manager_->GetNeighborTable(KadKeyPrefixToString(dest_prefix));
    if (!base_neighbor_table) {
        CUBE_LOG_WARN(
            "ShortestPathTreeBroadcast broadcast failed, not found neighbor table of "
            "kadkey_prefix:%s",
            HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }
    uint32_t broadcast_result = CubeErrorCode::kSuccess;

    auto neighbor_table = std::dynamic_pointer_cast<CubemliaTable>(base_neighbor_table);
    auto transport_message = std::make_shared<types::TransportMessage>();
    // maybe different  global host info
    transport_message->src_node = neighbor_table->GetHostNodeInfo()->KadKey()->Get();
    KadKey dest_kad_key = CreateBroadcastAddr(*(neighbor_table->GetHostNodeInfo()->KadKey()));
    // broadcast addr
    transport_message->dest_node = dest_kad_key.Get();
    transport_message->hop_num = 0;
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint32_t send_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    auto send_time = static_cast<uint32_t>(send_timestamp & 0xFFFFFFFF);
    transport_message->send_time = send_time;
    if (msg_id == 0) {
        transport_message->msg_id = TransportMsgIdIns.Id();
    } else {
        transport_message->msg_id = msg_id;
    }

    types::P2pContextMessage p2p_context_msg;
    p2p_context_msg.trace_id = ctx.trace_id_;
    p2p_context_msg.block_height = ctx.block_height_;
    p2p_context_msg.consensus_round = ctx.consensus_round_;
    p2p_context_msg.priority = ctx.priority_;
    size_t pack_size = ssz::SSZObjectView<types::P2pContextMessage>::PackedSize(p2p_context_msg, 0);
    bytes msg_data;
    msg_data.resize(pack_size);
    auto view = ssz::SSZObjectView<types::P2pContextMessage>(
        ssz::Buffer{msg_data.data(), msg_data.size()});
    auto error = view.Pack(p2p_context_msg, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("P2pContextMessage SerializeToString failed");
        return CubeErrorCode::kSszError;
    }
    transport_message->reserved1 = msg_data;

    transport_message->msg_type = raw_data_type;
    transport_message->kadkey_prefix = neighbor_table->GetHostNodeInfo()->GetKadKeyPrefix();
    std::string msg_str(msg->begin(), msg->end());
    transport_message->msg = std::move(msg_str);
    if (priority > NetworkPriority::kLEVEL3) {
        priority = NetworkPriority::kLEVEL3;
    }
    transport_message->priority = priority;

    auto mut_gossip = transport_message->gossip.get();
    mut_gossip->gossip_type = kGossipShortestPathTree;


    boost::hash<std::string> string_hash;
    uint32_t msg_hash =
        string_hash(transport_message->src_node.Acquire<std::string>() + std::to_string(transport_message->msg_id) + std::to_string(transport_message->msg.Size()));
    mut_gossip->msg_hash = msg_hash;

    auto trace_id = ctx.trace_id_;
    auto p2p_priority = ctx.priority_;
    auto block_height = ctx.block_height_;
    auto consensus_round = ctx.consensus_round_;
    auto node_id  = static_cast<uint16_t>(trace_id >> 48);
    auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
    auto counter = static_cast<uint32_t>(trace_id & 0xFFFFFFFF);

    P2pMeshType mesh_type = neighbor_table->GetMeshType();
    if (mesh_type == P2pMeshType::kFullMesh) {
        if (dest_node_list.empty()) {
            /*
            const auto& all_neighbors = neighbor_table->GetAllNeighborRef();

            if (all_neighbors.empty()) {
                CUBE_LOG_ERROR(
                    "ShortestPathTreeBroadcast broadcast for fullmesh network begin failed, no neighbors, msg_id:%u",
                    transport_message->msg_id);
                return false;
            }

            CUBE_LOG_DEBUG("ShortestPathTreeBroadcast broadcast for fullmesh network begin to %u neighbors, msg_id:%u",
                           all_neighbors.size(), transport_message->msg_id);
            */

            auto most_specversion = neighbor_table->GetMostSpecversionFromNodes();

            size_t pack_size =
                ssz::SSZObjectView<types::TransportMessage>::PackedSize(*transport_message, most_specversion);
            std::vector<uint8_t> bytes_msg(pack_size);
            ssz::SSZObjectView<types::TransportMessage> view{ssz::Buffer{bytes_msg.data(), bytes_msg.size()}};
            auto error = view.Pack(*transport_message, most_specversion);
            // using bool MessageLite::SerializeToArray(void* data, int size) const
            if (error != ssz::SSZError::OK) {
                CUBE_LOG_ERROR(
                    "ShortestPathTreeBroadcast broadcast for fullmesh network begin failed, TransportMessage "
                    "SerializeToString "
                    "failed, msg_id:%u",
                    transport_message->msg_id);
                return CubeErrorCode::kSszError;
            }
            auto bytes_msg_ptr = std::make_shared<bytes>(bytes_msg);

            /*
            for (const auto& next_node : all_neighbors)
            {
                if (connection_manager_wrapper_->SendTransportMessage(transport_message, next_node, most_specversion,
                                                                      bytes_msg_ptr)) {
                    CUBE_LOG_DEBUG(
                        "broadcast msg ok, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, "
                        "block_height %u, consensus_round %u, next_node[%s]",
                        trace_id, node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round,
                        HexSubstr(next_node->GetNid()).c_str());
                    CUBE_LOG_DEBUG(
                        "ShortestPathTreeBroadcast begin for fullmesh network ok to send next_node:%s msg_id:%u",
                        HexSubstr(next_node->GetNid()).c_str(), transport_message->msg_id);
                } else {
                    broadcast_result = false;
                    CUBE_LOG_ERROR(
                        "broadcast msg failed, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, "
                        "block_height %u, consensus_round %u, next_node[%s]",
                        trace_id, node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round,
                        HexSubstr(next_node->GetNid()).c_str());
                    CUBE_LOG_ERROR(
                        "ShortestPathTreeBroadcast begin for fullmesh network failed to send next_node:%s msg_id:%u",
                        HexSubstr(next_node->GetNid()).c_str(), transport_message->msg_id);
                }
            } */

            auto self(shared_from_this());
            auto send_callback = [self, this, transport_message, most_specversion, bytes_msg_ptr,
                                  trace_id, node_id, p2p_msg_type, counter, p2p_priority, block_height,
                                  consensus_round, return_codes_map](const NodeInfoPtr& next_node) -> uint32_t {
                auto status = connection_manager_wrapper_->SendTransportMessage(transport_message, next_node, most_specversion,
                                                                      bytes_msg_ptr);
                if (return_codes_map) {
                    return_codes_map->insert(std::make_pair(next_node->GetNid(), status));
                }
                if (status == CubeErrorCode::kSuccess) {
                    CUBE_LOG_DEBUG(
                        "broadcast msg ok, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, "
                        "block_height %u, consensus_round %u, next_node[%s]",
                        trace_id, node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round,
                        HexSubstr(next_node->GetNid()).c_str());
                    CUBE_LOG_DEBUG(
                        "ShortestPathTreeBroadcast begin for fullmesh network ok to send next_node:%s msg_id:%u",
                        HexSubstr(next_node->GetNid()).c_str(), transport_message->msg_id);
                    return status;
                }

                CUBE_LOG_ERROR(
                    "broadcast msg failed, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, "
                    "block_height %u, consensus_round %u, next_node[%s]",
                    trace_id, node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round,
                    HexSubstr(next_node->GetNid()).c_str());
                CUBE_LOG_ERROR(
                    "ShortestPathTreeBroadcast begin for fullmesh network failed to send next_node:%s msg_id:%u",
                    HexSubstr(next_node->GetNid()).c_str(), transport_message->msg_id);

                return status;
            };  // end send_callback

            return neighbor_table->TraverseNeighborAndRun(send_callback);

        } else { // if (dest_node_list.empty())
            CUBE_LOG_DEBUG("ShortestPathTreeBroadcast broadcast for fullmesh network begin to %u part neighbors, msg_id:%u",
                dest_node_list.size(), transport_message->msg_id);

            auto most_specversion = neighbor_table->GetMostSpecversionFromNodes();

            size_t pack_size =
                ssz::SSZObjectView<types::TransportMessage>::PackedSize(*transport_message, most_specversion);
            std::vector<uint8_t> bytes_msg(pack_size);
            ssz::SSZObjectView<types::TransportMessage> view{ssz::Buffer{bytes_msg.data(), bytes_msg.size()}};
            auto error = view.Pack(*transport_message, most_specversion);
            // using bool MessageLite::SerializeToArray(void* data, int size) const
            if (error != ssz::SSZError::OK) {
                CUBE_LOG_ERROR(
                    "ShortestPathTreeBroadcast broadcast for fullmesh network begin failed, TransportMessage "
                    "SerializeToString "
                    "failed, msg_id:%u",
                    transport_message->msg_id);
                return CubeErrorCode::kSszError;
            }
            auto bytes_msg_ptr = std::make_shared<bytes>(bytes_msg);

            for (const auto& next_node : dest_node_list) {
                auto status = connection_manager_wrapper_->SendTransportMessage(transport_message, next_node, most_specversion,
                                                                      bytes_msg_ptr);
                if (return_codes_map) {
                    return_codes_map->insert(std::make_pair(next_node->GetNid(), status));
                }
                if (status == CubeErrorCode::kSuccess) {
                    CUBE_LOG_DEBUG("broadcast msg ok, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, block_height %u, consensus_round %u, next_node[%s]", trace_id,  node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round, HexSubstr(next_node->GetNid()).c_str());
                    CUBE_LOG_DEBUG("ShortestPathTreeBroadcast begin for fullmesh network ok to send next_node:%s msg_id:%u",
                                   HexSubstr(next_node->GetNid()).c_str(), transport_message->msg_id);
                } else {
                    broadcast_result = status;
                    CUBE_LOG_ERROR("broadcast msg failed, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, block_height %u, consensus_round %u, next_node[%s]", trace_id, node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round, HexSubstr(next_node->GetNid()).c_str());
                    CUBE_LOG_ERROR(
                        "ShortestPathTreeBroadcast begin for fullmesh network failed to send next_node:%s msg_id:%u",
                        HexSubstr(next_node->GetNid()).c_str(), transport_message->msg_id);
                }
            }

            return broadcast_result;
        }

    }  // end if (mesh_type == P2pMeshType::kFullMesh)

    std::set<std::string> leaf_nodes;
    for (auto& dest_node : dest_node_list) {
        leaf_nodes.insert(dest_node->Get());
    }
    // get tree branch of dest_node_list on host spt
    std::map<std::string, std::vector<std::string>> tree_branch_result;
    if (leaf_nodes.empty()) {
        tree_branch_result = neighbor_table->GetRoutingStrategy()->QueryTreeBranch();
    } else {
        tree_branch_result = neighbor_table->GetRoutingStrategy()->QueryTreeBranch(leaf_nodes);
    }
    if (tree_branch_result.empty()) {
        CUBE_LOG_ERROR(
            "ShortestPathTreeBroadcast broadcast begin failed, no tree branches, msg_id:%u",
            transport_message->msg_id);
        return CubeErrorCode::kRouteTreeBranchNotFound;
    }

    CUBE_LOG_DEBUG("ShortestPathTreeBroadcast broadcast begin to %u tree branches, msg_id:%u",
                   tree_branch_result.size(), transport_message->msg_id);
    for (auto& branch_item : tree_branch_result) {
        auto& next_node = branch_item.first;
        KadKeyPtr next_node_kadkey = std::make_shared<KadKey>();
        next_node_kadkey->FromString(next_node);
        auto& sub_leaf_nodes = branch_item.second;

        std::stringstream ss;
        mut_gossip->dest_node_list = {};
        for (auto& dest_xid : sub_leaf_nodes) {
            mut_gossip->dest_node_list.PushBack(dest_xid);
            ss << HexSubstr(dest_xid) << " ";
        }
        ss << std::endl;

        if (next_node.empty()) {
            CUBE_LOG_WARN(
                "ShortestPathTreeBroadcast broadcast ignore empty next_node tree branch, leaf:%s",
                ss.str().c_str());
            continue;
        }

        auto status = connection_manager_wrapper_->SendTransportMessage(transport_message, next_node_kadkey);
        if (return_codes_map) {
            return_codes_map->insert(std::make_pair(next_node_kadkey->GetNid(), status));
        }
        if (status == CubeErrorCode::kSuccess) {
            CUBE_LOG_DEBUG(
                "ShortestPathTreeBroadcast begin ok to send branch next_node:%s msg_id:%u "
                "sub_leaf_nodes size:%u leaf:%s",
                HexSubstr(next_node_kadkey->Get()).c_str(), transport_message->msg_id,
                sub_leaf_nodes.size(), ss.str().c_str());
        } else {
            broadcast_result = status;
            CUBE_LOG_WARN(
                "ShortestPathTreeBroadcast begin failed to send branch next_node:%s msg_id:%u "
                "sub_leaf_nodes size:%u leaf:%s",
                HexSubstr(next_node_kadkey->Get()).c_str(), transport_message->msg_id,
                sub_leaf_nodes.size(), ss.str().c_str());
        }
    }

    return broadcast_result;
}

uint32_t ShortestPathTreeBroadcast::BroadcastMessage(std::shared_ptr<DeliverSession> session,
                                                 const std::shared_ptr<types::TransportMessage>& message,
                                                 const std::shared_ptr<GossipInfo>& gossip_info) {
    if (!network_manager_) {
        CUBE_LOG_WARN("ShortestPathTreeBroadcast invalid network_manager, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    if (!connection_manager_wrapper_) {
        CUBE_LOG_WARN(
            "ShortestPathTreeBroadcast invalid connection_manager_wrapper_, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    auto from_nid = node_session->GetNodeId();

    std::string kadkey_prefix_str = "";
    if (message->kadkey_prefix.Size() > 0) {
        kadkey_prefix_str = message->kadkey_prefix.Acquire<std::string>();
    } else {
        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        kadkey_prefix_str = KadKeyPrefixToString(kad_prefix);
    }

    auto base_neighbor_table = network_manager_->GetNeighborTable(kadkey_prefix_str);
    if (!base_neighbor_table) {
        CUBE_LOG_WARN(
            "ShortestPathTreeBroadcast broadcast failed, not found neighbor table of "
            "kadkey_prefix:%s msg_id:%u",
            HexEncode(kadkey_prefix_str).c_str(), message->msg_id);
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }

    auto neighbor_table = std::dynamic_pointer_cast<CubemliaTable>(base_neighbor_table);

    std::set<std::string> leaf_nodes;
    auto& con_gossip = message->gossip;
    auto& dest_node_list = con_gossip->dest_node_list;
    for (std::size_t i = 0; i < dest_node_list.Size(); ++i) {
        if (dest_node_list[i] == neighbor_table->GetHostNodeInfo()->Xid()) {
            // reduce host_node
            continue;
        }
        leaf_nodes.insert(dest_node_list[i].Acquire<std::string>());
    }

    // get tree branch of dest_node_list on host spt
    auto tree_branch_result = neighbor_table->GetRoutingStrategy()->QueryTreeBranch(leaf_nodes);
    if (tree_branch_result.empty()) {
        CUBE_LOG_DEBUG("ShortestPathTreeBroadcast stop, no tree branches, msg_id:%u",
                       message->msg_id);
        return CubeErrorCode::kRouteTreeBranchNotFound;
    }

    uint32_t broadcast_result = CubeErrorCode::kSuccess;
    CUBE_LOG_DEBUG("ShortestPathTreeBroadcast broadcast begin to %u tree branches, msg_id:%u",
                   tree_branch_result.size(), message->msg_id);
    auto mut_gossip = message->gossip.get();
    for (auto& branch_item : tree_branch_result) {
        auto& next_node = branch_item.first;
        if (next_node == message->src_node.Acquire<std::string>()) {
            CUBE_LOG_WARN(
                "ShortestPathTreeBroadcast begin failed to send branch "
                "next_node:%s because send to src, msg_type:%u msg_id:%u "
                "hop_num:%u, circle happen",
                HexSubstr(next_node).c_str(), message->msg_type, message->msg_id,
                message->hop_num);

            {  // metrics
              auto label = std::make_pair("broadcast_or_unicast", "broadcast");
              CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_CIRCLE_HAPPEN_MSG_NUM, label);
            }
            continue;
        }

        KadKeyPtr next_node_kadkey = std::make_shared<KadKey>();
        next_node_kadkey->FromString(next_node);
        auto& sub_leaf_nodes = branch_item.second;

        std::stringstream ss;
        mut_gossip->dest_node_list = {};
        for (auto& dest_xid : sub_leaf_nodes) {
            mut_gossip->dest_node_list.PushBack(dest_xid);
            ss << HexSubstr(dest_xid) << " ";
        }
        ss << std::endl;

        if (next_node.empty()) {
            CUBE_LOG_WARN(
                "ShortestPathTreeBroadcast broadcast ignore empty next_node tree branch, leaf:%s",
                ss.str().c_str());
            continue;
        }

        auto status = connection_manager_wrapper_->SendTransportMessage(message, next_node_kadkey);
        if (status == CubeErrorCode::kSuccess) {
            CUBE_LOG_DEBUG(
                "ShortestPathTreeBroadcast begin ok to send branch next_node:%s msg_id:%u "
                "sub_leaf_nodes size:%u leaf:%s",
                HexSubstr(next_node_kadkey->Get()).c_str(), message->msg_id, sub_leaf_nodes.size(),
                ss.str().c_str());
        } else {
            broadcast_result = status;
            CUBE_LOG_WARN(
                "ShortestPathTreeBroadcast begin failed to send branch next_node:%s msg_id:%u "
                "sub_leaf_nodes size:%u leaf:%s",
                HexSubstr(next_node_kadkey->Get()).c_str(), message->msg_id, sub_leaf_nodes.size(),
                ss.str().c_str());
        }
    }

    return broadcast_result;
}


uint32_t ShortestPathTreeBroadcast::MulticastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
    uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list,
    uint32_t priority, uint32_t msg_id, P2pContext ctx, const ReturnCodesMapPtr& return_codes_map) {
    return CubeErrorCode::kSuccess;
}


uint32_t ShortestPathTreeBroadcast::MulticastMessage(std::shared_ptr<DeliverSession> session,
    const std::shared_ptr<types::TransportMessage>& message,
    const std::shared_ptr<GossipInfo>& gossip_info) {
    return CubeErrorCode::kSuccess;
}

} // namespace cubenet
