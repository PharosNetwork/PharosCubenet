// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

 #ifndef CUBE_NET_UTILS_MEMORY_STAT_H_
 #define CUBE_NET_UTILS_MEMORY_STAT_H_

#include <map>
#include <memory>
#include <mutex>
#include <atomic>
#include <set>

namespace cubenet {

class MemoryStat {
public:
    MemoryStat() = default;
    ~MemoryStat() = default;

public:
    bool MemLimitFlag();
    void SetMemoryArgs(uint64_t max_mem_limit, uint32_t min_one_channel_mem_limit,
                       uint32_t min_one_channel_mem_limit_step_percentage, uint32_t read_mem_limit_percentage);
    void IncWriteMemory(const std::string& remote_nid, uint32_t size);
    void DecWriteMemory(const std::string& remote_nid, uint32_t size);
    void IncReadMemory(uint32_t size);
    void DecReadMemory(uint32_t size);
    bool BeyondMaxReadMemory();
    uint64_t GetTotalMemory();
    uint64_t GetTotalReadMemory();
    uint64_t GetTotalWriteMemory();
    uint64_t GetChannelTotalWriteMemory(const std::string& remote_nid);
    void AddNeighbor(const std::string& remote_nid);
    void RemoveNeighbor(const std::string& remote_nid);
    uint32_t GetAllNeighborsSize();

public:
    uint64_t max_mem_limit_{0};
    uint64_t min_one_channel_mem_limit_{0};
    uint64_t min_one_channel_mem_limit_step_percentage_{0};
    uint64_t max_write_mem_limit_{0};
    uint64_t max_read_mem_limit_{0};
    uint64_t read_mem_limit_percentage_{0};

private:
    std::atomic<bool> mem_limit_flag_{false};
    std::atomic<uint64_t> total_memory_{0};
    std::atomic<uint64_t> total_write_memory_{0};
    std::atomic<uint64_t> total_read_memory_{0};

    mutable std::mutex channel_write_memory_map_mutex_;
    std::map<std::string, uint64_t> channel_write_memory_map_;
    std::set<std::string> neighbors_set_;


};

using MemoryStatPtr = std::shared_ptr<MemoryStat>;
}  // namespace cubenet

#endif  // CUBE_NET_UTILS_MEMORY_STAT_H_
