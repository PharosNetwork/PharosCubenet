// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/gossip/gossip_filter.h"

#include <boost/functional/hash.hpp>
#include <third_party/cityhash/city.h>

#include "include/cubenet/utils/utils.h"
#include "include/cubenet/log/logging.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

GossipFilter::GossipFilter(std::shared_ptr<IoCtxThreadGroup> thread_group) : gossip_thread_group_(thread_group) {
    for (uint32_t i = 0; i < C_RINGVEC_SIZE; ++i) {
        auto hash_ptr = std::make_shared<std::unordered_map<uint128_t, GossipInfoPtr, Uint128Hash>>();
        time_filter_.push_back(hash_ptr);
        // Initialize atomic execution mark HashMap
        auto mark_ptr = std::make_shared<std::unordered_map<uint128_t, AtomicHandlerMarkPtr, Uint128Hash>>();
        handler_mark_filter_.push_back(mark_ptr);
    }
}

GossipFilter::~GossipFilter() {}

bool GossipFilter::Initialize() {
    auto io_ctx = gossip_thread_group_->GetIoContext();
    if (!io_ctx) {
        return false;
    }
    timer_filter_timer_.reset(new Timer(*io_ctx));

    return true;
}

bool GossipFilter::Startup() {
    timer_filter_timer_->ExpiresAfter(std::chrono::milliseconds(C_CLEAR_RST_PERIOD));
    timer_filter_timer_->AsyncWait(std::bind(&GossipFilter::ClearAndReset, this));

    return true;
}

bool GossipFilter::Shutdown() {
    if (timer_filter_timer_) {
        timer_filter_timer_->Cancel();
    }

    return true;
}

bool GossipFilter::FilterMessage(const std::shared_ptr<types::TransportMessage>& message,
                                 std::shared_ptr<GossipInfo>& gossip_info) {
    bool first_add_status = AddData(message, gossip_info);
    if (!first_add_status) {
        // should filter the message, not the first time recv(add) msg
        CUBE_LOG_INFO(
            "gossip filter find data, filter msg_type:%u, msg_id:%u hop_num:%u gossip_type:%u, "
            "been filtered or not target, src_node: %s, dest_node: %s,"
            "kadkey_prefix: %s, priority: %u",
            message->msg_type,
            message->msg_id,
            message->hop_num,
            message->gossip->gossip_type,
            HexEncode(message->src_node.Acquire<std::string>()).c_str(),
            HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
            HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
            message->priority);
        return true;
    }

    // should not filter the message, it's the first time recv(add) msg
    CUBE_LOG_DEBUG("gossip filter not exist, AddData first time, msg_id:%u, msg_hash:%u",
                   message->msg_id,
                   message->gossip->msg_hash);

    return false;
}

/*
bool GossipFilter::FindData(const std::shared_ptr<types::TransportMessage>& message,
                            std::shared_ptr<GossipInfo>& gossip_info) {
    std::unique_lock<std::mutex> lock(current_index_mutex_);
    uint32_t key = message->gossip->msg_hash;
    assert(current_index_ < C_RINGVEC_SIZE);
    auto curr_hashmap = time_filter_[current_index_];

    {
        auto it_find = curr_hashmap->find(key);
        if (it_find != curr_hashmap->end()) {
            auto& gossip_info_ptr = it_find->second;
            std::unique_lock<std::mutex> gip_lock(gossip_info_ptr->bf_mutex_);
            gossip_info = gossip_info_ptr;
            return true;
        }
    }

    // last available index
    uint32_t last_index = (current_index_ + 2) % C_RINGVEC_SIZE;
    auto last_hashmap = time_filter_[last_index];
    {
        auto last_it_find = last_hashmap->find(key);
        if (last_it_find != last_hashmap->end()) {
            auto& gossip_info_ptr = last_it_find->second;
            std::unique_lock<std::mutex> gip_lock(gossip_info_ptr->bf_mutex_);
            gossip_info = gossip_info_ptr;
            return true;
        }
    }

    return false;
}
 */

