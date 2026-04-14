// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

/*
   multi process version
*/

#include <algorithm>
#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/serialization/singleton.hpp>
#include <deque>
#include <functional>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <thread>

#include "example/log/cubenet_log.h"
#include "example/log/logging.h"
#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/application/application.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/utils/test_utils.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/struct_define.h"

#ifdef ENABLE_GPERF_CPU
#include <gperftools/profiler.h>
#endif

#ifdef ENABLE_GPERF_HEAP
#include <gperftools/heap-profiler.h>
#endif

namespace po = boost::program_options;
namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

enum TestModeEnum { Invalid = 0, Manual, BandwithSync, BandwithAsync, Rtt, BroadcastBandwithAsync };

static std::string bandwidth_async_prefix = "bandwidth_async:";
static std::string NID_PREFIX = "accountaccountaccountaccount";  // must be 28 bytes

class TestMsgId : public boost::serialization::singleton<TestMsgId> {
public:
    TestMsgId() = default;
    ~TestMsgId() = default;

    uint32_t Id() {
        if (s_id == std::numeric_limits<uint32_t>::max()) {
            s_id.store(cubenet::RandomUint32());
        }
        return ++s_id;
    }

private:
    // start from 100
    std::atomic<uint32_t> s_id{100};
};

#define TestMsgIdIns TestMsgId::get_mutable_instance()

const uint32_t PrintStatInterval = 4000;  // 4s

struct CubeCommandOption {
    void Print() {
        std::cout << "cube_option:" << std::endl;
        std::cout << " config_path_       " << config_path_ << std::endl;
        std::cout << " index_             " << index_ << std::endl;
        std::cout << " size_              " << size_ << std::endl;
        std::cout << " seed_ip_           " << seed_ip_ << std::endl;
        std::cout << " seed_port_         " << seed_port_ << std::endl;
        std::cout << " firewall_status_   " << firewall_status_ << std::endl;
        std::cout << " unicast_status_    " << unicast_status_ << std::endl;
        std::cout << " broadcast_status_  " << broadcast_status_ << std::endl;
        std::cout << " http_status_       " << http_status_ << std::endl;
        std::cout << " test_mode_         " << test_mode_ << std::endl;
        std::cout << " send_sleep_ms_     " << send_sleep_ms_ << std::endl;
        std::cout << " data_size_         " << data_size_ << std::endl;
        std::cout << " hex_dest_node_     " << hex_dest_node_ << std::endl;
        std::cout << " thread_num_        " << thread_num_ << std::endl;
    }

    std::string config_path_;
    uint32_t index_;
    uint32_t size_;
    std::string seed_ip_;
    uint16_t seed_port_;
    bool firewall_status_;
    bool unicast_status_;
    bool broadcast_status_;
    bool http_status_;
    int test_mode_;
    int send_sleep_ms_;
    int data_size_;
    std::string hex_dest_node_;
    uint32_t thread_num_;
};

static std::string CreateHexNid(const std::string& nid_prefix, uint32_t index) {
    auto index_str = std::to_string(index);
    if (index_str.size() < 4) {
        auto zero_size = 4 - index_str.size();
        index_str = std::string(zero_size, '0') + index_str;
    }
    std::string nid = nid_prefix + index_str;
    nid = cubenet::HexEncode(nid);
    return nid;
}

static std::string CreateNid(const std::string& nid_prefix, uint32_t index) {
    auto index_str = std::to_string(index);
    if (index_str.size() < 4) {
        auto zero_size = 4 - index_str.size();
        index_str = std::string(zero_size, '0') + index_str;
    }
    std::string nid = nid_prefix + index_str;
    return nid;
}

class TestCubeNet {
public:
    explicit TestCubeNet(CubeCommandOption cube_option) {
        cube_option_ = cube_option;
        cube_thread_group_ = std::make_shared<cubenet::IoCtxThreadGroup>();
        cube_thread_group_->Initialize("cubemliatable", 1);

        auto io_ctx = cube_thread_group_->GetIoContext();
        timer_.reset(new cubenet::Timer(*io_ctx));
        broadcast_timer_.reset(new cubenet::Timer(*io_ctx));
        print_stat_timer_.reset(new cubenet::Timer(*io_ctx));

        cube_thread_group_->Startup();

        cube_option_.Print();
    }

