// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_INCLUDE_CUBENET_UTILS_TEST_UTILS_H_
#define CUBE_NET_INCLUDE_CUBENET_UTILS_TEST_UTILS_H_

#include <iostream>
#include <iterator>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstring>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace cubenet {

// oneway-delay single-way latency
struct OwdItem {
    OwdItem(const uint64_t& timestamp, const uint64_t& owd_ms)
        : timestamp_(timestamp), owd_ms_(owd_ms) {}
    uint64_t timestamp_;
    uint64_t owd_ms_;
};

struct DropRateItem {
    DropRateItem(const uint64_t& timestamp, bool send) {
        belong_timestamp_ = uint64_t(timestamp / 30000) * 30000;
        if (send) {
            ++send_count_;
        } else {
            ++recv_count_;
        }
        if (send_count_ > 0) {
            if (recv_count_ > send_count_) {
                drop_rate_ = 0.0;
            } else {
                drop_rate_ = static_cast<double>((send_count_ - recv_count_)) / send_count_ * 100;
            }
        }
    }
    void Update(bool send) {
        if (send) {
            ++send_count_;
        } else {
            ++recv_count_;
        }
        if (recv_count_ > send_count_) {
            drop_rate_ = 0.0;
        } else {
            drop_rate_ = static_cast<double>((send_count_ - recv_count_)) / send_count_ * 100;
        }
    }
    // Calculate every 30s, belong_timestamp indicates the affiliation, real_timestamp / 30 * 30
    uint64_t belong_timestamp_;
    uint32_t send_count_{0};
    uint32_t recv_count_{0};
    double drop_rate_;
};

struct SingleTaskStaticsItem {
    public:
        uint32_t send_fail_{0};
        uint32_t send_count_{0};
        uint32_t send_bytes_{0};
        uint32_t recv_count_{0};
        uint32_t recv_bytes_{0};
    };
struct TaskItem {
    public:
        std::string task_id_;
        std::string msg_type_;
        std::string src_node_;
        std::string src_node_ip_;
        std::string target_node_;
        std::string target_node_ip_;
        uint32_t xnetworkid_;
        uint32_t msg_start_;
        uint32_t msg_end_;
        uint32_t data_size_;
        uint32_t msg_num_;
        uint16_t send_sleep_ms_;
    };

struct MsgItem {
    public:
        std::string task_id_;
        std::string msg_type_;
        uint32_t xnetworkid_;
        uint32_t msg_id_;
        uint64_t send_start_time_;
        uint64_t send_end_time_;
        std::string src_node_;
        std::string target_node_;
        std::string src_node_ip_;
        std::string target_node_ip_;
    };

struct SingleNodeItem{
    public:
        std::string src_nid_;
        std::string target_nid_;
        uint64_t owd_;
        uint64_t is_reachable_;
    };

struct MsgMetricItem{
    public:
        uint64_t task_create_time_;
        uint32_t msg_num_;
        uint32_t xnetwork_id_;
        std::string msg_type_;
        std::map<uint32_t, SingleNodeItem> msg_list_;
    };

struct BroadcastItem {
public:
    void Update(uint32_t owd) {
        if (total_size_ <= 1) {
            return;
        }

        owd_list_.insert(owd);

        coverage_rate_ = static_cast<double>(owd_list_.size()) / (total_size_ -1) * 100;
        auto bit = owd_list_.begin();
        std::advance(bit, 0);
        min_owd_ = *bit;

        bit = owd_list_.begin();
        std::advance(bit, owd_list_.size() / 2);
        median_owd_ = *bit;

        bit = owd_list_.begin();
        std::advance(bit, owd_list_.size() - 1);
        max_owd_ = *bit;

        // the first item >= 50ms
        auto it = owd_list_.lower_bound(50);
        uint32_t step_size_a = owd_list_.size();
        if (it != owd_list_.end()) {
            step_size_a = std::distance(owd_list_.begin(), it);
        }
        coverage_rate_a_ = static_cast<double>(step_size_a) / (total_size_ -1) * 100;

        // the first item >= 100ms
        it = owd_list_.lower_bound(100);
        uint32_t step_size_b = owd_list_.size();
        if (it != owd_list_.end()) {
            step_size_b = std::distance(owd_list_.begin(), it);
        }
        coverage_rate_b_ = static_cast<double>(step_size_b) / (total_size_ -1) * 100;

        // the first item >= 200ms
        it = owd_list_.lower_bound(200);
        uint32_t step_size_c = owd_list_.size();
        if (it != owd_list_.end()) {
            step_size_c = std::distance(owd_list_.begin(), it);
        }
        coverage_rate_c_ = static_cast<double>(step_size_c) / (total_size_ -1) * 100;

    }

    void PrintStat() {
        std::cout << "broadcast msg_id:" << msg_id_ << " total_size:" << total_size_
                  << " min_owd:" << min_owd_ << " median_owd:" << median_owd_
                  << " max_owd:" << max_owd_ << " coverage_rate:" << coverage_rate_
                  << " coverage_rate_a:" << coverage_rate_a_
                  << " coverage_rate_b:" << coverage_rate_b_ << std::endl;
    }

public:
    uint32_t msg_id_;
    // including self
    uint32_t total_size_{0};

public:
    // oneway-delay single-way latency
    std::multiset<uint32_t> owd_list_;
    // broadcast coverage rate
    double coverage_rate_{0.0};
    // coverage rate within a certain validity time, initially 50ms
    double coverage_rate_a_{0.0};
    // coverage rate within a certain validity time, initially 100ms, can be increased
    double coverage_rate_b_{0.0};
    // coverage rate within a certain validity time, initially 200ms, can be increased
    double coverage_rate_c_{0.0};
    // minimum owd
    uint32_t min_owd_{std::numeric_limits<uint32_t>::max()};
    // median owd
    uint32_t median_owd_{0};
    // maximum owd
    uint32_t max_owd_{0};
};

}  // namespace cubenet

#endif  // CUBE_NET_INCLUDE_CUBENET_UTILS_TEST_UTILS_H_
