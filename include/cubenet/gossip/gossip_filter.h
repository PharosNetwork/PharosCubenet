// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_GOSSIP_GOSSIP_FILTER_H_
#define CUBENET_INCLUDE_GOSSIP_GOSSIP_FILTER_H_

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>
#include <mutex>
#include <functional>

#include "include/cubenet/bloom_filter/bloom_filter.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/utils/timer.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

using uint128_t = unsigned __int128;

static const uint32_t C_REPEATED_VALUE = 1;
static const uint32_t C_CLEAR_RST_PERIOD = 10 * 1000;  // 10s
const uint32_t C_RINGVEC_SIZE = 3;


struct GossipInfo {
    GossipInfo() {}
    explicit GossipInfo(uint32_t repeated_value) : repeated_value_(repeated_value) {}
    GossipInfo(uint32_t repeated_value, std::shared_ptr<BloomFilter> bloom_filter)
        : repeated_value_(repeated_value), bloom_filter_(bloom_filter) {}

    std::mutex bf_mutex_;
    uint32_t repeated_value_{0};
    std::shared_ptr<BloomFilter> bloom_filter_{nullptr};
    std::string src_nid_;
    uint32_t msg_id_;
    uint32_t msg_size_;
};

struct Uint128Hash {
    size_t operator()(uint128_t x) const noexcept {
        uint64_t high = static_cast<uint64_t>(x >> 64);
        uint64_t low = static_cast<uint64_t>(x);
        // Combine hash values using XOR and constants
        return std::hash<uint64_t>{}(high) ^ (std::hash<uint64_t>{}(low) + 0x9e3779b97f4a7c15ULL);
    }
};

// Optional: custom Equal structure (if needed to override default std::equal_to<__uint128_t>)
struct Uint128Equal {
    bool operator()(uint128_t lhs, uint128_t rhs) const noexcept {
        return lhs == rhs;
    }
};

// key is msg_hash, value is GossipInfo
using GossipInfoPtr = std::shared_ptr<GossipInfo>;
typedef std::shared_ptr<std::unordered_map<uint128_t, GossipInfoPtr, Uint128Hash>> HashMapPtr;

// Atomic execution mark struct, used to prevent concurrent execution of the same message's handler
struct AtomicHandlerMark {
    std::atomic<uint32_t> handler_executed{0};  // 0: not executed, 1: executing/executed
};
using AtomicHandlerMarkPtr = std::shared_ptr<AtomicHandlerMark>;
// Atomic HashMap, key is msg_hash, value is atomic execution mark
using AtomicMarkMapPtr = std::shared_ptr<std::unordered_map<uint128_t, AtomicHandlerMarkPtr, Uint128Hash>>;

class GossipFilter {
public:
    explicit GossipFilter(std::shared_ptr<IoCtxThreadGroup> thread_group);
    virtual ~GossipFilter();

    virtual bool FilterMessage(const std::shared_ptr<types::TransportMessage>& message,
                       std::shared_ptr<GossipInfo>& gossip_info);

    // Atomically mark whether handler has been executed, prevent concurrent duplicate execution
    // Returns true if this thread obtains execution right (first execution), false if another thread is executing or has executed
    // Follows FindData pattern, uses independent atomic mark HashMap
    bool TryMarkHandlerExecuting(const std::shared_ptr<types::TransportMessage>& message);

public:
    virtual bool Initialize();
    virtual bool Startup();
    virtual bool Shutdown();
    bool AddData(const std::shared_ptr<types::TransportMessage>& message,
             std::shared_ptr<GossipInfo>& gossip_info);

protected:

    /*
    bool FindData(const std::shared_ptr<types::TransportMessage>& message,
                  std::shared_ptr<GossipInfo>& gossip_info);
     */

    void ClearAndReset();

private:
    std::shared_ptr<IoCtxThreadGroup> gossip_thread_group_{nullptr};
    std::shared_ptr<Timer> timer_filter_timer_{nullptr};
    std::vector<HashMapPtr> time_filter_;
    std::mutex current_index_mutex_;
    uint32_t current_index_{0};

    std::vector<AtomicMarkMapPtr> handler_mark_filter_;  // Atomic execution mark HashMap array
    std::mutex handler_current_index_mutex_;
    uint32_t handler_current_index_{0};
};

using GossipFilterPtr = std::shared_ptr<GossipFilter>;

}  // end namespace cubenet

#endif  // CUBENET_INCLUDE_GOSSIP_GOSSIP_FILTER_H_
