// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/memory_stat.h"

#include "include/cubenet/metrics/metrics.h"
#include "pamir/cetina/cetina.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"



namespace cubenet {

void MemoryStat::SetMemoryArgs(uint64_t max_mem_limit, uint32_t min_one_channel_mem_limit,
                               uint32_t min_one_channel_mem_limit_step_percentage, uint32_t read_mem_limit_percentage) {
    max_mem_limit_ = max_mem_limit;
    min_one_channel_mem_limit_ = static_cast<uint64_t>(min_one_channel_mem_limit);
    min_one_channel_mem_limit_step_percentage_ = static_cast<uint64_t>(min_one_channel_mem_limit_step_percentage);
    read_mem_limit_percentage_ = static_cast<uint64_t>(read_mem_limit_percentage);
    max_write_mem_limit_ = static_cast<uint64_t>(max_mem_limit_ * (100 - read_mem_limit_percentage_) / 100.0);
    max_read_mem_limit_ = max_mem_limit_ - max_write_mem_limit_;

    if (max_mem_limit_ > 0) {
        mem_limit_flag_.store(true);
        CUBE_LOG_INFO("memorystat enable");
    }
}

bool MemoryStat::MemLimitFlag() {
    return mem_limit_flag_.load();
}

void MemoryStat::IncWriteMemory(const std::string& remote_nid, uint32_t size) {
    /*
    if (!mem_limit_flag_.load()) {
        return;
    }
    */

    {
        std::unique_lock<std::mutex> lock(channel_write_memory_map_mutex_);
        auto ifind = channel_write_memory_map_.find(remote_nid);
        if (ifind != channel_write_memory_map_.end()) {
            ifind->second += static_cast<uint64_t>(size);
        } else {
            channel_write_memory_map_[remote_nid] = static_cast<uint64_t>(size);
        }
        total_write_memory_ += static_cast<uint64_t>(size);
        total_memory_ += static_cast<uint64_t>(size);
    }

    CETINA_GAUGE_SET(K_CUBENET_TOTAL_MEMORY, total_memory_.load());
    CETINA_GAUGE_SET(K_CUBENET_TOTAL_WRITE_MEMORY, total_write_memory_.load());
    return;
}

void MemoryStat::DecWriteMemory(const std::string& remote_nid, uint32_t size) {
    /*
    if (!mem_limit_flag_.load()) {
        return;
    }
    */

    {
        std::unique_lock<std::mutex> lock(channel_write_memory_map_mutex_);
        auto ifind = channel_write_memory_map_.find(remote_nid);
        if (ifind == channel_write_memory_map_.end()) {
            CUBE_LOG_WARN("memorystat DecWriteMemory failed, not found remote_nid:%s", HexEncode(remote_nid).c_str());
            return;
        }

        ifind->second -= static_cast<uint64_t>(size);
        total_write_memory_ -= static_cast<uint64_t>(size);
        total_memory_ -= static_cast<uint64_t>(size);
    }

    CETINA_GAUGE_SET(K_CUBENET_TOTAL_MEMORY, total_memory_.load());
    // auto label = std::make_pair("remote_nid", HexSubstr(remote_nid));
    CETINA_GAUGE_SET(K_CUBENET_TOTAL_WRITE_MEMORY, total_write_memory_.load());
    return;
}

uint64_t MemoryStat::GetChannelTotalWriteMemory(const std::string& remote_nid) {
    std::unique_lock<std::mutex> lock(channel_write_memory_map_mutex_);
    auto ifind = channel_write_memory_map_.find(remote_nid);
    if (ifind == channel_write_memory_map_.end()) {
        return 0;
    }
    return ifind->second;
}

void MemoryStat::AddNeighbor(const std::string& remote_nid) {
    if (!mem_limit_flag_.load()) {
        return;
    }

    std::unique_lock<std::mutex> lock(channel_write_memory_map_mutex_);
    auto ifind = neighbors_set_.find(remote_nid);
    if (ifind != neighbors_set_.end()) {
        return;
    }

    neighbors_set_.insert(remote_nid);
    auto neighbors_size = neighbors_set_.size();

    if (total_write_memory_.load() >= max_write_mem_limit_) {
        // need adjust min_one_channel_mem_limit_, smaller
        min_one_channel_mem_limit_ = static_cast<uint64_t>(min_one_channel_mem_limit_ * min_one_channel_mem_limit_step_percentage_ / 100.0);
        CUBE_LOG_INFO("memorystat AddNeighbor change min_one_channel_mem_limit:%lu", min_one_channel_mem_limit_);
        while (true) {
            if (min_one_channel_mem_limit_ * neighbors_size >= max_write_mem_limit_) {
                // need adjust min_one_channel_mem_limit_
                min_one_channel_mem_limit_ = static_cast<uint64_t>(min_one_channel_mem_limit_ * min_one_channel_mem_limit_step_percentage_ / 100.0);
                CUBE_LOG_INFO("memorystat AddNeighbor change min_one_channel_mem_limit:%lu", min_one_channel_mem_limit_);
            } else {
                break;
            }
        }
    }
}

void MemoryStat::RemoveNeighbor(const std::string& remote_nid) {
    if (!mem_limit_flag_.load()) {
        return;
    }

    std::unique_lock<std::mutex> lock(channel_write_memory_map_mutex_);
    auto ifind = neighbors_set_.find(remote_nid);
    if (ifind == neighbors_set_.end()) {
        return;
    }

    neighbors_set_.erase(ifind);
    auto neighbors_size = neighbors_set_.size();

    if ( total_write_memory_.load() < (max_write_mem_limit_ / 2) ) {
        // try to adjust min_one_channel_mem_limit_, bigger
        min_one_channel_mem_limit_ = static_cast<uint64_t>(min_one_channel_mem_limit_ * 100.0 / min_one_channel_mem_limit_step_percentage_);
        CUBE_LOG_INFO("memorystat RemoveNeighbor change min_one_channel_mem_limit:%lu", min_one_channel_mem_limit_);
        while (true) {
            if (min_one_channel_mem_limit_ * neighbors_size >= max_write_mem_limit_) {
                // need adjust min_one_channel_mem_limit_, smaller
                min_one_channel_mem_limit_ = static_cast<uint64_t>(min_one_channel_mem_limit_ * min_one_channel_mem_limit_step_percentage_ / 100.0);
                CUBE_LOG_INFO("memorystat RemoveNeighbor change min_one_channel_mem_limit:%lu", min_one_channel_mem_limit_);
            } else {
                break;
            }
        }
    }
}

uint32_t MemoryStat::GetAllNeighborsSize() {
    std::unique_lock<std::mutex> lock(channel_write_memory_map_mutex_);
    return neighbors_set_.size();
}

void MemoryStat::IncReadMemory(uint32_t size) {
    /*
    if (!mem_limit_flag_.load()) {
        return;
    }
    */

    total_read_memory_ += static_cast<uint64_t>(size);
    total_memory_ += static_cast<uint64_t>(size);


    CETINA_GAUGE_SET(K_CUBENET_TOTAL_MEMORY, total_memory_.load());
    CETINA_GAUGE_SET(K_CUBENET_TOTAL_READ_MEMORY, total_read_memory_.load());
}

void MemoryStat::DecReadMemory(uint32_t size) {
    /*
    if (!mem_limit_flag_.load()) {
        return;
    }
    */

    total_read_memory_ -= static_cast<uint64_t>(size);
    total_memory_ -= static_cast<uint64_t>(size);

    CETINA_GAUGE_SET(K_CUBENET_TOTAL_MEMORY, total_memory_.load());
    CETINA_GAUGE_SET(K_CUBENET_TOTAL_READ_MEMORY, total_read_memory_.load());
}

bool MemoryStat::BeyondMaxReadMemory() {
    if (!mem_limit_flag_) {
        // no limit of memory
        return false;
    }
    if (total_read_memory_.load() > max_read_mem_limit_) {
        return true;
    }
    return false;
}

uint64_t MemoryStat::GetTotalReadMemory() {
    return total_read_memory_.load();
}

uint64_t MemoryStat::GetTotalWriteMemory() {
    return total_write_memory_.load();
}

uint64_t MemoryStat::GetTotalMemory() {
    return total_memory_.load();
}

}  // namespace cubenet
