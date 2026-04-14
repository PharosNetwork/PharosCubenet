// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/gossip/multilayer_multicast.h"

#include <cassert>
#include <memory>
#include <string>
#include <vector>
#include <map>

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

MultilayerBroadcast::MultilayerBroadcast(
    const NeighborTableManagerPtr& network_manager,
    const ConnectionManagerWrapperPtr& connection_manager_wrapper)
    : network_manager_(network_manager), connection_manager_wrapper_(connection_manager_wrapper) {}

MultilayerBroadcast::~MultilayerBroadcast() {
    CUBE_LOG_WARN("~MultilayerBroadcast");
}

bool MultilayerBroadcast::Initialize(const BroadcastOptions& broadcast_options) {
    broadcast_options_ = broadcast_options;
    CUBE_LOG_DEBUG("MultilayerBroadcast repeat_count:%u", broadcast_options_.mul_multicast_.relay_repeat_count_);
    return true;
}

uint32_t MultilayerBroadcast::MulticastMessage(KadKeyPrefix dest_prefix,
                                                 std::shared_ptr<bytes> msg, uint32_t raw_data_type,
                                                 std::vector<KadKeyPtr> dest_node_list,
                                                 uint32_t priority, uint32_t msg_id, P2pContext ctx,
                                                 const ReturnCodesMapPtr& return_codes_map) {
    if (dest_node_list.empty()) {
        CUBE_LOG_WARN("MultilayerBroadcast empty dest_node_list, broadcast failed");
        return CubeErrorCode::kInvalidAddress;
    }

    if (!network_manager_) {
        CUBE_LOG_WARN("MultilayerBroadcast invalid network_manager, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    if (!connection_manager_wrapper_) {
        CUBE_LOG_WARN(
            "MultilayerBroadcast invalid connection_manager_wrapper, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }
    auto conn_manager = connection_manager_wrapper_->GetConnectionManager(KadKeyPrefixToString(dest_prefix));
    if (!conn_manager) {
        CUBE_LOG_WARN(
            "MultilayerBroadcast invalid connection_manager of kadkey_prefix:%s, broadcast failed", HexEncode(KadKeyPrefixToString(dest_prefix)));
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }

    auto base_neighbor_table =
        network_manager_->GetNeighborTable(KadKeyPrefixToString(dest_prefix));
    if (!base_neighbor_table) {
        CUBE_LOG_WARN(
            "MultilayerBroadcast broadcast failed, not found neighbor table of "
            "kadkey_prefix:%s",
            HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }

    auto seeds = conn_manager->GetAllSeeds();
    if (seeds.empty()) {
        CUBE_LOG_WARN(
            "MultilayerBroadcast empty seeds of kadkey_prefix:%s, broadcast failed", HexEncode(KadKeyPrefixToString(dest_prefix)));
        return CubeErrorCode::kInvalidAddress;
    }

    auto find_seed_call = [&seeds](const std::string& nid) -> bool {
        for (const auto& seed : seeds) {
            if (seed.nid_ == nid) {
                return true;
            }
        }
        return false;
    };

    std::vector<NodeInfoPtr> neighbor_dest;
    std::vector<std::string> relay_dest;
    uint32_t ignore_count = 0;

    for (const auto& dest_node_kad : dest_node_list) {
        auto nid = dest_node_kad->GetNid();
        if (!find_seed_call(nid)) {
            CUBE_LOG_WARN(
                "MultilayerBroadcast ignore dest_node:%s, because not in seeds", HexSubstr(nid));
            ++ignore_count;
            continue;
        }
        auto dest_node =  base_neighbor_table->QueryNode(nid, false);
        if (dest_node) {
            neighbor_dest.push_back(dest_node);
        } else {
            // store nid
            relay_dest.push_back(dest_node_kad->GetNid());
        }
    }
    if (neighbor_dest.empty()) {
        CUBE_LOG_ERROR(
            "MultilayerBroadcast neighbor_dest:%zu empty, broadcast failed", neighbor_dest.size());
        return CubeErrorCode::kInvalidAddress;
    }

    CUBE_LOG_DEBUG(
        "MultilayerBroadcast ignore_count:%u neighbor_dest:%zu relay_dest:%zu", ignore_count, neighbor_dest.size(), relay_dest.size());
    std::map<std::string, std::vector<std::string>> distribute_map;

    auto distribute_relaydest_callback = [&neighbor_dest, &relay_dest, &distribute_map](uint32_t repeat_count) {
        // Get count of buckets and balls
        uint32_t a = neighbor_dest.size();
        uint32_t b = relay_dest.size();
        uint32_t c = repeat_count;


        // Initialize result map
        for (const auto& item : neighbor_dest) {
            auto bucket = item->GetNid();
            distribute_map[bucket] = {};
        }

        // Input validation
        if (a == 0) {
            return;
        }
        if (b == 0) {
            return;
        }
        if (c == 0) {
            c = 1;
        } else if (c > a) {
            c = a;
        }

        // Calculate total allocation tasks
        // uint32_t totalTasks = b * c;

        // Calculate base task count and remaining tasks for each bucket
        // uint32_t base = totalTasks / a;    // Minimum tasks assigned to each bucket
        // uint32_t extra = totalTasks % a;   // Extra tasks distributed to the first extra buckets

        // Assign c different buckets for each ball
        uint32_t bucket_index = 0; // Current bucket index for allocation
        for (uint32_t i = 0; i < b; ++i) { // Iterate through each ball
            // Assign c different buckets for current ball
            for (uint32_t j = 0; j < c; ++j) {
                // Select bucket (cyclically iterate neighbor_dest)
                uint32_t current_bucket = (bucket_index + j) % a;
                distribute_map[neighbor_dest[current_bucket]->GetNid()].push_back(relay_dest[i]);
            }
            // Update bucketIndex as starting bucket for next round allocation
            bucket_index = (bucket_index + c) % a;
        }

        return;
    };

    uint32_t repeat_count = broadcast_options_.mul_multicast_.relay_repeat_count_;
    CUBE_LOG_DEBUG("MultilayerBroadcast repeat_count:%u", repeat_count);
    distribute_relaydest_callback(repeat_count);
    for (const auto& item : distribute_map) {
        CUBE_LOG_DEBUG("MultilayerBroadcast neighbor_dest:%s in charge of relay_dest size:%u", HexSubstr(item.first), item.second.size());
        for (const auto& relay_item : item.second) {
            CUBE_LOG_DEBUG("MultilayerBroadcast neighbor_dest:%s in charge of relay_dest:%s", HexSubstr(item.first), HexSubstr(relay_item));
        }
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
    // multilayer multicast type
    mut_gossip->gossip_type = kGossipMultilayerMulticast;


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

    CUBE_LOG_DEBUG("MultilayerBroadcast broadcast begin to neighbor_dest:%zu, relay_dest:%zu msg_id:%u", neighbor_dest.size(), relay_dest.size(), transport_message->msg_id);

    for (const auto& next_node : neighbor_dest) {
        auto& relay_dest_nodes_vec = distribute_map[next_node->GetNid()];

        mut_gossip->dest_node_list = {};
        for (const auto& relay_dest_node : relay_dest_nodes_vec) {
            mut_gossip->dest_node_list.PushBack(relay_dest_node);
        }

        auto status = connection_manager_wrapper_->SendTransportMessage(transport_message, next_node);
        if (return_codes_map) {
            return_codes_map->insert(std::make_pair(next_node->GetNid(), status));
        }
        if (status == CubeErrorCode::kSuccess) {

            CUBE_LOG_DEBUG("broadcast msg ok, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, block_height %u, consensus_round %u, next_node[%s]", trace_id,  node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round, HexSubstr(next_node->GetNid()).c_str());
            CUBE_LOG_DEBUG("MultilayerBroadcast begin to send next_node:%s msg_id:%u",
                           HexSubstr(next_node->GetNid()).c_str(), transport_message->msg_id);
        } else {
            broadcast_result = status;
            CUBE_LOG_ERROR("broadcast msg failed, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, block_height %u, consensus_round %u, next_node[%s]", trace_id, node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round, HexSubstr(next_node->GetNid()).c_str());
            CUBE_LOG_ERROR(
                "MultilayerBroadcast begin failed to send next_node:%s msg_id:%u",
                HexSubstr(next_node->GetNid()).c_str(), transport_message->msg_id);
        }
    }

    return broadcast_result;
}

uint32_t MultilayerBroadcast::MulticastMessage(std::shared_ptr<DeliverSession> session,
                                                 const std::shared_ptr<types::TransportMessage>& message,
                                                 const std::shared_ptr<GossipInfo>& gossip_info) {
    if (!network_manager_) {
        CUBE_LOG_WARN("MultilayerBroadcast invalid network_manager, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    if (!connection_manager_wrapper_) {
        CUBE_LOG_WARN(
            "MultilayerBroadcast invalid connection_manager_wrapper_, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    auto& con_gossip = message->gossip;
    auto& dest_node_list = con_gossip->dest_node_list;
    if (dest_node_list.Size() == 0) {
        // no need relay, abort multicast
        CUBE_LOG_DEBUG("MultilayerBroadcast abort, empty dest_node_list");
        return CubeErrorCode::kInvalidAddress;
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
            "MultilayerBroadcast broadcast failed, not found neighbor table of "
            "kadkey_prefix:%s msg_id:%u",
            HexEncode(kadkey_prefix_str).c_str(), message->msg_id);
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }

    auto all_neighbor_tables = network_manager_->GetAllNeighborTable();
    std::shared_ptr<CubemliaTable> full_neighbor_table = nullptr;
    for (const auto& base_neighbor_table_item : all_neighbor_tables) {
        auto neighbor_table = std::dynamic_pointer_cast<CubemliaTable>(base_neighbor_table_item);
        P2pMeshType mesh_type = neighbor_table->GetMeshType();
        if (mesh_type == P2pMeshType::kFullMesh) {
            full_neighbor_table = neighbor_table;
            break;
        }
    }

    if (!full_neighbor_table) {
        CUBE_LOG_WARN(
            "MultilayerBroadcast broadcast failed, not found fullmesh neighbor table"
            "kadkey_prefix:%s msg_id:%u",
            HexEncode(kadkey_prefix_str).c_str(), message->msg_id);
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }

    std::vector<NodeInfoPtr> relay_nodes;
    for (std::size_t i = 0; i < dest_node_list.Size(); ++i) {
        auto dest_nid = dest_node_list[i].Acquire<std::string>();
        auto node_info = full_neighbor_table->QueryNode(dest_nid, false);
        if (!node_info) {
            CUBE_LOG_WARN("MultilayerBroadcast relay failed, ignore dest_node:%s, not in neighbors, msg_id:%u", HexSubstr(dest_nid), message->msg_id);
            continue;
        }
        relay_nodes.push_back(node_info);
    }

    if (relay_nodes.empty()) {
        CUBE_LOG_WARN("MultilayerBroadcast relay failed, empty relay_nodes, msg_id:%u", message->msg_id);
        return CubeErrorCode::kInvalidAddress;
    }

    uint32_t broadcast_result = CubeErrorCode::kSuccess;
    CUBE_LOG_DEBUG("MultilayerBroadcast broadcast relay begin to %zu dest , msg_id:%u",
                   relay_nodes.size(), message->msg_id);

    auto mut_gossip = message->gossip.get();
    for (auto& next_node : relay_nodes) {
        mut_gossip->dest_node_list = {};
        auto status = connection_manager_wrapper_->SendTransportMessage(message, next_node);
        if (status == CubeErrorCode::kSuccess) {
            CUBE_LOG_DEBUG(
                "MultilayerBroadcast begin ok to send next_node:%s msg_id:%u ",
                HexSubstr(next_node->GetNid()).c_str(), message->msg_id);
        } else {
            broadcast_result = status;
            CUBE_LOG_DEBUG(
                "MultilayerBroadcast begin failed to send next_node:%s msg_id:%u ",
                HexSubstr(next_node->GetNid()).c_str(), message->msg_id);
        }
    }

    return broadcast_result;
}

uint32_t MultilayerBroadcast::BroadcastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
    uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list,
    uint32_t priority, uint32_t msg_id, P2pContext ctx, const ReturnCodesMapPtr& return_codes_map) {
    return CubeErrorCode::kSuccess;
}

uint32_t MultilayerBroadcast::BroadcastMessage(std::shared_ptr<DeliverSession> session,
    const std::shared_ptr<types::TransportMessage>& message,
    const std::shared_ptr<GossipInfo>& gossip_info) {
    return CubeErrorCode::kSuccess;
}

} // namespace cubenet