    void Stop() {
        stop_.store(true);
        timer_->Cancel();
        broadcast_timer_->Cancel();
        print_stat_timer_->Cancel();
        cube_thread_group_->Shutdown();

        for (const auto& item : p2p_nodes_map_) {
            item.second->p2p_net_->Shutdown();
        }
        p2p_nodes_map_.clear();

    }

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
    };

    struct P2pNodeStat {
    public:
        P2pNodeStat() { p2p_net_ = std::make_shared<cubenet::P2pNetwork>(); }

    public:
        void UpdateDropRateQueue(const uint64_t& timestamp, bool send) {
            std::unique_lock<std::mutex> lock(mutex_);
            // Use 30s as a period
            auto belong_timestamp = uint64_t(timestamp / 30000) * 30000;
            auto size = drop_rate_q_.size();
            if (size > 0) {
                if (drop_rate_q_[size - 1].belong_timestamp_ == belong_timestamp) {
                    drop_rate_q_[size - 1].Update(send);
                    return;
                }
            }
            //  drop_rate_q_[size-1].belong_timestamp_ < belong_timestamp
            cubenet::DropRateItem drop_rate_item{timestamp, send};
            drop_rate_q_.push_back(drop_rate_item);

            while (drop_rate_q_.size() > keep_max_) {
                drop_rate_q_.pop_front();
            }

            {
                if (xid_.empty()) {
                    cubenet::CubeInfo cube_info;
                    if (p2p_net_->QueryNetworkInfo(cube_info)) {
                        if (!cube_info.multi_cubeinfo_.empty()) {
                            xid_ = cube_info.multi_cubeinfo_[0].kad_key_.Get();
                        }
                    }
                }
            }

            // add to admin
            cubenet::CubeAdminIns.GetCubeAlarmCenter()->UpdateHugeP2pStats(
                xid_, send_fail_.load(), send_count_.load(), recv_count_.load(), owd_q_,
                drop_rate_q_);
        }

        void UpdateOwdQueue(const uint64_t& timestamp, const uint64_t& owd_ms) {
            std::unique_lock<std::mutex> lock(mutex_);
            cubenet::OwdItem owd_item{timestamp, owd_ms};
            owd_q_.push_back(owd_item);
            while (owd_q_.size() > keep_max_) {
                owd_q_.pop_front();
            }

            {
                if (xid_.empty()) {
                    cubenet::CubeInfo cube_info;
                    if (p2p_net_->QueryNetworkInfo(cube_info)) {
                        if (!cube_info.multi_cubeinfo_.empty()) {
                            xid_ = cube_info.multi_cubeinfo_[0].kad_key_.Get();
                        }
                    }
                }
            }

            // add to admin
            cubenet::CubeAdminIns.GetCubeAlarmCenter()->UpdateHugeP2pStats(
                xid_, send_fail_.load(), send_count_.load(), recv_count_.load(), owd_q_,
                drop_rate_q_);
        }

        void AddBroadcastStat(uint32_t msg_id) {
            std::unique_lock<std::mutex> lock(mutex_);
            cubenet::BroadcastItem bc_item;
            bc_item.msg_id_ = msg_id;
            bc_item.total_size_ = total_nodes_size_;

            broadcast_msg_list_[msg_id] = bc_item;
        }

        void UpdateBroadcastStat(uint32_t msg_id, uint32_t owd) {
            std::unique_lock<std::mutex> lock(mutex_);
            auto ifind = broadcast_msg_list_.find(msg_id);
            if (ifind == broadcast_msg_list_.end()) {
                std::cout << "UpdateBroadcastStat failed, not found msg_id:" << msg_id << std::endl;
                return;
            }
            ifind->second.Update(owd);

            {
                if (xid_.empty()) {
                    cubenet::CubeInfo cube_info;
                    if (p2p_net_->QueryNetworkInfo(cube_info)) {
                        if (!cube_info.multi_cubeinfo_.empty()) {
                            xid_ = cube_info.multi_cubeinfo_[0].kad_key_.Get();
                        }
                    }
                }
            }

            // add to admin
            cubenet::CubeAdminIns.GetCubeAlarmCenter()->UpdateHugeP2pStats(xid_, ifind->second);
        }

        void PrintStat() {
            std::cout << "\nbegin ######################################" << std::endl;
            std::cout << "p2p_node.index      = " << index_ << std::endl;
            std::cout << "p2p_node.send_fail  = " << send_fail_ << std::endl;
            std::cout << "p2p_node.send_count = " << send_count_ << std::endl;
            std::cout << "p2p_node.recv_count = " << recv_count_ << std::endl;
            std::cout << "p2p_node.send_bytes = " << send_bytes_ << std::endl;
            std::cout << "p2p_node.recv_bytes = " << recv_bytes_ << std::endl;

            // calculate tps
            static uint32_t old_send_count = 0;
            static uint32_t old_recv_count = 0;
            static uint32_t old_send_bytes = 0;
            static uint32_t old_recv_bytes = 0;

            if (old_send_count > 0) {
                auto send_tps =
                    (send_count_.load() - old_send_count) / float(PrintStatInterval / 1000.0);
                std::cout << "p2p_node.send_tps = " << send_tps << std::endl;
            }
            if (old_recv_count > 0) {
                auto recv_tps =
                    (recv_count_.load() - old_recv_count) / float(PrintStatInterval / 1000.0);
                std::cout << "p2p_node.recv_tps = " << recv_tps << std::endl;
            }
            if (old_send_bytes > 0) {
                auto send_band = (send_bytes_.load() - old_send_bytes) / 1000.0 / 1000.0 /
                                 float(PrintStatInterval / 1000.0);  // MB/s
                std::cout << "p2p_node.send_band(MB/s) = " << send_band << std::endl;
            }
            if (old_recv_bytes > 0) {
                auto recv_band = (recv_bytes_.load() - old_recv_bytes) / 1000.0 / 1000.0 /
                                 float(PrintStatInterval / 1000.0);  // MB/s
                std::cout << "p2p_node.recv_band(MB/s) = " << recv_band << std::endl;
            }
            old_send_count = send_count_.load();
            old_recv_count = recv_count_.load();
            old_send_bytes = send_bytes_.load();
            old_recv_bytes = recv_bytes_.load();

            {
                std::unique_lock<std::mutex> lock(mutex_);
                int size = owd_q_.size();
                uint32_t n = std::min(size, 5);
                for (int i = n - 1; i >= 0; --i) {
                    auto& owd_item = owd_q_[size - 1 - i];
                    std::cout << "time:" << owd_item.timestamp_ << " owd:" << owd_item.owd_ms_
                              << "  ";
                }
                std::cout << std::endl;
            }

            {
                std::unique_lock<std::mutex> lock(mutex_);
                int size = drop_rate_q_.size();
                uint32_t n = std::min(size, 5);
                for (int i = n - 1; i >= 0; --i) {
                    auto& drop_rate_item = drop_rate_q_[size - 1 - i];
                    std::cout << "time:" << drop_rate_item.belong_timestamp_
                              << " send:" << drop_rate_item.send_count_
                              << " recv:" << drop_rate_item.recv_count_
                              << " drop_rate:" << drop_rate_item.drop_rate_ << "  ";
                }
                std::cout << std::endl;
            }

            {
                std::unique_lock<std::mutex> lock(mutex_);
                int size = broadcast_msg_list_.size();
                int begin = size - 10;
                begin = begin > 0 ? begin : 0;
                auto it = broadcast_msg_list_.begin();
                std::advance(it, begin);
                for (; it != broadcast_msg_list_.end(); ++it) {
                    it->second.PrintStat();
                }
            }

            std::cout << "end   ######################################\n" << std::endl;
        }

    public:
        uint32_t index_;
        std::string nid_;
        std::string xid_;
        uint32_t total_nodes_size_{0};
        std::atomic<uint32_t> send_fail_{0};
        std::atomic<uint32_t> send_count_{0};
        std::atomic<uint32_t> recv_count_{0};
        std::atomic<uint32_t> send_bytes_{0};
        std::atomic<uint32_t> recv_bytes_{0};
        std::shared_ptr<cubenet::P2pNetwork> p2p_net_{nullptr};

    private:
        std::mutex mutex_;
        // Keep most recent 3600 records
        uint32_t keep_max_{3600};
        // oneway-delay one-way delay
        std::deque<cubenet::OwdItem> owd_q_;
        std::deque<cubenet::DropRateItem> drop_rate_q_;
        std::map<uint32_t, cubenet::BroadcastItem> broadcast_msg_list_;
    };
    using P2pNodeStatPtr = std::shared_ptr<P2pNodeStat>;