bool GossipFilter::AddData(const std::shared_ptr<types::TransportMessage>& message,
                           std::shared_ptr<GossipInfo>& gossip_info) {
    std::unique_lock<std::mutex> lock(current_index_mutex_);
    /*
    uint32_t key = 0;
    if ((message->gossip) && (message->gossip->bloom_filter) && (message->gossip->bloom_filter->table_size > 0)) {
        key = message->gossip->msg_hash;
    } else {
        // unicast
        boost::hash<std::string> string_hash;
        uint32_t msg_hash =
            string_hash(message->src_node.Acquire<std::string>() + std::to_string(message->msg_id) +
    std::to_string(message->msg.Size())); key = msg_hash;
    }
    */

    // recalculate hashkey for gossip, just ignore message->gossip->msg_hash; calculate hashkey for unicast realtime
    std::string unique_str = std::to_string(message->msg_id) + message->src_node.Acquire<std::string>()
                             + std::to_string(message->msg.Size());
    auto hash128 = CityHash128(unique_str.data(), unique_str.size());
    uint128_t key = (uint128_t)hash128.first << 64 | (uint128_t)hash128.second;

    if (current_index_ >= C_RINGVEC_SIZE) {
        CUBE_LOG_ERROR("current_index_ (%u) >= C_RINGVEC_SIZE (%u)", current_index_, C_RINGVEC_SIZE);
        return false;
    }
    auto curr_hashmap = time_filter_[current_index_];
    {
        auto it_find = curr_hashmap->find(key);
        if (it_find != curr_hashmap->end()) {
            auto& gossip_info_ptr = it_find->second;
            std::unique_lock<std::mutex> gip_lock(gossip_info_ptr->bf_mutex_);
            ++(gossip_info_ptr->repeated_value_);

            if ((gossip_info_ptr->src_nid_ != message->src_node.Acquire<std::string>())
                || (gossip_info_ptr->msg_id_ != message->msg_id)
                || (gossip_info_ptr->msg_size_ != message->msg.Size())) {
                CUBE_LOG_WARN(
                    "gossip filter found same msg_hash, old info: msg_id:%u src_nid:%s "
                    "msg_size:%u; new info: msg_id:%u src_nid:%s msg_size:%u",
                    gossip_info_ptr->msg_id_,
                    HexSubstr(gossip_info_ptr->src_nid_).c_str(),
                    gossip_info_ptr->msg_size_,
                    message->msg_id,
                    HexSubstr(message->src_node.Acquire<std::string>()).c_str(),
                    message->msg.Size());
            }

            if ((gossip_info_ptr->bloom_filter_) && (message->gossip) && (message->gossip->bloom_filter)
                && (message->gossip->bloom_filter->table_size > 0)) {
                // broadcast of gossip, old bloomfilter exist
                auto now_bloom_filter = std::make_shared<BloomFilter>();
                auto pro_bloom_filter = message->gossip->bloom_filter;
                // Instantiate Bloom Filter
                now_bloom_filter->UnpackFromProtoBloomFilter(*pro_bloom_filter);
                // union(merge) bloom filter
                *(gossip_info_ptr->bloom_filter_) |= *now_bloom_filter;
            }

            gossip_info = gossip_info_ptr;
            // not the first time add
            return false;
        }
    }

    // last available index
    uint32_t last_index = (current_index_ + 2) % C_RINGVEC_SIZE;
    auto last_hashmap = time_filter_[last_index];
    {
        auto last_it_find = last_hashmap->find(key);
        if (last_it_find != last_hashmap->end()) {
            auto& gossip_info_ptr = last_it_find->second;
            std::unique_lock<std::mutex> gip_lock(gossip_info_ptr->bf_mutex_);
            ++(gossip_info_ptr->repeated_value_);

            if ((gossip_info_ptr->src_nid_ != message->src_node.Acquire<std::string>())
                || (gossip_info_ptr->msg_id_ != message->msg_id)
                || (gossip_info_ptr->msg_size_ != message->msg.Size())) {
                CUBE_LOG_WARN(
                    "gossip filter found same msg_hash, old info: msg_id:%u src_nid:%s "
                    "msg_size:%u; new info: msg_id:%u src_nid:%s msg_size:%u",
                    gossip_info_ptr->msg_id_,
                    HexSubstr(gossip_info_ptr->src_nid_).c_str(),
                    gossip_info_ptr->msg_size_,
                    message->msg_id,
                    HexSubstr(message->src_node.Acquire<std::string>()).c_str(),
                    message->msg.Size());
            }

            if ((gossip_info_ptr->bloom_filter_) && (message->gossip) && (message->gossip->bloom_filter)
                && (message->gossip->bloom_filter->table_size > 0)) {
                // broadcast of gossip, old bloomfilter exist
                auto now_bloom_filter = std::make_shared<BloomFilter>();
                auto pro_bloom_filter = message->gossip->bloom_filter;
                // Instantiate Bloom Filter
                now_bloom_filter->UnpackFromProtoBloomFilter(*pro_bloom_filter);
                // union(merge) bloom filter
                *(gossip_info_ptr->bloom_filter_) |= *now_bloom_filter;
            }

            gossip_info = gossip_info_ptr;
            // not the first time add
            return false;
        }
    }

    if ((message->gossip) && (message->gossip->bloom_filter) && (message->gossip->bloom_filter->table_size > 0)) {
        // broadcast of gossip
        auto bloom_filter = std::make_shared<BloomFilter>();
        auto pro_bloom_filter = message->gossip->bloom_filter;
        // Instantiate Bloom Filter
        bloom_filter->UnpackFromProtoBloomFilter(*pro_bloom_filter);
        auto gossip_info_ptr = std::make_shared<GossipInfo>(1, bloom_filter);
        gossip_info_ptr->src_nid_ = message->src_node.Acquire<std::string>();
        gossip_info_ptr->msg_id_ = message->msg_id;
        gossip_info_ptr->msg_size_ = message->msg.Size();
        time_filter_[current_index_]->insert(std::make_pair(key, gossip_info_ptr));
        gossip_info = gossip_info_ptr;
    } else {
        // broadcast of spt/bfs; or unicast
        auto gossip_info_ptr = std::make_shared<GossipInfo>(1, nullptr);
        gossip_info_ptr->src_nid_ = message->src_node.Acquire<std::string>();
        gossip_info_ptr->msg_id_ = message->msg_id;
        gossip_info_ptr->msg_size_ = message->msg.Size();
        time_filter_[current_index_]->insert(std::make_pair(key, gossip_info_ptr));
        gossip_info = gossip_info_ptr;
    }

    // the first time add
    return true;
}

