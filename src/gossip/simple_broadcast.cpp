// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/gossip/simple_broadcast.h"

#include <cassert>
#include <memory>
#include <string>
#include <vector>

#include <boost/functional/hash.hpp>

#include "include/cubenet/bloom_filter/bloom_filter.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/routing/cubemlia_table.h"
#include "include/cubenet/transport/node_session.h"
#include "include/cubenet/transport/transport.h"
#include "include/cubenet/utils/utils.h"
#include "pamir/cetina/cetina.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

SimpleBroadcast::SimpleBroadcast(const NeighborTableManagerPtr& network_manager,
                                 const ConnectionManagerWrapperPtr& connection_manager_wrapper)
    : network_manager_(network_manager), connection_manager_wrapper_(connection_manager_wrapper) {}

SimpleBroadcast::~SimpleBroadcast() { CUBE_LOG_WARN("~SimpleBroadcast"); }

bool SimpleBroadcast::Initialize(const BroadcastOptions& broadcast_options) {
    broadcast_options_ = broadcast_options.simple_broadcast_;
    return true;
}

 uint32_t SimpleBroadcast::BroadcastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
                                       uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list,
                                       uint32_t priority, uint32_t msg_id, P2pContext ctx,
                                       const ReturnCodesMapPtr& return_codes_map) {
    if (!network_manager_) {
        CUBE_LOG_WARN("SimpleBroadcast invalid network_manager, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    if (!connection_manager_wrapper_) {
        CUBE_LOG_WARN("SimpleBroadcast invalid connection_manager_wrapper_, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    auto base_neighbor_table =
        network_manager_->GetNeighborTable(KadKeyPrefixToString(dest_prefix));
    if (!base_neighbor_table) {
        CUBE_LOG_WARN("broadcast failed, not found neighbor table of kadkey_prefix:%s",
                      HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }

    auto neighbor_table = std::dynamic_pointer_cast<CubemliaTable>(base_neighbor_table);

    ///*
    // get random next-relay target
    auto next_neighbor = neighbor_table->GetRandomNeighbor(broadcast_options_.next_relay_num_);
    if (next_neighbor.empty()) {
        CUBE_LOG_WARN("SimpleBroadcast failed, get empty random next neighbors");
        return false;
    }

    int begin_index = 0;
    int end_index = next_neighbor.size() - 1;
    //*/

    /*
    auto next_neighbor = neighbor_table->GetAllNeighbor();
    if (next_neighbor.empty()) {
        return false;
    }

    int hop_num = 0;
    int begin_index = hop_num * broadcast_options_.next_relay_num_;
    int end_index = begin_index + broadcast_options_.next_relay_num_ - 1;
    if (end_index > int(next_neighbor.size() - 1)) {
        end_index = int(next_neighbor.size() - 1);
        begin_index = int(end_index - broadcast_options_.next_relay_num_) >= 0
                          ? (end_index - broadcast_options_.next_relay_num_)
                          : 0;
    }
    */

    assert(begin_index >= 0 && begin_index < static_cast<int>(next_neighbor.size()));
    assert(end_index >= 0 && end_index < static_cast<int>(next_neighbor.size()));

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
    transport_message->msg_type = raw_data_type;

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
        CUBE_LOG_WARN("P2pContextMessage SerializeToString failed");
        return CubeErrorCode::kInvalidAddress;
    }
    transport_message->reserved1 = msg_data;

    transport_message->kadkey_prefix = neighbor_table->GetHostNodeInfo()->GetKadKeyPrefix();
    std::string msg_str(reinterpret_cast<const char*>(msg->data()), msg->size());

    transport_message->msg = std::move(msg_str);
    if (priority > NetworkPriority::kLEVEL3) {
        priority = NetworkPriority::kLEVEL3;
    }
    transport_message->priority = priority;

    auto mut_gossip = transport_message->gossip.get();
    mut_gossip->gossip_type = kGossipSimple;
    for (auto& dest : dest_node_list) {
        mut_gossip->dest_node_list.PushBack(dest->Get());
    }
    boost::hash<std::string> string_hash;
    uint32_t msg_hash =
        string_hash(transport_message->src_node.Acquire<std::string>() + std::to_string(transport_message->msg_id) +
                    transport_message->msg.Acquire<std::string>());
    mut_gossip->msg_hash = msg_hash;

    {
        // add bloom filter
        cubenet::BloomParameters parameters;
        // How many elements roughly do we expect to insert?
        parameters.projected_element_count_ = broadcast_options_.bloom_filter_element_num_;
        // Maximum tolerable false positive probability? (0,1)
        // parameters.false_positive_probability_ = 0.0001; // 1 in 10000
        parameters.false_positive_probability_ =
            broadcast_options_.bloom_filter_false_positive_rate_;
        // Simple randomizer (optional)
        parameters.random_seed_ = RandomUint64();
        if (!parameters) {
            CUBE_LOG_WARN("invalid set of bloom filter parameters, SimpleBroadcast failed");
            return false;
        }
        parameters.compute_optimal_parameters();

        // Instantiate Bloom Filter
        cubenet::BloomFilter filter(parameters);

        // Insert into Bloom Filter
        for (int i = begin_index; i <= end_index; ++i) {
            filter.insert(next_neighbor[i]->Xid());
        }
        filter.insert(neighbor_table->GetHostNodeInfo()->KadKey()->Get());

        auto mut_bloomfilter = mut_gossip->bloom_filter.get();
        filter.PackToProtoBloomFilter(mut_bloomfilter);
    }

    // std::string data;
    // if (!transport_message->SerializeToString(&data)) {
    //     CUBE_LOG_WARN("TransportMessage SerializeToString failed");
    //     return false;
    // }
    // auto bytes_msg = std::make_shared<bytes>(data.begin(), data.end());

    uint32_t broadcast_status = CubeErrorCode::kSuccess;
    CUBE_LOG_DEBUG("SimpleBroadcast broadcast begin to %u nodes, msg_id:%u",
              (end_index - begin_index + 1), transport_message->msg_id);

    auto trace_id = ctx.trace_id_;
    auto p2p_priority = ctx.priority_;
    auto block_height = ctx.block_height_;
    auto consensus_round = ctx.consensus_round_;
    auto node_id  = static_cast<uint16_t>(trace_id >> 48);
    auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
    auto counter = static_cast<uint32_t>(trace_id & 0xFFFFFFFF);

    for (int i = begin_index; i <= end_index; ++i) {
        auto& node_info = next_neighbor[i];

        auto status = connection_manager_wrapper_->SendTransportMessage(transport_message, node_info);
        if (return_codes_map) {
            return_codes_map->insert(std::make_pair(node_info->GetNid(), status));
        }
        if (status == CubeErrorCode::kSuccess) {
            CUBE_LOG_DEBUG("broadcast msg ok, trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, block_height %u, consensus_round %u", trace_id,  node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round);
            CUBE_LOG_DEBUG("SimpleBroadcast begin ok to dest_node:%s msg_id:%u",
                      HexEncode(node_info->Xid()).c_str(), transport_message->msg_id);
        } else {
            CUBE_LOG_WARN("broadcast msg failed,  trace_id[%u], node_id[%u], msg_type %u, counter %u  priority %u, block_height %u, consensus_round %u", trace_id, node_id, p2p_msg_type, counter, p2p_priority, block_height, consensus_round);
            CUBE_LOG_WARN("SimpleBroadcast begin failed to dest_node:%s msg_id:%u",
                     HexEncode(node_info->Xid()).c_str(), transport_message->msg_id);
            broadcast_status = status;
            break;
        }
    }  // end for (const auto& node_info ...)

    return broadcast_status;
}

uint32_t SimpleBroadcast::BroadcastMessage(std::shared_ptr<DeliverSession> session,
                                       const std::shared_ptr<types::TransportMessage>& message,
                                       const std::shared_ptr<GossipInfo>& gossip_info) {
    if (!network_manager_) {
        CUBE_LOG_WARN("SimpleBroadcast invalid network_manager, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    if (!connection_manager_wrapper_) {
        CUBE_LOG_WARN("SimpleBroadcast invalid connection_manager_wrapper_, broadcast failed");
        return CubeErrorCode::kInvalidNetworkManager;
    }

    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    auto from_nid = node_session->GetNodeId();

    auto base_neighbor_table = network_manager_->GetNeighborTable(message->kadkey_prefix.Acquire<std::string>());
    if (!base_neighbor_table) {
        CUBE_LOG_WARN("broadcast failed, not found neighbor table of kadkey_prefix:%s",
                 HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str());
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }

    auto neighbor_table = std::dynamic_pointer_cast<CubemliaTable>(base_neighbor_table);

    ///*
    // get random next-relay target
    auto next_neighbor = neighbor_table->GetRandomNeighbor(broadcast_options_.next_relay_num_);
    if (next_neighbor.empty()) {
        CUBE_LOG_WARN("SimpleBroadcast failed, get empty random next neighbors");
        return CubeErrorCode::kError;
    }
    int begin_index = 0;
    int end_index = next_neighbor.size() - 1;
    //*/

    /*
    auto next_neighbor = neighbor_table->GetAllNeighbor();
    if (next_neighbor.empty()) {
        return false;
    }

    int hop_num = message->hop_num();
    int begin_index = hop_num * broadcast_options_.next_relay_num_;
    int end_index = begin_index + broadcast_options_.next_relay_num_ - 1;
    if (end_index > int(next_neighbor.size() - 1)) {
        end_index = int(next_neighbor.size() - 1);
        begin_index = int(end_index - broadcast_options_.next_relay_num_) >= 0
                          ? (end_index - broadcast_options_.next_relay_num_)
                          : 0;
    }
    */

    assert(begin_index >= 0 && begin_index < static_cast<int>(next_neighbor.size()));
    assert(end_index >= 0 && end_index < static_cast<int>(next_neighbor.size()));

    auto gossip = message->gossip;
    auto pro_bloom_filter = gossip->bloom_filter;
    uint32_t ignore_nodes = 0;
    std::vector<uint32_t> insert_index_list;

    if (gossip_info && gossip_info->bloom_filter_) {
        // Instantiate Bloom Filter
        auto filter = std::make_shared<BloomFilter>();
        filter->UnpackFromProtoBloomFilter(*pro_bloom_filter);

        // why lock?
        // because maybe two or more threads will get same gossip_info
        std::unique_lock<std::mutex> lock(gossip_info->bf_mutex_);
        auto bloom_filter = gossip_info->bloom_filter_;

        // union(merge) bloom filter
        *bloom_filter |= *filter;

        // filter nodes already in bloom filter
        // for (auto it = next_neighbor.begin(); it != next_neighbor.end();) {
        for (int i = begin_index; i <= end_index; ++i) {
            if (bloom_filter->contains(next_neighbor[i]->Xid())) {
                ++ignore_nodes;
                CUBE_LOG_DEBUG(
                    "SimpleBroadcast bloom filter contains node:%s, hop_num:%u", HexSubstr(next_neighbor[i]->Xid()), message->hop_num);
            } else {
                // Insert the rest nodes in next_neighbor
                bloom_filter->insert(next_neighbor[i]->Xid());
                insert_index_list.push_back(i);
            }
        }

        if (insert_index_list.empty()) {
            CUBE_LOG_INFO(
                "SimpleBroadcast abort relay broadcast, all neighbors in bloom filter, final "
                "hop_num:%u msg_id:%u ignore_nodes:%u",
                message->hop_num, message->msg_id, ignore_nodes);
            return CubeErrorCode::kInvalidAddress;
        }

        bloom_filter->insert(neighbor_table->GetHostNodeInfo()->KadKey()->Get());

        auto mut_gossip = message->gossip.get();
        auto mut_bloomfilter = mut_gossip->bloom_filter.get();
        bloom_filter->PackToProtoBloomFilter(mut_bloomfilter);
    } else {
        // Instantiate Bloom Filter
        auto bloom_filter = std::make_shared<BloomFilter>();
        bloom_filter->UnpackFromProtoBloomFilter(*pro_bloom_filter);
        // filter nodes already in bloom filter
        // for (auto it = next_neighbor.begin(); it != next_neighbor.end();) {
        for (int i = begin_index; i <= end_index; ++i) {
            if (bloom_filter->contains(next_neighbor[i]->Xid())) {
                ++ignore_nodes;
            } else {
                // Insert the rest nodes in next_neighbor
                bloom_filter->insert(next_neighbor[i]->Xid());
                insert_index_list.push_back(i);
            }
        }
        if (insert_index_list.empty()) {
            CUBE_LOG_INFO(
                "SimpleBroadcast abort relay broadcast, all neighbors in bloom filter, final "
                "hop_num:%u msg_id:%u ignore_nodes:%u",
                message->hop_num, message->msg_id, ignore_nodes);
            return CubeErrorCode::kInvalidAddress;
        }
        bloom_filter->insert(neighbor_table->GetHostNodeInfo()->KadKey()->Get());
        auto mut_gossip = message->gossip.get();
        auto mut_bloomfilter = mut_gossip->bloom_filter.get();
        bloom_filter->PackToProtoBloomFilter(mut_bloomfilter);
    }  // if (gossip_info && gossip_info->bloom_filter_) {

    uint32_t broadcast_status = CubeErrorCode::kSuccess;
    CUBE_LOG_DEBUG(
        "SimpleBroadcast broadcast continue to %u nodes after bloom filter, msg_id:%u "
        "ignore_nodes:%u",
        insert_index_list.size(), message->msg_id, ignore_nodes);
    for (const auto& index : insert_index_list) {
        auto& node_info = next_neighbor[index];

        auto status = connection_manager_wrapper_->SendTransportMessage(message, node_info);
        if (status == CubeErrorCode::kSuccess) {
            CUBE_LOG_DEBUG("SimpleBroadcast ok to dest_node:%s, hop_num:%u msg_id:%u",
                      HexEncode(node_info->Xid()).c_str(), message->hop_num, message->msg_id);
        } else {
            CUBE_LOG_WARN("SimpleBroadcast failed to dest_node:%s, hop_num:%u msg_id:%u",
                     HexEncode(node_info->Xid()).c_str(), message->hop_num, message->msg_id);
            broadcast_status = status;
            break;
        }
    }  // end for (const auto& node_info ...)

    return broadcast_status;
}

uint32_t SimpleBroadcast::MulticastMessage(KadKeyPrefix dest_prefix, std::shared_ptr<bytes> msg,
    uint32_t raw_data_type, std::vector<KadKeyPtr> dest_node_list,
    uint32_t priority, uint32_t msg_id, P2pContext ctx, const ReturnCodesMapPtr& return_codes_map) {
    return CubeErrorCode::kSuccess;
}


uint32_t SimpleBroadcast::MulticastMessage(std::shared_ptr<DeliverSession> session,
    const std::shared_ptr<types::TransportMessage>& message,
    const std::shared_ptr<GossipInfo>& gossip_info) {
    return CubeErrorCode::kSuccess;
}

}  // namespace cubenet