private:
    CubeCommandOption cube_option_;
    // key is index, from 0 to huge size
    std::map<uint32_t, P2pNodeStatPtr> p2p_nodes_map_;
    std::shared_ptr<cubenet::IoCtxThreadGroup> cube_thread_group_;
    std::shared_ptr<cubenet::Timer> timer_;
    std::shared_ptr<cubenet::Timer> broadcast_timer_;
    std::shared_ptr<cubenet::Timer> print_stat_timer_;
    uint32_t timer_interval_ = 1000;  // 1s
    std::atomic<bool> stop_{false};
    std::vector<std::thread> bench_th_;

public:
    bool SendMessage(P2pNodeStatPtr p2p_node, const std::string& dest_addr, const std::string& msg,
                     uint32_t msg_type, uint32_t msg_id = 0, uint32_t owd = -1) {
        auto p2p_net = p2p_node->p2p_net_;
        auto host_addr = p2p_node->nid_;
        bp::ptree root;
        root.put("src", cubenet::HexEncode(host_addr));
        root.put("dest", cubenet::HexEncode(dest_addr));
        // make sure msg is not binary
        root.put("msg", cubenet::HexEncode(msg));
        root.put("msg_type", msg_type);
        bool req = false;
        uint64_t timestamp = 0;
        if (msg_id == 0) {
            req = true;
            msg_id = TestMsgIdIns.Id();

            // add timestamp to last 8 bytes
            std::chrono::time_point<std::chrono::system_clock> now =
                std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            root.put("timestamp", timestamp);
        }
        root.put("msg_id", msg_id);

        if (owd != (uint32_t)-1) {
            root.put("owd", owd);
        }

        root.put("is_broadcast", false);

        std::stringstream ss;
        bp::write_json<bp::ptree>(ss, root);
        auto ss_str = ss.str();
        auto ss_bytes = std::make_shared<cubenet::bytes>(ss_str.begin(), ss_str.end());
        cubenet::UInt32ToBytes(ss_bytes.get(), msg_type);

        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        cubenet::bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};
        auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes);
        if (req) {  // req
            if (!status) {
                p2p_node->send_fail_ += 1;
            } else {
                p2p_node->send_count_ += 1;
                p2p_node->send_bytes_ += ss_bytes->size();
                p2p_node->UpdateDropRateQueue(timestamp, true);
            }
        }
        return status;
    }

    bool BroadcastMessage(P2pNodeStatPtr p2p_node, const std::string& host_addr,
                          const std::string& msg, uint32_t msg_type,
                          const std::vector<std::string>& dest_addr_list = {}) {
        auto p2p_net = p2p_node->p2p_net_;
        bp::ptree root;
        root.put("src", cubenet::HexEncode(host_addr));
        root.put("dest", "");
        // make sure msg is not binary
        root.put("msg", cubenet::HexEncode(msg));
        auto msg_id = TestMsgIdIns.Id();
        root.put("msg_id", msg_id);
        root.put("msg_type", msg_type);

        // add timestamp to last 8 bytes
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        uint64_t ms_now = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        root.put("timestamp", ms_now);
        root.put("is_broadcast", true);

        std::stringstream ss;
        bp::write_json<bp::ptree>(ss, root);
        auto ss_str = ss.str();
        auto ss_bytes = std::make_shared<cubenet::bytes>(ss_str.begin(), ss_str.end());
        cubenet::UInt32ToBytes(ss_bytes.get(), msg_type);

        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        std::vector<cubenet::bytes> address_list;
        for (const auto& item : dest_addr_list) {
          cubenet::bytes dest_addr_bytes{item.begin(), item.end()};
            address_list.push_back(dest_addr_bytes);
        }

        p2p_node->AddBroadcastStat(msg_id);
        auto status = p2p_net->BroadcastMessage(kad_prefix, ss_bytes, address_list);
        if (status) {
            // std::cout << "broadcast msg:" << msg_id << " ok" << std::endl;
            CUBE_LOG_INFO("broadcast msg:%u ok", msg_id);
        }
        return status;
    }

    void HandleTestMessage(P2pNodeStatPtr p2p_node, const cubenet::KadKeyPrefix& kadkey_prefix,
                           const cubenet::bytes& src_nid, std::shared_ptr<cubenet::bytes> raw_data) {
        auto p2p_net = p2p_node->p2p_net_;
        auto size = raw_data->size();
        uint32_t msg_type = cubenet::BytesToUInt32((uint8_t*)(&raw_data->at(size - 4)));

        switch (TestMessageType(msg_type)) {
        case TestMessageType::kTestMsgReq: {
            auto end_it = raw_data->begin();
            std::advance(end_it, raw_data->size() - 4);
            std::string raw_data_str{raw_data->begin(), end_it};
            std::stringstream ss(raw_data_str);
            bp::ptree root;
            bp::read_json<boost::property_tree::ptree>(ss, root);
            std::string src = cubenet::HexDecode(root.get<std::string>("src"));
            std::string msg = cubenet::HexDecode(root.get<std::string>("msg"));
            uint32_t msg_id = root.get<uint32_t>("msg_id");
            uint64_t send_timestamp = root.get<uint64_t>("timestamp");
            std::chrono::time_point<std::chrono::system_clock> now =
                std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now =
                std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            auto ms_owd = ms_now - send_timestamp;

            // exchange src and dest, now src is dest
            SendMessage(p2p_node, src, msg, TestMessageType::kTestMsgRes, msg_id, ms_owd);
            break;
        }

        case TestMessageType::kTestMsgRes: {
            auto end_it = raw_data->begin();
            std::advance(end_it, raw_data->size() - 4);
            std::string raw_data_str{raw_data->begin(), end_it};
            std::stringstream ss(raw_data_str);
            bp::ptree root;
            bp::read_json<boost::property_tree::ptree>(ss, root);
            p2p_node->recv_count_ += 1;
            p2p_node->recv_bytes_ += raw_data->size();

            std::chrono::time_point<std::chrono::system_clock> now =
                std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now =
                std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            uint32_t ms_owd = root.get<uint32_t>("owd");

            p2p_node->UpdateOwdQueue(ms_now, ms_owd);
            p2p_node->UpdateDropRateQueue(ms_now, false);
            break;
        }

        case TestMessageType::kTestBroadcastMsgReq: {
            auto end_it = raw_data->begin();
            std::advance(end_it, raw_data->size() - 4);
            std::string raw_data_str{raw_data->begin(), end_it};
            std::stringstream ss(raw_data_str);
            bp::ptree root;
            bp::read_json<boost::property_tree::ptree>(ss, root);
            std::string src = cubenet::HexDecode(root.get<std::string>("src"));
            std::string msg = cubenet::HexDecode(root.get<std::string>("msg"));
            uint32_t msg_id = root.get<uint32_t>("msg_id");
            uint64_t send_timestamp = root.get<uint64_t>("timestamp");
            std::chrono::time_point<std::chrono::system_clock> now =
                std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now =
                std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            auto ms_owd = ms_now - send_timestamp;

            // recv broadcast message, but echo back using unicast
            SendMessage(p2p_node, src, msg, TestMessageType::kTestBroadcastMsgRes, msg_id, ms_owd);

            break;
        }

        case TestMessageType::kTestBroadcastMsgRes: {
            auto end_it = raw_data->begin();
            std::advance(end_it, raw_data->size() - 4);
            std::string raw_data_str{raw_data->begin(), end_it};
            std::stringstream ss(raw_data_str);
            bp::ptree root;
            bp::read_json<boost::property_tree::ptree>(ss, root);
            uint32_t ms_owd = root.get<uint32_t>("owd");
            uint32_t msg_id = root.get<uint32_t>("msg_id");

            p2p_node->UpdateBroadcastStat(msg_id, ms_owd);
            break;
        }

        case TestMessageType::kBenchTestUnicastPing: {
            p2p_node->recv_count_ += 1;
            p2p_node->recv_bytes_ += raw_data->size();

            if (stop_.load()) {
                break;
            }

            // send pong back
            for (uint32_t i = 0; i < 4; ++i) {
                // remove 4 bytes uint32_t
                raw_data->pop_back();
            }
            cubenet::UInt32ToBytes(raw_data.get(), kBenchTestUnicastPong);
            auto status = p2p_net->SendMessage(kadkey_prefix, src_nid, raw_data);
            if (status) {
                p2p_node->send_count_ += 1;
                p2p_node->send_bytes_ += raw_data->size();
            }
            break;
        }

        case TestMessageType::kBenchTestUnicastPong: {
            p2p_node->recv_count_ += 1;
            p2p_node->recv_bytes_ += raw_data->size();

            if (stop_.load()) {
                break;
            }

            // continue send ping
            for (uint32_t i = 0; i < 4; ++i) {
                // remove 4 bytes uint32_t
                raw_data->pop_back();
            }
            cubenet::UInt32ToBytes(raw_data.get(), kBenchTestUnicastPing);
            auto status = p2p_net->SendMessage(kadkey_prefix, src_nid, raw_data);
            if (status) {
                p2p_node->send_count_ += 1;
                p2p_node->send_bytes_ += raw_data->size();
            }
            break;
        }

        case TestMessageType::kBenchTestUnicastAsyncPing: {
            p2p_node->recv_count_ += 1;
            p2p_node->recv_bytes_ += raw_data->size();

            if (stop_.load()) {
                break;
            }
            break;
        }

        case TestMessageType::kBenchTestBroadcastAsyncPing: {
            p2p_node->recv_count_ += 1;
            p2p_node->recv_bytes_ += raw_data->size();

            if (stop_.load()) {
                break;
            }
            break;
        }

        default:
            std::cout << "HandleTestMessage invalid message type:" << msg_type << std::endl;
            break;
        }
    }

    P2pNodeStatPtr RunP2p(const std::string& config_path) {
        auto p2p_node = std::make_shared<P2pNodeStat>();
        auto p2p_net = p2p_node->p2p_net_;
        auto handle_message_callback = [p2p_node, this](const cubenet::KadKeyPrefix& kadkey_prefix,
                                                        const cubenet::bytes& src_nid,
                                                        std::shared_ptr<cubenet::bytes> raw_data) {
            HandleTestMessage(p2p_node, kadkey_prefix, src_nid, raw_data);
        };
        p2p_net->RegisterMessageHandler(handle_message_callback);

        std::shared_ptr<cubenet::Logger> logger = std::make_shared<cubenet::CubeLogger>();
        cubenet::LogUtil::SetLogger(logger);

        if (!p2p_net->Initialize(config_path)) {
            std::cout << "p2p_net init failed" << std::endl;
            return nullptr;
        }
        if (!p2p_net->Startup()) {
            std::cout << "p2p_net start failed" << std::endl;
            return nullptr;
        }
        return p2p_node;
    }

    std::string UpdateLogConfig(const std::string& log_config_file, uint32_t index) {
        std::string config_path = log_config_file;
        std::string new_config_file = config_path + "_" + std::to_string(index);
        try {
            bp::ptree config_root;
            bfs::path cfg_path = config_path;
            if (!cfg_path.is_absolute()) {
                config_path = cubenet::GetCurrentWorkingDir() + config_path;
            }

            if (!boost::filesystem::exists(config_path)) {
                std::cerr << "config file:" << config_path << " not exist" << std::endl;
                return "";
            }
            bp::read_json<boost::property_tree::ptree>(config_path, config_root);

            auto op_cube_config_root = config_root.get_child_optional("cubenet");
            if (!op_cube_config_root) {
                std::cout << "update config:" << log_config_file << "failed for index:" << index
                          << std::endl;
                return "";
            }
            // attention: auto& is important, or will not change even modify
            auto& cube_config_root = op_cube_config_root.get();
            std::string log_filename = cube_config_root.get<std::string>("filename");
            log_filename = log_filename + "_" + std::to_string(index);
            cube_config_root.erase("filename");
            cube_config_root.add("filename", log_filename);

            // write to json file
            bp::write_json<bp::ptree>(new_config_file, config_root);
            std::cout << "update config:" << new_config_file << " ok for index:" << index
                      << std::endl;
        } catch (...) {
            std::cout << "update config:" << new_config_file << " failed for index:" << index
                      << std::endl;
            return "";
        }

        return new_config_file;
    }

    std::string UpdateConfig(const std::string& config_file, uint32_t index,
                             const std::string& nid_prefix, const std::string& seed_ip,
                             uint16_t first_port, bool http_status = false) {
        std::string config_path = config_file;
        std::string new_config_file = config_path;
        try {
            bp::ptree config_root;
            bfs::path cfg_path = config_path;
            if (!cfg_path.is_absolute()) {
                config_path = cubenet::GetCurrentWorkingDir() + config_path;
            }
            new_config_file = config_path + "_" + std::to_string(index);

            if (!boost::filesystem::exists(config_path)) {
                std::cerr << "config file:" << config_path << " not exist" << std::endl;
                return "";
            }
            bp::read_json<boost::property_tree::ptree>(config_path, config_root);

            auto op_cube_config_root = config_root.get_child_optional("cubenet");
            if (!op_cube_config_root) {
                std::cout << "update config:" << config_file << "failed for index:" << index
                          << std::endl;
                return "";
            }
            // attention: auto& is important, or will not change even modify
            auto& cube_config_root = op_cube_config_root.get();

            // update log file
            auto& logging_root = cube_config_root.get_child("logging");
            std::string log_conf = logging_root.get<std::string>("log_conf");
            auto new_log_conf = UpdateLogConfig(log_conf, index);
            // init log
            demo::CUBENET_INIT_LOG(new_log_conf);
            logging_root.erase("log_conf");
            logging_root.add("log_conf", new_log_conf);

            auto& p2p_root = cube_config_root.get_child("p2p");
            p2p_root.erase("nid");
            auto nid = CreateHexNid(nid_prefix, index);
            p2p_root.add("nid", nid);

            auto& host_root = p2p_root.get_child("host");
            std::string protocol_str = "ssl";
            for (auto& item : host_root) {
                /*
                {
                  "protocol": "ssl",
                  "ip": "0.0.0.0",
                  "port": 18230
                }
                */

                protocol_str = item.second.get<std::string>("protocol");
                item.second.erase("port");
                item.second.add("port", first_port + index);
                break;
            }

            auto& seeds_root = p2p_root.get_child("seeds");
            seeds_root.clear();
            // only one seed, first node as seed
            for (uint32_t i = 0; i < 1; ++i) {
                auto seed_port = first_port + i;
                auto seed_nid = CreateHexNid(nid_prefix, i);

                bp::ptree pitem;
                pitem.put("protocol", protocol_str);
                pitem.put("ip", seed_ip);
                pitem.put("port", seed_port);
                pitem.put("nid", seed_nid);

                seeds_root.push_back(std::make_pair("", pitem));
            }

            // update admin.http module
            auto op_admin_root = cube_config_root.get_child_optional("admin");
            if (op_admin_root) {
                auto op_http_root = op_admin_root.get().get_child_optional("http_server");
                if (op_http_root) {
                    auto& http_root = op_http_root.get();
                    if (http_status) {
                        for (auto& item : http_root) {
                            auto& http_server_info = item.second;
                            http_server_info.erase("status");
                            http_server_info.add("status", true);
                        }
                    }
                }
            }

            // write to json file
            bp::write_json<bp::ptree>(new_config_file, config_root);
            std::cout << "update config:" << new_config_file << " ok for index:" << index
                      << std::endl;
        } catch (...) {
            std::cout << "update config:" << new_config_file << " failed for index:" << index
                      << std::endl;
            return "";
        }

        return new_config_file;
    }

    bool RunHugeP2p(const std::string& config_file, const std::string& nid_prefix,
                    const std::string& seed_ip, uint16_t first_port, uint32_t total_size,
                    uint32_t index = 0, bool http_status = false) {
        auto new_config_file =
            UpdateConfig(config_file, index, nid_prefix, seed_ip, first_port, http_status);
        if (new_config_file.empty()) {
            return false;
        }

        auto p2p_node = RunP2p(new_config_file);
        if (!p2p_node) {
            return false;
        }

        std::string host_addr = CreateNid(nid_prefix, index);
        p2p_node->nid_ = host_addr;
        p2p_node->index_ = index;
        // not including self
        p2p_node->total_nodes_size_ = total_size - 1;
        p2p_nodes_map_[index] = p2p_node;
        std::cout << "start p2p_node ok for index:" << index
                  << " host_addr:" << cubenet::HexEncode(host_addr) << std::endl;

        return true;
    }

    void OnTimerPrintStat(const P2pNodeStatPtr& p2p_node) {
        p2p_node->PrintStat();

        print_stat_timer_->ExpiresAfter(std::chrono::milliseconds(PrintStatInterval));
        print_stat_timer_->AsyncWait(std::bind(&TestCubeNet::OnTimerPrintStat, this, p2p_node));
    }

    void CreateFirewallRules(const std::string& nid_prefix, uint32_t index, uint32_t size) {
        if (size <= 4) {
            // only useable for nodes size large 4
            return;
        }

        if (index < 4) {
            // bootstrap nodes
            return;
        }

        std::string host_addr = CreateNid(nid_prefix, index);

        std::string strategy = "random";

        // using random strategy
        if (strategy == "random") {
            cubenet::NidTablesPtr nid_tables = std::make_shared<cubenet::NidTables>();

            // ban input
            // auto unreachable_size_input = size / 2 + size / 4;
            auto unreachable_size_input = size / 2 + size / 4 + size / 8;
            std::set<uint32_t> unreachable_input_set;
            while (true) {
                uint32_t random_index = cubenet::RandomUint32() % size;
                if (random_index == index) {
                    continue;
                }
                if (!(unreachable_input_set.insert(random_index).second)) {
                    // already in set
                    continue;
                }
                std::string dest_addr = CreateNid(nid_prefix, random_index);

                // ban input
                cubenet::NidTablesRule rule;
                rule.src_nid_ = dest_addr;  // ban src nid
                rule.direction_ = cubenet::kINPUT;
                rule.action_ = cubenet::kREJECT;  // not allow connect
                nid_tables->AddRule(rule);
                std::cout << "host:" << cubenet::HexEncode(host_addr)
                          << " add nidtables rule: REJECT INPUT from "
                          << cubenet::HexEncode(rule.src_nid_) << std::endl;

                if (unreachable_input_set.size() >= unreachable_size_input) {
                    break;
                }
            }  // end while (true)

            // ban output
            auto unreachable_size_output = (size - 4) / 4;  // not include bootstrap 4 nodes
            std::set<uint32_t> unreachable_output_set;
            while (true) {
                uint32_t random_index = cubenet::RandomUint32() % size;
                if (random_index == index) {
                    continue;
                }
                if (!(unreachable_output_set.insert(random_index).second)) {
                    // already in set
                    continue;
                }
                if (random_index < 4) {
                    continue;
                }
                std::string dest_addr = CreateNid(nid_prefix, random_index);

                // ban output
                cubenet::NidTablesRule rule;
                rule.dst_nid_ = dest_addr;  // ban dst nid
                rule.direction_ = cubenet::kOUTPUT;
                rule.action_ = cubenet::kREJECT;  // not allow connect
                nid_tables->AddRule(rule);
                std::cout << "host:" << cubenet::HexEncode(host_addr)
                          << " add nidtables rule: REJECT OUTPUT to "
                          << cubenet::HexEncode(rule.src_nid_) << std::endl;

                if (unreachable_output_set.size() >= unreachable_size_output) {
                    break;
                }
            }  // end while (true)

            cubenet::CubeAdminIns.GetCubeFirewall()->AddNodeTables(host_addr, nid_tables);
        } else {  // or use custom define strategy
            cubenet::NidTablesPtr nid_tables = std::make_shared<cubenet::NidTables>();
            std::vector<std::string> unreachable_nodes;
            // unreachable_nodes.push_back("node1"); // push back ban node_id
            // unreachable_nodes.push_back("node2"); // push back ban node_id
            // unreachable_nodes.push_back("node3"); // push back ban node_id

            for (const auto& dest_addr : unreachable_nodes) {
                cubenet::NidTablesRule rule;
                rule.src_nid_ = dest_addr;  // ban src nid
                rule.direction_ = cubenet::kINPUT;
                rule.action_ = cubenet::kREJECT;  // not allow connect

                nid_tables->AddRule(rule);
                std::cout << "host:" << cubenet::HexEncode(host_addr)
                          << " add nidtables rule: REJECT " << cubenet::HexEncode(rule.src_nid_)
                          << std::endl;
            }

            cubenet::CubeAdminIns.GetCubeFirewall()->AddNodeTables(host_addr, nid_tables);
        }  // end if (strategy == "random")

    }  // end void CreateFirewallRules(...)

    void OnTimerSendMessage(const std::string& nid_prefix, uint32_t index, uint32_t size,
                            const std::string& hex_dest_node, uint32_t call_times = 0) {
        auto time_interval = timer_interval_;
        if (call_times == 0) {
            std::cout << "now start send message test...after 10s\n" << std::endl;
            std::cout << "now start braodcast message test...after 10s\n" << std::endl;
            time_interval = 10000;  // 10s
            timer_->ExpiresAfter(std::chrono::milliseconds(time_interval));
            timer_->AsyncWait(std::bind(&TestCubeNet::OnTimerSendMessage, this, nid_prefix, index,
                                        size, hex_dest_node, ++call_times));
            return;
        }

        std::string dest_addr = cubenet::HexDecode(hex_dest_node);
        auto p2p_node_1 = p2p_nodes_map_[index];
        std::string msg = cubenet::RandomString(100);
        bool status = SendMessage(p2p_node_1, dest_addr, msg, TestMessageType::kTestMsgReq);
        if (!status) {
            std::cout << "sendmessage failed" << std::endl;
        }

        timer_->ExpiresAfter(std::chrono::milliseconds(timer_interval_));
        timer_->AsyncWait(std::bind(&TestCubeNet::OnTimerSendMessage, this, nid_prefix, index, size,
                                    hex_dest_node, ++call_times));
    }  // end void OnTimerSendMessage(...)

    void TestUnicastBandwithSync(const std::string& nid_prefix, uint32_t index, uint32_t size,
                                 uint32_t data_size, const std::string& hex_dest_node) {
        if (cube_option_.test_mode_ != TestModeEnum::BandwithSync) {
            return;
        }
        std::cout << "ping-pong benchtest unicast will begin after 15s..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));

        std::string msg = cubenet::RandomString(data_size);
        uint32_t msg_type = kBenchTestUnicastPing;
        auto ss_bytes = std::make_shared<cubenet::bytes>(msg.begin(), msg.end());
        cubenet::UInt32ToBytes(ss_bytes.get(), msg_type);
        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        auto p2p_node = p2p_nodes_map_[index];
        auto p2p_net = p2p_node->p2p_net_;

        std::string dest_addr = cubenet::HexDecode(hex_dest_node);
        cubenet::bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};

        std::cout << "bengin ping-pong benchtest unicast from:" << index
                  << " to dest:" << hex_dest_node << std::endl;
        auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes);
        if (!status) {
            p2p_node->send_fail_ += 1;
        } else {
            p2p_node->send_count_ += 1;
            p2p_node->send_bytes_ += ss_bytes->size();
        }
    }  // end void TestUnicastBandwithSync(...)

    void TestUnicastBandwithAsync(const std::string& nid_prefix, uint32_t index, uint32_t size,
                                  uint32_t data_size, uint32_t send_sleep_ms,
                                  const std::string& hex_dest_node) {
        if (cube_option_.test_mode_ != TestModeEnum::BandwithAsync) {
            return;
        }

        auto th_call = [this, nid_prefix, index, size, data_size, send_sleep_ms, hex_dest_node](uint32_t thread_index) {
            SetCurrentThreadName(("cube_uni_bw_" + std::to_string(thread_index)).c_str());
            std::cout << "async ping benchtest unicast will begin after 15s..." << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(1));

            std::string msg = cubenet::RandomString(data_size);
            uint32_t msg_type = kBenchTestUnicastAsyncPing;
            auto ss_bytes = std::make_shared<cubenet::bytes>(msg.begin(), msg.end());
            cubenet::UInt32ToBytes(ss_bytes.get(), msg_type);
            cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
            auto p2p_node = p2p_nodes_map_[index];
            auto p2p_net = p2p_node->p2p_net_;

            std::string dest_addr = cubenet::HexDecode(hex_dest_node);
            cubenet::bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};

            std::cout << "bengin async ping benchtest unicast from:" << index
                      << " to dest:" << hex_dest_node << std::endl;
            uint32_t idx = 0;
            while (!stop_.load()) {
                auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes);
                if (!status) {
                    p2p_node->send_fail_ += 1;
                } else {
                    p2p_node->send_count_ += 1;
                    p2p_node->send_bytes_ += ss_bytes->size();
                }
                if (send_sleep_ms != 0 && (idx % 200 == 0)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(send_sleep_ms));
                }
                ++idx;
            }
        };

        for (uint32_t i = 0; i < cube_option_.thread_num_; ++i) {
            auto th = std::thread(th_call, i);
            bench_th_.push_back(std::move(th));
            std::cout << "start " << i << " thread..." << std::endl;
        }
        for (uint32_t i = 0; i < cube_option_.thread_num_; ++i) {
            bench_th_[i].detach();
        }

    }  // end void TestUnicastBandwithAsync(...)

    void TestBroadcastBandwithAsync(const std::string& nid_prefix, uint32_t index, uint32_t size,
                                    uint32_t data_size, uint32_t send_sleep_ms) {
        if (cube_option_.test_mode_ != TestModeEnum::BroadcastBandwithAsync) {
            return;
        }

        auto th_call = [&, nid_prefix, index, size, data_size, send_sleep_ms](uint32_t thread_index) {
                SetCurrentThreadName(("cube_bd_bw_" + std::to_string(thread_index)).c_str());
                std::cout << "async ping benchtest broadcast will begin after 5s..." << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(3));

            std::string msg = cubenet::RandomString(data_size);
            uint32_t msg_type = kBenchTestBroadcastAsyncPing;
            auto ss_bytes = std::make_shared<cubenet::bytes>(msg.begin(), msg.end());
            cubenet::UInt32ToBytes(ss_bytes.get(), msg_type);
            cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
            auto ifind = p2p_nodes_map_.find(index);
            if (ifind == p2p_nodes_map_.end()) {
                return;
            }
            auto p2p_node = ifind->second;
            auto p2p_net = p2p_node->p2p_net_;

            std::vector<cubenet::bytes> address_list;
            /*
            for (const auto& item : dest_addr_list) {
                bytes dest_addr_bytes{item.begin(), item.end()};
                address_list.push_back(dest_addr_bytes);
            }
            */

            std::cout << "bengin async ping benchtest broadcast from:" << index
                      << " to dest:" << address_list.size() << std::endl;
                uint32_t idx = 0;
                while (!stop_.load()) {
                    auto status = p2p_net->BroadcastMessage(kad_prefix, ss_bytes, address_list);
                    if (!status) {
                        p2p_node->send_fail_ += 1;
                    } else {
                        p2p_node->send_count_ += 1;
                        p2p_node->send_bytes_ += ss_bytes->size();
                    }
                    if (send_sleep_ms != 0 && (idx % 200 == 0)) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(send_sleep_ms));
                    }
                    ++idx;
                }
        };

        for (uint32_t i = 0; i < cube_option_.thread_num_; ++i) {
            auto th = std::thread(th_call, i);
            bench_th_.push_back(std::move(th));
            std::cout << "start " << i << " thread..." << std::endl;
        }
        for (uint32_t i = 0; i < cube_option_.thread_num_; ++i) {
            bench_th_[i].detach();
        }

    }  // end void TestBroadcastBandwidthAsync(...)

    void OnTimerBroadcastMessage(const std::string& nid_prefix, uint32_t index,
                                 uint32_t call_times = 0) {
        auto time_interval = timer_interval_;
        if (call_times == 0) {
            std::cout << "now start braodcast message test...after 10s\n" << std::endl;
            time_interval = 10000;  // 10s
            broadcast_timer_->ExpiresAfter(std::chrono::milliseconds(time_interval));
            broadcast_timer_->AsyncWait(std::bind(&TestCubeNet::OnTimerBroadcastMessage, this,
                                                  nid_prefix, index, ++call_times));
            return;
        }

        std::string host_addr = CreateNid(nid_prefix, index);
        auto p2p_node_1 = p2p_nodes_map_[index];
        std::string msg = cubenet::RandomString(100);
        auto status =
            BroadcastMessage(p2p_node_1, host_addr, msg, TestMessageType::kTestBroadcastMsgReq, {});
        if (!status) {
            std::cout << "broadcast message failed" << std::endl;
        }

        broadcast_timer_->ExpiresAfter(std::chrono::milliseconds(timer_interval_));
        broadcast_timer_->AsyncWait(std::bind(&TestCubeNet::OnTimerBroadcastMessage, this,
                                              nid_prefix, index, ++call_times));
    }  // end void OnTimerSendMessage(...)

    void StartTest() {
        stop_.store(false);
        auto& cube_option = cube_option_;
        if (cube_option.size_ < 2) {
            std::cout << "size at least >=2" << std::endl;
            return;
        }

        // uint32_t node_id_len = 32;
        // the last 4 bytes for number [0000 - 9999]
        std::string nid_prefix = NID_PREFIX;  // must be 28 bytes
        uint16_t first_port = cube_option.seed_port_;

        if (cube_option.firewall_status_) {
            CreateFirewallRules(nid_prefix, cube_option.index_, cube_option.size_);
        }

        if (!RunHugeP2p(cube_option.config_path_, nid_prefix, cube_option.seed_ip_, first_port,
                        cube_option.size_, cube_option.index_, cube_option.http_status_)) {
            return;
        }

        auto& p2p_node_host = p2p_nodes_map_[cube_option.index_];
        OnTimerPrintStat(p2p_node_host);

        if (cube_option.test_mode_ == TestModeEnum::BandwithSync) {
            TestUnicastBandwithSync(nid_prefix, cube_option.index_, cube_option.size_,
                                    cube_option.data_size_, cube_option.hex_dest_node_);
            // ignore unicast_status or broadcast status
        } else if (cube_option.test_mode_ == TestModeEnum::BandwithAsync) {
            TestUnicastBandwithAsync(nid_prefix, cube_option.index_, cube_option.size_,
                                     cube_option.data_size_, cube_option.send_sleep_ms_,
                                     cube_option.hex_dest_node_);
        } else if (cube_option.test_mode_ == TestModeEnum::BroadcastBandwithAsync) {
            TestBroadcastBandwithAsync(nid_prefix, cube_option.index_, cube_option.size_,
                                       cube_option.data_size_, cube_option.send_sleep_ms_);
        } else {
            if (cube_option.unicast_status_) {
                OnTimerSendMessage(nid_prefix, cube_option.index_, cube_option.size_,
                                   cube_option.hex_dest_node_);
            }

            if (cube_option.broadcast_status_) {
                OnTimerBroadcastMessage(nid_prefix, cube_option.index_);
            }
        }
    }  // end void StartTest(...)

};  // end class TestCubeNet

