// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ADMIN_CUBE_PERFORMANCE_H_
#define CUBENET_INCLUDE_ADMIN_CUBE_PERFORMANCE_H_

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <unordered_map>
#include <deque>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/serialization/singleton.hpp>

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/test_utils.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/utils/utils.h"

namespace bp = boost::property_tree;

namespace cubenet {

const uint32_t TEST_PRINT_STAT_INTERVAL = 4000;  // 4s
const uint32_t TEST_TIMER_INTERVAL = 1000;       // 1s

    class TestCubeMsgId : public boost::serialization::singleton<TestCubeMsgId> {
    public:
        TestCubeMsgId() = default;
        ~TestCubeMsgId() = default;

        uint32_t Id() {
            if (s_id == std::numeric_limits<uint32_t>::max()) {
                s_id.store(RandomUint32());
            }
            return ++s_id;
        }

    private:
        // start from 100
        std::atomic<uint32_t> s_id{100};
    };

#define TestCubeMsgIdIns TestCubeMsgId::get_mutable_instance()

class TestP2pNodeStat {
public:
    TestP2pNodeStat() = default;
    ~TestP2pNodeStat() = default;

public:
    void UpdateDropRateQueue(const uint64_t& timestamp, bool send, std::string task_id);
    void UpdateOwdQueue(const uint64_t& timestamp, const uint64_t& owd_ms, std::string task_id);
    // total_nodes maybe change
    void AddBroadcastStat(uint32_t msg_id, uint32_t now_total_nodes);
    void UpdateBroadcastStat(uint32_t msg_id, uint32_t owd, std::string task_id, std::string src_node);
    void PrintStat();
    void Reset();

    void QueryBench(bp::ptree& info);
    void QueryCoverageRate(bp::ptree& info);
    void QueryCoverageLatency(bp::ptree& info);
    void QueryBroadcastCoverageRate(bp::ptree& info);

public:
    uint32_t total_nodes_size_{0};
    std::atomic<uint32_t> send_fail_{0};
    std::atomic<uint32_t> send_count_{0};
    std::atomic<uint32_t> send_bytes_{0};
    std::atomic<uint32_t> recv_count_{0};
    std::atomic<uint32_t> recv_bytes_{0};

    std::unordered_map<std::string, std::unordered_map<uint32_t, uint32_t>> msg_recv_map;
    std::unordered_map<std::string, SingleTaskStaticsItem> msg_num_map;
    std::unordered_map<std::string, std::vector<OwdItem>> owd_map;
    std::unordered_map<std::string, std::vector<DropRateItem>> drop_rate_map;
    std::unordered_map<std::string, std::unordered_map<uint32_t, MsgItem>> broadcast_task_map;


private:
    std::mutex mutex_;
    // keep 300 latest data
    uint32_t keep_max_{3600};
    // oneway-delay single-way latency
    std::deque<OwdItem> owd_q_;
    std::deque<DropRateItem> drop_rate_q_;
    std::map<uint32_t, BroadcastItem> broadcast_msg_list_;

    // keep 20 latest data
    std::deque<uint32_t> send_tps_q_;
    std::deque<float> send_band_q_;
    std::deque<uint32_t> recv_tps_q_;
    std::deque<float> recv_band_q_;
};
using TestP2pNodeStatPtr = std::shared_ptr<TestP2pNodeStat>;

class P2pNetworkImpl;
using P2pNetworkImplPtr = std::shared_ptr<P2pNetworkImpl>;

using CmdCallback = std::map<uint32_t, std::function<void(const KadKeyPrefix&, const bytes&, std::shared_ptr<bytes>)>>;


class CubePerformance {
public:
    //CubePerformance();
    explicit CubePerformance(CmdCallback& callbacks, std::map<std::string, std::weak_ptr<P2pNetworkImpl>>& network_map);
    virtual ~CubePerformance() = default;

public:
    enum TestMessageType {
        kInvalidMsg = 0,
        kTestMsgReq,
        kTestMsgRes,
        kTestBroadcastMsgReq,
        kTestBroadcastMsgRes,
        kBenchTestUnicastPing,
        kBenchTestUnicastPong,
        kBenchTestUnicastAsyncPing,
        kBenchTestBroadcastAsyncPing,
        KBenchTestBroadcast,
    };

    enum TestModeEnum {
        Invalid = 0,
        ThreadMode,
    };

    enum CaseModeEnum {
        InvalidMode = 0,
        UnicastMode = 1,
        BroadcastMode = 2,
        MixMode = 3,
    };

public:
    virtual bool Initialize();
    virtual bool Startup();
    virtual bool Shutdown();
    virtual bool RunCommand(const bp::ptree& req, bp::ptree& res);

protected:

    // ack to control center
    virtual bool AckMessage(std::string task_id, std::string msy_type, std::string target_node,std::string src_node, uint32_t msg_start,
                                           uint32_t msg_end, uint32_t msg_num, std::string  src_node_ip, std::string  target_node_ip, uint32_t xnetworkid, uint16_t send_sleep_ms, uint32_t data_size = 300);
    // start task
    virtual bool StartTask(std::string p2p_network, bp::ptree& task_list);


private:
    void HandleCmdTestMessage(const KadKeyPrefix& kadkey_prefix, const bytes& src_nid,
                          std::shared_ptr<bytes> raw_data);
    void OnTimerTestTerminateTestCase(CaseModeEnum case_mode);
    void OnTimerTestPrintStat();
    bool SendTestAdminMessage(std::string p2p_network, const std::string& dest_addr, const std::string& msg, uint32_t msg_type, const std::string& task_id, uint32_t xnetworkid_,
                          uint32_t msg_id = 0, uint32_t owd = -1);
    bool sendPostRequest(const std::string& host, std::string port, const std::string& target, std::string json_data);
    void send_msg_result();
    void push_msg_metric();
    bool BroadcastAdminTestMessage(std::string p2p_network, const std::string& msg, uint32_t msg_type, const std::string& task_id, uint32_t msg_id, uint32_t xnetwork_id);

private:
    TestP2pNodeStatPtr p2p_stat_;
    std::atomic<bool> stop_{false};
    std::vector<std::thread> bench_th_;
    uint32_t test_mode_{TestModeEnum::Invalid};
    std::map<std::string, TaskItem> tasks_map_;
    std::map<std::string, MsgItem> msg_map_;
    std::mutex mutex_;
    std::mutex msg_map_mutex_;
    std::mutex task_map_mutex_;
    CmdCallback& callbacks_;
    std::map<std::string, std::weak_ptr<P2pNetworkImpl>>& network_map_;
    std::vector<std::string> clear_msg_;
    std::unordered_map<std::string, MsgMetricItem> task_msg_map_;
};
using CubePerformancePtr = std::shared_ptr<CubePerformance>;


}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_CUBE_COMMAND_H_