void GossipFilter::ClearAndReset() {
    {
        std::unique_lock<std::mutex> lock(current_index_mutex_);
        if (current_index_ >= C_RINGVEC_SIZE) {
            CUBE_LOG_ERROR("current_index_ (%u) >= C_RINGVEC_SIZE (%u)", current_index_, C_RINGVEC_SIZE);
        } else {
            uint32_t not_used_index = (current_index_ + 1) % C_RINGVEC_SIZE;
            time_filter_[not_used_index]->clear();
            current_index_ = not_used_index;
        }
    }

    {
        std::unique_lock<std::mutex> lock(handler_current_index_mutex_);
        if (handler_current_index_ >= C_RINGVEC_SIZE) {
            CUBE_LOG_ERROR("handler_current_index_ (%u) >= C_RINGVEC_SIZE (%u)",
                           handler_current_index_,
                           C_RINGVEC_SIZE);
        } else {
            uint32_t not_used_index = (handler_current_index_ + 1) % C_RINGVEC_SIZE;
            handler_mark_filter_[not_used_index]->clear();  // Also clear atomic execution marks
            handler_current_index_ = not_used_index;
        }
    }

    timer_filter_timer_->ExpiresAfter(std::chrono::milliseconds(C_CLEAR_RST_PERIOD));
    timer_filter_timer_->AsyncWait(std::bind(&GossipFilter::ClearAndReset, this));
}

bool GossipFilter::TryMarkHandlerExecuting(const std::shared_ptr<types::TransportMessage>& message) {
    std::string unique_str = std::to_string(message->msg_id) + message->src_node.Acquire<std::string>()
                             + std::to_string(message->msg.Size());
    auto hash128 = CityHash128(unique_str.data(), unique_str.size());
    uint128_t key = (uint128_t)hash128.first << 64 | (uint128_t)hash128.second;

    AtomicHandlerMarkPtr mark_ptr = nullptr;

    {
        // Lock to get current and previous slot's HashMap
        std::unique_lock<std::mutex> lock(handler_current_index_mutex_);
        if (handler_current_index_ >= C_RINGVEC_SIZE) {
            CUBE_LOG_ERROR("handler_current_index_ (%u) >= C_RINGVEC_SIZE (%u)",
                           handler_current_index_,
                           C_RINGVEC_SIZE);
            return false;
        }

        // First search in current slot
        auto& curr_map = handler_mark_filter_[handler_current_index_];
        auto it_find = curr_map->find(key);
        if (it_find != curr_map->end()) {
            mark_ptr = it_find->second;
        } else {
            // Then search in previous slot (last available index)
            uint32_t last_index = (handler_current_index_ + 2) % C_RINGVEC_SIZE;
            auto& last_map = handler_mark_filter_[last_index];
            auto last_it_find = last_map->find(key);
            if (last_it_find != last_map->end()) {
                mark_ptr = last_it_find->second;
            }
        }

        // If not found, create new atomic mark and insert
        if (!mark_ptr) {
            mark_ptr = std::make_shared<AtomicHandlerMark>();
            handler_mark_filter_[handler_current_index_]->insert(std::make_pair(key, mark_ptr));
        }
    }
    // Lock released, use fetch_add to atomically try to obtain execution right
    // If old value is 0, this thread is the first to arrive and obtains execution right
    uint32_t old_value = mark_ptr->handler_executed.fetch_add(1, std::memory_order_acq_rel);
    return (old_value == 0);
}

}  // end namespace cubenet