void Run(const po::variables_map& vm) {
    CubeCommandOption cube_option;

    cube_option.config_path_ = vm["conf"].as<std::string>();
    cube_option.index_ = vm["index"].as<uint32_t>();
    uint32_t size = vm["size"].as<uint32_t>();
    if (size <= 1) {
        std::cout << "invalid size" << std::endl;
        return;
    }
    cube_option.size_ = size;
    cube_option.seed_ip_ = vm["seed_ip"].as<std::string>();
    cube_option.seed_port_ = vm["seed_port"].as<uint32_t>();
    cube_option.firewall_status_ = vm["firewall"].as<std::string>() == "on" ? true : false;
    cube_option.unicast_status_ = vm["unicast"].as<std::string>() == "on" ? true : false;
    std::string mode = vm["mode"].as<std::string>();
    cube_option.test_mode_ = TestModeEnum::Invalid;
    if (mode == "band") {
        cube_option.test_mode_ = TestModeEnum::BandwithSync;
    } else if (mode == "bandasync") {
        cube_option.test_mode_ = TestModeEnum::BandwithAsync;
    } else if (mode == "broadcast_bandasync") {
        cube_option.test_mode_ = TestModeEnum::BroadcastBandwithAsync;
    } /* else if (mode == "rtt") {
        cube_option.test_mode_ = TestModeEnum::Rtt;
     } else if (mode == "manual") {
        cube_option.test_mode_ = TestModeEnum::Manual;
     }*/
    cube_option.send_sleep_ms_ = vm["send_sleep_ms"].as<uint32_t>();
    cube_option.broadcast_status_ = vm["broadcast"].as<std::string>() == "on" ? true : false;
    cube_option.http_status_ = vm["http"].as<std::string>() == "on" ? true : false;
    cube_option.data_size_ = vm["data_size"].as<uint32_t>();
    std::string hex_dest_node = vm["dest"].as<std::string>();
    if (hex_dest_node.size() > NID_PREFIX.size()) {
        if (hex_dest_node.size() != (2 * (NID_PREFIX.size() + 4))) {
            // invalid dest_node
            std::cout << "invalid dest_node, must be hex dest node, size 64" << std::endl;
            return;
        }
    } else {
        uint32_t dest_index = 0;
        if (hex_dest_node == "random") {
            uint32_t random_index = 0;
            while (true) {
                random_index = cubenet::RandomUint32() % size;
                if (random_index != cube_option.index_ /*&& (random_index > 4)*/) {
                    break;
                }
            }
            dest_index = random_index;
        } else {
            // cast to uint32_t
            dest_index = std::atoi(hex_dest_node.c_str());
        }
        hex_dest_node = CreateHexNid(NID_PREFIX, dest_index);
        std::cout << "random_dest_index:" << dest_index << " hex:" << hex_dest_node << std::endl;
    }
    cube_option.hex_dest_node_ = hex_dest_node;
    cube_option.thread_num_ = vm["thread_num"].as<uint32_t>();

#ifdef ENABLE_GPERF_CPU
    ProfilerStart("/tmp/huge_p2p_cpu.prof");
#endif

#ifdef ENABLE_GPERF_HEAP
    HeapProfilerStart("/tmp/huge_p2p_heap.log");
#endif

///*
    auto test_cubenet = std::make_shared<TestCubeNet>(cube_option);
    test_cubenet->StartTest();

    if (!cubenet::App.Startup()) {
        std::cerr << "app start failed" << std::endl;
        cubenet::App.Shutdown();
        return;
    }

    // will block here until signal catch
    cubenet::App.Run();

    // std::this_thread::sleep_for(std::chrono::seconds(6));
    test_cubenet->Stop();
    cubenet::App.Shutdown();
//*/

/*
    while (true) {
        auto test_cubenet = std::make_shared<TestCubeNet>(cube_option);
        test_cubenet->StartTest();
        std::this_thread::sleep_for(std::chrono::seconds(10));
        std::cout << "will stop" << std::endl;
        test_cubenet->Stop();
        //std::this_thread::sleep_for(std::chrono::seconds(600));
    }
*/


#ifdef ENABLE_GPERF_CPU
    ProfilerStop();
#endif

#ifdef ENABLE_GPERF_HEAP
    HeapProfilerStop();
#endif
}

