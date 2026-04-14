// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_ADMIN_CUBE_COMMAND_H_
#define CUBENET_INCLUDE_ADMIN_CUBE_COMMAND_H_

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/serialization/singleton.hpp>

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/test_utils.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/utils/utils.h"

namespace bp = boost::property_tree;

namespace cubenet {

const uint32_t PRINT_STAT_INTERVAL = 4000;  // 4s
const uint32_t TIMER_INTERVAL = 1000;       // 1s

class TestMsgId : public boost::serialization::singleton<TestMsgId> {
public:
    TestMsgId() = default;
    ~TestMsgId() = default;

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

#define TestMsgIdIns TestMsgId::get_mutable_instance()

class P2pNodeStat {
public:
    P2pNodeStat() = default;
    ~P2pNodeStat() = default;

public:
    void UpdateDropRateQueue(const uint64_t& timestamp, bool send);
    void UpdateOwdQueue(const uint64_t& timestamp, const uint64_t& owd_ms);
    // total_nodes maybe change
    void AddBroadcastStat(uint32_t msg_id, uint32_t now_total_nodes);
    void UpdateBroadcastStat(uint32_t msg_id, uint32_t owd);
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

private:
    std::mutex mutex_;
    // keep 300 latest data
    uint32_t keep_max_{300};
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
using P2pNodeStatPtr = std::shared_ptr<P2pNodeStat>;

class P2pNetworkImpl;
using P2pNetworkImplPtr = std::shared_ptr<P2pNetworkImpl>;

class CubeCommand {
public:
    CubeCommand();
    virtual ~CubeCommand() = default;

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
        kBenchTestBroadcast,
        kTestAddNetwork,
        kTestRemoveNetwork,
        kTestRemoteNodeNetorkInfoUnicastReq,
        kTestRemoteNodeNetorkInfoUnicastRes,
        kTestRemoteNodeNetorkInfoBroadcastReq,
        kTestRemoteNodeNetorkInfoBroadcastRes,
        kTestRemoteNodeRoutePathInfoUnicastReq,
        kTestRemoteNodeRoutePathInfoUnicastRes,
        kTestRemoteNodeRoutePathInfoBroadcastReq,
        kTestRemoteNodeRoutePathInfoBroadcastRes,
        kTestRemoteNodeDijkstraTableInfoUnicastReq,
        kTestRemoteNodeDijkstraTableInfoUnicastRes,
        kTestRemoteNodeDijkstraTableInfoBroadcastReq,
        kTestRemoteNodeDijkstraTableInfoBroadcastRes,
        kTestRemoteNodeQueryOpErrorReq,


    };

    enum TestModeEnum {
        Invalid = 0,
        ThreadMode,
    };

public:
    virtual bool Initialize(const P2pNetworkImplPtr& p2p_net);
    virtual bool Startup();
    virtual bool Shutdown();
    virtual bool RunCommand(const bp::ptree& req, bp::ptree& res);

    // test command working ok or not
    virtual bool TestWorkingOk();

    virtual bool GetPermitRemoteQuery();
    virtual bool GetPermitRemoteDebug();
    virtual void SetPermitRemoteQuery(bool status);
    virtual void SetPermitRemoteDebug(bool status);

    virtual bool ModifyConfig(const std::map<std::string, std::string>& new_config_map);

protected:

    virtual bool TestUnicastBodySizeLimitSync(uint32_t raw_data_size, uint32_t compress_data_size, const std::string& hex_dest_node,
                                           uint8_t xnetwork_id = 0, uint32_t send_times = 1);

    // test unicast ping pong. default run_seconds is 1min
    virtual bool TestUnicastBandwithSync(uint32_t data_size, const std::string& hex_dest_node,
                                         uint8_t xnetwork_id = 0, uint32_t run_seconds = 60);
    // test unicast async ping
    virtual bool TestUnicastBandwithAsync(uint32_t data_size, uint32_t send_sleep_ms,
                                          const std::string& hex_dest_node, uint8_t xnetwork_id = 0,
                                          uint32_t thread_num = 1, uint32_t run_seconds = 60);
    // test broadcast async ping
    virtual bool TestBroadcastBandwithAsync(uint32_t data_size, uint32_t send_sleep_ms,
                                            uint8_t xnetwork_id = 0, uint32_t thread_num = 1,
                                            uint32_t run_seconds = 60);
    // test unicast coverage rate and latency
    virtual bool TestUnicastCoverageAndLatency(const std::string& hex_dest_node,
                                               uint8_t xnetwork_id = 0, uint32_t data_size = 300,
                                               uint32_t run_seconds = 60);
    // test broadcast coverage rate and latency
    virtual bool TestBroadcastCoverageAndLatency(uint32_t total_nodes, uint8_t xnetwork_id = 0,
                                                 uint32_t data_size = 300,
                                                 uint32_t run_seconds = 60);
    // query result of async jobs(such as TestUnicastBandwithAsync)
    virtual bool AsyncQuery(bp::ptree& res, const bp::ptree& args_root);
    virtual bool TestAddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds,
                                const SubNetworkRoutingOptions& subnet_routing_options, const std::string& args_str);
    virtual bool TestRemoveNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds, const std::string& args_str);

private:
    void HandleCmdMessage(const KadKeyPrefix& kadkey_prefix, const bytes& src_nid,
                          std::shared_ptr<bytes> raw_data);
    void OnTimerTerminateTestCase();
    void OnTimerPrintStat();
    bool SendAdminMessage(KadKeyPrefix kad_prefix, const std::string& dest_addr, const std::string& msg, uint32_t msg_type,
                          uint32_t msg_id = 0, uint32_t owd = -1);
    bool BroadcastAdminMessage(KadKeyPrefix kad_prefix, const std::string& msg, uint32_t msg_type);
    bool SendRemoteNodeNetworkInfo(uint8_t xnetwork_id, std::string remote_nid);
    bool SendRemoteNodeSptInfo(uint8_t xnetwork_id, std::string remote_nid, uint8_t path_type);

private:
    std::weak_ptr<P2pNetworkImpl> p2p_net_;
    P2pNodeStatPtr p2p_stat_;
    std::atomic<bool> stop_{false};
    std::vector<std::thread> bench_th_;
    // terminate_test_case_timer_ will set stop_ true to stop test case
    std::shared_ptr<Timer> terminate_test_case_timer_;
    std::shared_ptr<Timer> print_stat_timer_;
    uint32_t test_mode_{TestModeEnum::Invalid};

    std::mutex unicast_network_info_map_mutex_;
    std::mutex broadcast_network_info_map_mutex_;
    std::mutex unicast_spt_map_mutex_;
    std::mutex broadcast_spt_map_mutex_;
    std::map<std::string, std::string> unicast_network_info_map_;
    std::map<std::string, std::string> broadcast_network_info_map_;
    std::map<std::string, std::map<std::string, std::string>> unicast_spt_map_;
    std::map<std::string, std::map<std::string, std::string>> broadcast_spt_map_;

    bool permit_remote_debug_{false};
    bool permit_remote_query_{false};

};
using CubeCommandPtr = std::shared_ptr<CubeCommand>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_CUBE_COMMAND_H_