int main(int argc, char* argv[]) {
    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help,h", "produce help message")(
        "conf,c", po::value<std::string>()->default_value("../conf/cubenet.conf"),
        "config file template")("version,v", "print version info")("index", po::value<uint32_t>(),
                                                                   "p2p node index in [0, size)")(
        "size", po::value<uint32_t>(), "huge size of p2p nodes")(
        "seed_ip", po::value<std::string>()->default_value("127.0.0.1"), "seeds ip addr")(
        "seed_port", po::value<uint32_t>()->default_value(19230), "seeds ip port")(
        "firewall", po::value<std::string>()->default_value("off"),
        "turn firewall on or off, default off")(
        "unicast", po::value<std::string>()->default_value("off"), "start unicast, default off")(
        "mode", po::value<std::string>()->default_value("off"),
        "available choices:off,manual,rtt,band,bandasync,broadcast_bandasync")(
        "dest", po::value<std::string>()->default_value("random"),
        "unicast/asyncping/pingpong hex_dest_node or dest_node_index")(
        "send_sleep_ms", po::value<uint32_t>()->default_value(10),
        "send 200 packets then sleep <send_sleep_ms>")(
        "thread_num", po::value<uint32_t>()->default_value(1), "thread num")(
        "broadcast", po::value<std::string>()->default_value("off"),
        "start broadcast, default off")("data_size", po::value<uint32_t>()->default_value(1024),
                                        "each raw data size, default is 1024bytes")(
        "http", po::value<std::string>()->default_value("off"), "turn http on or off, default off");

    po::variables_map vm;
    po::store(parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 0;
    }

    if (vm.count("version")) {
        // PrintVersion();
        std::cout << "version:0.1.0" << std::endl;
        return 0;
    }

    Run(vm);

    return 0;
}