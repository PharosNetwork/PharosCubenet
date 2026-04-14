// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#define CPPHTTPLIB_OPENSSL_SUPPORT
#include "example/p2p_node/include/p2p_performance.h"

#include <algorithm>
#include <thread>
#include <sstream>
#include <nlohmann/json.hpp>

#include <boost/beast/core.hpp>
#include <shared_mutex>
#include <boost/beast/http.hpp>
#include <boost/beast/version.hpp>
#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <cstdlib>
#include <iostream>
#include <atomic>
#include <vector>
#include <unordered_map>
#include <string>
#include "pamir/cetina/cetina.h"
#include "include/cubenet/metrics/metrics_const.h"

#include "include/cubenet/log/logging.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "include/cubenet/routing/neighbor_table_manager.h"
#include "include/cubenet/utils/utils.h"
#include "src/schema/cubenet.ssz.h"

namespace beast = boost::beast; // from <boost/beast.hpp>
namespace http = beast::http;   // from <boost/beast/http.hpp>
namespace net = boost::asio;    // from <boost/asio.hpp>
using tcp = net::ip::tcp;       // from <boost/asio/ip/tcp.hpp>

namespace cubenet {

std::mutex TestUnicastMtx;
std::mutex TestBroadcastMtx;
std::shared_mutex MsgMapMtx;

// begin class TestP2pNodeStat

// Calculate packet loss rate for a time interval
void TestP2pNodeStat::UpdateDropRateQueue(const uint64_t& timestamp, bool send, std::string task_id) {
    CUBE_LOG_INFO("UpdateDropRateQueue");
    /*std::unique_lock<std::mutex> lock(mutex_);
    auto msg_num = msg_num_map.find(task_id);
    cubenet::DropRateItem drop_rate_item{timestamp, send};
    drop_rate_item.send_count_ = msg_num->second.send_count_;
    drop_rate_item.recv_count_ = msg_num->second.recv_count_;
    drop_rate_item.drop_rate_ = msg_num->second.recv_count_/msg_num->second.send_count_;
    drop_rate_q_.push_back(drop_rate_item);
    auto task_drop_rate_q_ = drop_rate_map.find(task_id);
    if (task_drop_rate_q_ == drop_rate_map.end()) {
        std::vector<DropRateItem> task_drop_item;
        task_drop_item.push_back(drop_rate_item);
    }else{
        task_drop_rate_q_->second.push_back(drop_rate_item);
    }*/

}

// Record the owd value returned for each timestamp to form a time list, used to calculate the average owd and other metrics for a time interval
void TestP2pNodeStat::UpdateOwdQueue(const uint64_t& timestamp, const uint64_t& owd_ms, std::string task_id) {
    CUBE_LOG_INFO("UpdateDropRateQueue");
    /*std::unique_lock<std::mutex> lock(mutex_);

    cubenet::OwdItem owd_item{timestamp, owd_ms};
    auto task_own_q_ = owd_map.find(task_id);
    if (task_own_q_ == owd_map.end()) {
        std::vector<OwdItem> task_own;
        task_own.push_back(owd_item);
    }else{
        task_own_q_->second.push_back(owd_item);
    }*/


}

void TestP2pNodeStat::AddBroadcastStat(uint32_t msg_id, uint32_t now_total_nodes) {
    std::unique_lock<std::mutex> lock(mutex_);
    cubenet::BroadcastItem bc_item;
    bc_item.msg_id_ = msg_id;
    bc_item.total_size_ = now_total_nodes;

    broadcast_msg_list_[msg_id] = bc_item;
}

void TestP2pNodeStat::UpdateBroadcastStat(uint32_t msg_id, uint32_t owd, std::string task_id, std::string src_node) {

    CUBE_LOG_DEBUG("enter UpdateBroadcastStat");
    /*
    std::unique_lock<std::mutex> lock(mutex_);
    auto task_p2p_stat_ = broadcast_task_map.find(task_id);
    if (task_p2p_stat_ == broadcast_task_map.end()) {
        std::unordered_map<uint32_t, std::vector<SingleNodeItem>>  ts_item;
        broadcast_task_map[task_id] = ts_item;
    }
    auto msg_stat_ = broadcast_task_map[task_id].find(msg_id);
    if (msg_stat_ == broadcast_task_map[task_id].end()) {
        std::unordered_map<uint32_t, std::vector<SingleNodeItem>>  ts_item;
        std::vector<SingleNodeItem> sni_list;
        broadcast_task_map[task_id][msg_id] = sni_list;
    }
    std::vector<SingleNodeItem> sni_list;
    cubenet::SingleNodeItem sni;
    sni.nid_ = src_node;
    sni.owd_ = owd;
    broadcast_task_map[task_id][msg_id].push_back(sni);

     */
}

void TestP2pNodeStat::PrintStat() {
    if (send_count_.load() <= 0) {
        return;
    }

    std::stringstream ss;
    ss << "\nbegin ######################################" << std::endl;
    ss << "p2p_node.send_fail  = " << send_fail_ << std::endl;
    ss << "p2p_node.send_count = " << send_count_ << std::endl;
    ss << "p2p_node.recv_count = " << recv_count_ << std::endl;
    ss << "p2p_node.send_bytes = " << send_bytes_ << std::endl;
    ss << "p2p_node.recv_bytes = " << recv_bytes_ << std::endl;

    // calculate tps
    static uint32_t old_send_count = 0;
    static uint32_t old_recv_count = 0;
    static uint32_t old_send_bytes = 0;
    static uint32_t old_recv_bytes = 0;

    std::unique_lock<std::mutex> lock(mutex_);
    if (old_send_count > 0) {
        auto send_tps = (send_count_.load() - old_send_count) /
                        static_cast<float>(TEST_PRINT_STAT_INTERVAL / 1000.0);
        ss << "p2p_node.send_tps = " << send_tps << std::endl;
        send_tps_q_.push_back(send_tps);
        while (send_tps_q_.size() > 20) {
            send_tps_q_.pop_front();
        }
    }
    if (old_recv_count > 0) {
        auto recv_tps = (recv_count_.load() - old_recv_count) /
                        static_cast<float>(TEST_PRINT_STAT_INTERVAL / 1000.0);
        ss << "p2p_node.recv_tps = " << recv_tps << std::endl;
        recv_tps_q_.push_back(recv_tps);
        while (recv_tps_q_.size() > 20) {
            recv_tps_q_.pop_front();
        }
    }
    if (old_send_bytes > 0) {
        auto send_band = (send_bytes_.load() - old_send_bytes) / 1000.0 / 1000.0 /
                         static_cast<float>(TEST_PRINT_STAT_INTERVAL / 1000.0);  // MB/s
        ss << "p2p_node.send_band(MB/s) = " << send_band << std::endl;
        send_band_q_.push_back(send_band);
        while (send_band_q_.size() > 20) {
            send_band_q_.pop_front();
        }
    }
    if (old_recv_bytes > 0) {
        auto recv_band = (recv_bytes_.load() - old_recv_bytes) / 1000.0 / 1000.0 /
                         static_cast<float>(TEST_PRINT_STAT_INTERVAL / 1000.0);  // MB/s
        ss << "p2p_node.recv_band(MB/s) = " << recv_band << std::endl;
        recv_band_q_.push_back(recv_band);
        while (recv_band_q_.size() > 20) {
            recv_band_q_.pop_front();
        }
    }
    old_send_count = send_count_.load();
    old_recv_count = recv_count_.load();
    old_send_bytes = send_bytes_.load();
    old_recv_bytes = recv_bytes_.load();

    int size = owd_q_.size();
    uint32_t n = std::min(size, 5);
    for (int i = n - 1; i >= 0; --i) {
        auto& owd_item = owd_q_[size - 1 - i];
        ss << "time:" << owd_item.timestamp_ << " owd:" << owd_item.owd_ms_ << "  ";
    }
    ss << std::endl;

    size = drop_rate_q_.size();
    n = std::min(size, 5);
    for (int i = n - 1; i >= 0; --i) {
        auto& drop_rate_item = drop_rate_q_[size - 1 - i];
        ss << "time:" << drop_rate_item.belong_timestamp_ << " send:" << drop_rate_item.send_count_
           << " recv:" << drop_rate_item.recv_count_ << " drop_rate:" << drop_rate_item.drop_rate_
           << "  ";
    }
    ss << std::endl;

    size = broadcast_msg_list_.size();
    int begin = size - 10;
    begin = begin > 0 ? begin : 0;
    auto it = broadcast_msg_list_.begin();
    std::advance(it, begin);
    for (; it != broadcast_msg_list_.end(); ++it) {
        it->second.PrintStat();
    }

    ss << "end   ######################################\n" << std::endl;

    CUBE_LOG_DEBUG(ss.str());
}

// Query performance test related metrics: tps and bandwidth
void TestP2pNodeStat::QueryBench(bp::ptree& info) {
    std::unique_lock<std::mutex> lock(mutex_);

    info.put("send_fail", send_fail_.load());
    info.put("send_count", send_count_.load());
    info.put("send_bytes", send_bytes_.load());

    bp::ptree send_tps_root;
    for (const auto& item : send_tps_q_) {
        bp::ptree pitem;
        pitem.put("", item);
        send_tps_root.push_back(std::make_pair("", pitem));
    }
    info.put_child("send_tps", send_tps_root);

    bp::ptree send_band_root;
    for (const auto& item : send_band_q_) {
        bp::ptree pitem;
        pitem.put("", item);
        send_band_root.push_back(std::make_pair("", pitem));
    }
    info.put_child("send_band", send_band_root);

    info.put("recv_count", recv_count_.load());
    info.put("recv_bytes", recv_bytes_.load());

    bp::ptree recv_tps_root;
    for (const auto& item : recv_tps_q_) {
        bp::ptree pitem;
        pitem.put("", item);
        recv_tps_root.push_back(std::make_pair("", pitem));
    }
    info.put_child("recv_tps", recv_tps_root);

    bp::ptree recv_band_root;
    for (const auto& item : recv_band_q_) {
        bp::ptree pitem;
        pitem.put("", item);
        recv_band_root.push_back(std::make_pair("", pitem));
    }
    info.put_child("recv_band", recv_band_root);

    CUBE_LOG_INFO("TestP2pNodeStat querybench info ok");
    return;
}

// Calculate unicast arrival rate (conversely, packet loss rate)
void TestP2pNodeStat::QueryCoverageRate(bp::ptree& info) {
    std::unique_lock<std::mutex> lock(mutex_);

    bp::ptree coverage_rate_root;
    for (const auto& item : drop_rate_q_) {
        // %
        double coverage_rate = 100.0 - item.drop_rate_;
        bp::ptree pitem;
        pitem.put("timestamp", item.belong_timestamp_);
        pitem.put("send_count", item.send_count_);
        pitem.put("recv_count", item.recv_count_);
        pitem.put("coverage_rate", coverage_rate);
        coverage_rate_root.push_back(std::make_pair("", pitem));
    }
    info.put_child("coverage_rate", coverage_rate_root);

    CUBE_LOG_INFO("TestP2pNodeStat querycoveragerate info ok");
    return;
}

// Calculate unicast one-way delay owd
void TestP2pNodeStat::QueryCoverageLatency(bp::ptree& info) {
    std::unique_lock<std::mutex> lock(mutex_);

    bp::ptree coverage_latency_root;
    for (const auto& item : owd_q_) {
        bp::ptree pitem;
        pitem.put("timestamp", item.timestamp_);
        pitem.put("owd", item.owd_ms_);
        coverage_latency_root.push_back(std::make_pair("", pitem));
    }
    info.put_child("coverage_latency", coverage_latency_root);

    CUBE_LOG_INFO("TestP2pNodeStat querycoveragelatency info ok");
    return;
}

// Calculate broadcast coverage rate; coverage rate at 50ms/100ms/200ms
void TestP2pNodeStat::QueryBroadcastCoverageRate(bp::ptree& info) {
    std::unique_lock<std::mutex> lock(mutex_);

    bp::ptree coverage_rate_root;
    for (const auto& item : broadcast_msg_list_) {
        auto& broadcast_item = item.second;
        bp::ptree pitem;
        pitem.put("msg_id", broadcast_item.msg_id_);
        pitem.put("total_size", broadcast_item.total_size_);
        pitem.put("recv_size", broadcast_item.owd_list_.size());
        pitem.put("coverage_rate", broadcast_item.coverage_rate_);
        pitem.put("50ms_coverage_rate", broadcast_item.coverage_rate_a_);
        pitem.put("100ms_coverage_rate", broadcast_item.coverage_rate_b_);
        pitem.put("200ms_coverage_rate", broadcast_item.coverage_rate_c_);
        pitem.put("min_owd", broadcast_item.min_owd_);
        pitem.put("median_owd", broadcast_item.median_owd_);
        pitem.put("max_owd", broadcast_item.max_owd_);

        coverage_rate_root.push_back(std::make_pair("", pitem));
    }

    info.put_child("coverage_rate", coverage_rate_root);
    CUBE_LOG_INFO("TestP2pNodeStat querybroadcastcoveragerate info ok");
    return;
}

void TestP2pNodeStat::Reset() {
    send_fail_.store(0);
    send_count_.store(0);
    send_bytes_.store(0);
    send_tps_q_.clear();
    send_band_q_.clear();

    recv_count_.store(0);
    recv_bytes_.store(0);
    recv_tps_q_.clear();
    recv_band_q_.clear();

    owd_q_.clear();
    drop_rate_q_.clear();
    broadcast_msg_list_.clear();
}

// end class TestP2pNodeStat

// begin class CubePerformance

CubePerformance::CubePerformance(CmdCallback& callbacks, std::map<std::string, std::weak_ptr<P2pNetworkImpl>>& network_map): callbacks_(callbacks), network_map_(network_map) {}


bool CubePerformance::SendTestAdminMessage(std::string p2p_network, const std::string& dest_addr, const std::string& msg,
                                   uint32_t msg_type, const std::string& task_id, uint32_t xnetworkid, uint32_t msg_id, uint32_t owd) {
    CUBE_LOG_INFO("SendTestAdminMessage");
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        return false;
    }
    auto host_addr = p2p_net->global_host_->GetNid();
    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.xnetwork_id = xnetworkid;
    admin_message.p2p_network = p2p_network;
    admin_message.dest_node = dest_addr;
    admin_message.msg = msg;
    admin_message.msg_type = msg_type;

    bool req = true;
    uint64_t timestamp = 0;
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    admin_message.timestamp = timestamp;
    admin_message.msg_id = msg_id;
    admin_message.task_id = task_id;
    if (owd != (uint32_t)-1) {
        admin_message.owd = owd;
    }
    admin_message.is_broadcast = 0;

    size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
    auto ss_bytes = std::make_shared<bytes>();
    ss_bytes->resize(len);

    ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{ss_bytes->data(), ss_bytes->size()}};
    auto error = view.Pack(admin_message, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
        return false;
    }

    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = xnetworkid;
    bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};
    auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes,NetworkPriority::kLEVEL0, kCubePerformanceCmdMsg);
    if (req) {  // req
        /*
        auto task_p2p_stat_ = p2p_stat_->msg_num_map.find(task_id);

        if (task_p2p_stat_ == p2p_stat_->msg_num_map.end()) {
            SingleTaskStaticsItem ts_item;
            p2p_stat_->msg_num_map[task_id] = ts_item;
        }
         */

        // std::unique_lock<std::mutex> lock(mutex_);
        /*
        auto msg_recv_map_ = p2p_stat_->msg_recv_map.find(task_id);
        if (msg_recv_map_ == p2p_stat_->msg_recv_map.end()) {

            std::unordered_map<uint32_t, uint32_t> msg_recv_item;
            p2p_stat_->msg_recv_map[task_id] = msg_recv_item;
        }

         */

        if (!status) {
            CUBE_LOG_DEBUG("SEND ERROR");
            // task_p2p_stat_->second.send_fail_ += 1;
            // p2p_stat_->msg_num_map[task_id].send_fail_ += 1;
        } else {
            CUBE_LOG_DEBUG("SEND SUCCESS");
            // task_p2p_stat_->second.send_count_ += 1;
            // p2p_stat_->msg_num_map[task_id].send_count_ += 1;
            // auto task_item = task_msg_map_.find(task_id);
            /*
            SingleNodeItem sni_item;
            sni_item.src_nid_ = HexEncode(host_addr);
            sni_item.target_nid_ = HexEncode(dest_addr);
            sni_item.is_reachable_ = 0;
            task_msg_map_[task_id].msg_list[msg_id] = sni_item;

             */

        }

    }

    return status;
}

bool CubePerformance::BroadcastAdminTestMessage(std::string p2p_network, const std::string& msg, uint32_t msg_type, const std::string& task_id, uint32_t msg_id, uint32_t xnetwork_id) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        return false;
    }

    auto host_addr = p2p_net->global_host_->GetNid();
    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = std::string("");
    admin_message.msg = msg;
    admin_message.xnetwork_id = xnetwork_id;
    admin_message.p2p_network = p2p_network;
    admin_message.msg_type = msg_type;
    // add timestamp to last 8 bytes
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    admin_message.timestamp = timestamp;
    admin_message.is_broadcast = 1;
    admin_message.msg_id = msg_id;
    admin_message.task_id = task_id;
    size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
    auto ss_bytes = std::make_shared<bytes>();
    ss_bytes->resize(len);

    ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{ss_bytes->data(), ss_bytes->size()}};
    auto error = view.Pack(admin_message, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
        return false;
    }
    KadKeyPrefix kad_prefix;
    kad_prefix.xnetwork_id_ = xnetwork_id;

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        return false;
    }
    // including self
    // auto total_nodes_size = root_rt->GetAllNetNodeSize();

    // p2p_stat_->AddBroadcastStat(msg_id, total_nodes_size);

    std::vector<bytes> address_list;
    auto status = p2p_net->BroadcastMessage(kad_prefix, ss_bytes, NetworkPriority::kLEVEL0, address_list, kCubePerformanceCmdMsg);
    if (status) {
        // std::cout << "broadcast msg:" << msg_id << " ok" << std::endl;
        CUBE_LOG_INFO("broadcast msg:%u ok", msg_id);
        /*
        auto all_nodes = root_rt->GetAllNetNode();

        // auto task_item = task_msg_map_.find(task_id);
        for (const auto& node : all_nodes) {
            if (HexEncode(node->GetNid()) == HexEncode(host_addr)){
                continue;
            }
            SingleNodeItem sni_item;
            sni_item.src_nid_ = HexEncode(host_addr);
            sni_item.target_nid_ = node->GetHexNid();
            sni_item.is_reachable_ = 0;
            task_msg_map_[task_id].msg_list[msg_id] = sni_item;
        }

         */
    }
    return status;
}


void CubePerformance::HandleCmdTestMessage(const KadKeyPrefix& kadkey_prefix, const bytes& src_nid,
                                   std::shared_ptr<bytes> raw_data) {
    types::AdminMessage admin_message;

    ssz::SSZObjectView<types::AdminMessage>(ssz::Buffer{raw_data->data(), raw_data->size()})
        .Unpack(admin_message, 0);

    uint32_t msg_type = admin_message.msg_type;

    switch (TestMessageType(msg_type)) {
        case TestMessageType::kTestMsgReq: {
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string task_id = admin_message.task_id.Acquire<std::string>();
            std::string p2p_network = admin_message.p2p_network.Acquire<std::string>();

            uint32_t msg_id = admin_message.msg_id;
            uint64_t timestamp = admin_message.timestamp;
            uint64_t xnetwork_id = admin_message.xnetwork_id;
            std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            auto ms_owd = ms_now - timestamp;
            CUBE_LOG_DEBUG("send_time: %u, end_time: %u ,ms_owd: %u", timestamp, ms_now, ms_owd);
            CETINA_GAUGE_SET(K_CUBENET_UNICAST_OWN, ms_owd);
            CETINA_GAUGE_SET(K_CUBENET_UNICAST_MSG_RATE, 1);

            // exchange src and dest, now src is dest
            auto status = SendTestAdminMessage(p2p_network, src, msg, TestMessageType::kTestMsgRes, task_id, xnetwork_id, msg_id, ms_owd);
            if(!status){
                CUBE_LOG_WARN("send msg error: xnetwork_id: %d,  msg_id: %d, task_id: %s, src: %s", xnetwork_id, msg_id, task_id.c_str(), HexEncode(src).c_str());
            }else{
                CUBE_LOG_DEBUG("send msg ok: xnetwork_id: %d, msg_id: %d, task_id: %s, src: %s", xnetwork_id, msg_id, task_id.c_str(), HexEncode(src).c_str());
            }
            break;
        }

        case TestMessageType::kTestMsgRes: {
            std::string task_id = admin_message.task_id.Acquire<std::string>();
            std::string src_node = admin_message.src_node.Acquire<std::string>();
            uint32_t msg_id = admin_message.msg_id;

            int len = raw_data->size();
            std::vector<uint8_t> buf(len);
            ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{buf.data(), buf.size()}};
            auto error = view.Pack(admin_message, 0);
            if (error != ssz::SSZError::OK) {
                CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
                break;
            }
            auto ss_bytes = std::make_shared<bytes>(buf);
            std::unique_lock<std::mutex> lock(msg_map_mutex_);
            std::ostringstream msg_key;
            msg_key  << task_id  << "_" << msg_id << "_" << HexEncode(src_node);

            auto msg_key_str = msg_key.str();
            CUBE_LOG_DEBUG("msg_key_str: %s", msg_key_str.c_str());
            auto msg_item = msg_map_.find(msg_key_str);
            if (msg_item != msg_map_.end()) {
                msg_map_[msg_key_str].send_end_time_ = admin_message.timestamp;
                nlohmann::json  j;
                j["task_id"]  = msg_map_[msg_key_str].task_id_;
                j["msg_type"]  = msg_map_[msg_key_str].msg_type_;
                j["xnetworkid"]  = msg_map_[msg_key_str].xnetworkid_;
                j["msg_id"]  = msg_map_[msg_key_str].msg_id_;
                j["send_start_time"]  = msg_map_[msg_key_str].send_start_time_;
                j["send_end_time"]  = msg_map_[msg_key_str].send_end_time_;
                j["src_node"]  = msg_map_[msg_key_str].src_node_;
                j["target_node"]  = msg_map_[msg_key_str].target_node_;
                j["src_node_ip"]  = msg_map_[msg_key_str].src_node_ip_;
                j["target_node_ip"]  = msg_map_[msg_key_str].target_node_ip_;
                CUBE_LOG_DEBUG("JSON format MsgItem: %s-%s", j.dump().c_str(), msg_key_str.c_str());
            }else{
                CUBE_LOG_WARN("msg_key: %s",  msg_key_str.c_str());
            }

            break;
        }

        case TestMessageType::kTestBroadcastMsgReq: {
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string task_id(admin_message.task_id.Data(), admin_message.task_id.Size());
            std::string p2p_network(admin_message.p2p_network.Data(), admin_message.p2p_network.Size());
            uint32_t msg_id = admin_message.msg_id;
            uint64_t xnetwork_id = admin_message.xnetwork_id;
            uint64_t send_timestamp = admin_message.timestamp;
            std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            auto ms_owd = ms_now - send_timestamp;
            CUBE_LOG_DEBUG("send_time: %u, end_time: %u, ms_owd: %u", send_timestamp, ms_now, ms_owd);
            CETINA_GAUGE_SET(K_CUBENET_BROADCAST_SINGLE_OWN, ms_owd);
            CETINA_GAUGE_SET(K_CUBENET_BROADCAST_SINGLE_MSG_RATE, 1);

            // recv broadcast message, but echo back using unicast
            SendTestAdminMessage(p2p_network, src, msg, TestMessageType::kTestBroadcastMsgRes,task_id,xnetwork_id,msg_id, ms_owd);
            break;
        }

        case TestMessageType::kTestBroadcastMsgRes: {
            // uint32_t ms_owd = admin_message.owd;
            uint32_t msg_id = admin_message.msg_id;
            // uint64_t xnetwork_id = admin_message.xnetwork_id;
            std::string task_id(admin_message.task_id.Data(), admin_message.task_id.Size());
            std::string src_node(admin_message.src_node.Data(), admin_message.src_node.Size());
            // uint64_t timestamp = admin_message.timestamp;
            std::stringstream ss;
            for (unsigned char c : src_node) {
                ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(c);
            }
            std::string hex_representation = ss.str();

            std::ostringstream msg_key;
            msg_key  << task_id  << "_" << msg_id << "_" << HexEncode(src_node);
            auto msg_key_str = msg_key.str();
            std::unique_lock<std::mutex> lock(msg_map_mutex_);
            msg_map_[msg_key_str].send_end_time_ = admin_message.timestamp;
            nlohmann::json  j;
            j["task_id"]  = msg_map_[msg_key_str].task_id_;
            j["msg_type"]  = msg_map_[msg_key_str].msg_type_;
            j["msg_id"]  = msg_map_[msg_key_str].msg_id_;
            j["send_start_time"]  = msg_map_[msg_key_str].send_start_time_;
            j["send_end_time"]  = msg_map_[msg_key_str].send_end_time_;
            j["src_node"]  = msg_map_[msg_key_str].src_node_;
            j["target_node"]  = msg_map_[msg_key_str].target_node_;
            j["src_node_ip"]  = msg_map_[msg_key_str].src_node_ip_;
            j["target_node_ip"]  = msg_map_[msg_key_str].target_node_ip_;
            CUBE_LOG_DEBUG("JSON format MsgItem: %s-%s", j.dump().c_str(), msg_key_str.c_str());
            break;
        }

        default: {
            CUBE_LOG_WARN("HandleTestMessage invalid message type:%u", msg_type);
            break;
        }
    }
}

bool CubePerformance::Initialize() {
    auto handle_message_callback = [this](const KadKeyPrefix& kadkey_prefix, const bytes& src_nid,
                                          std::shared_ptr<bytes> raw_data) {
        HandleCmdTestMessage(kadkey_prefix, src_nid, raw_data);
    };
    callbacks_[kCubePerformanceCmdMsg] = handle_message_callback;
    p2p_stat_ = std::make_shared<TestP2pNodeStat>();

    auto send_msg = [this](){
        SetCurrentThreadName("cube_send_res");
        CUBE_LOG_DEBUG("send msg result after start...");
        send_msg_result();
        CUBE_LOG_DEBUG("send msg result after end...");
    };

    auto th = std::thread(send_msg);
    th.detach();
    CUBE_LOG_DEBUG("send msg result thread is running.");
    /*
    auto consume_msg = [this](){
        push_msg_metric();
    };
    auto consume_msg_th = std::thread(consume_msg);
    consume_msg_th.detach();
    CUBE_LOG_DEBUG("consume msg thread is running.");

     */



    return true;
}

void CubePerformance::OnTimerTestPrintStat() {
    p2p_stat_->PrintStat();

}

bool CubePerformance::AckMessage(std::string task_id, std::string msg_type, std::string target_node, std::string src_node, uint32_t msg_start,
                                                           uint32_t msg_end, uint32_t msg_num, std::string src_node_ip, std::string target_node_ip, uint32_t xnetworkid, uint16_t send_sleep_ms, uint32_t data_size){
    CUBE_LOG_DEBUG("Start ACK Message: msg_type[%s], target_node[%s], msg_start[%u], msg_end[%u], data_size[%u]", msg_type.c_str(), target_node.c_str(),msg_start,msg_end,data_size);
    cubenet::TaskItem ts_item;
    ts_item.task_id_ = task_id;
    ts_item.xnetworkid_ = xnetworkid;
    ts_item.msg_type_ = msg_type;
    ts_item.src_node_ = src_node;
    ts_item.src_node_ip_ = src_node_ip;
    ts_item.target_node_ = target_node;
    ts_item.target_node_ip_ = target_node_ip;
    ts_item.msg_start_ = msg_start;
    ts_item.msg_end_ = msg_end;
    ts_item.data_size_ = data_size;
    ts_item.msg_num_ = msg_num;
    ts_item.send_sleep_ms_ = send_sleep_ms;
    tasks_map_[task_id] = ts_item;
    CUBE_LOG_DEBUG("ACK Message: msg_type[%s], target_node[%s], msg_start[%u], msg_end[%u], data_size[%u], send_sleep_ms[%u] insert map", msg_type.c_str(), target_node.c_str(),msg_start,msg_end,data_size, send_sleep_ms);
    return true;
}

bool CubePerformance::sendPostRequest(const std::string& host, std::string port, const std::string& target, std::string json_data) {
    try {
        CUBE_LOG_DEBUG("sendPostRequest.....");
        int version = 11;
        CUBE_LOG_DEBUG("json_data: %s", json_data);
        net::io_context ioc;
        tcp::resolver resolver(ioc);
        auto const results = resolver.resolve(host, port);
        tcp::socket socket(ioc);
        net::connect(socket, results.begin(), results.end());
        http::request<http::string_body> req{http::verb::post, target, version};
        req.set(http::field::host, host);
        req.set(http::field::user_agent, BOOST_BEAST_VERSION_STRING);
        req.set(http::field::content_type, "application/json");
        req.body() = json_data;
        req.prepare_payload();
        http::write(socket, req);
        beast::flat_buffer buffer;
        http::response<http::string_body> res;
        http::read(socket, buffer, res);
        CUBE_LOG_DEBUG("Response body: %s", res.body().c_str());

        if (res.body().find(std::string("200")) != std::string::npos){
            CUBE_LOG_DEBUG("200 IN Response.");
        }else{
            CUBE_LOG_DEBUG("200 NOT IN Response.");
            return false;
        }

        beast::error_code ec;
        socket.shutdown(tcp::socket::shutdown_both, ec);
        if (ec && ec != beast::errc::not_connected) {
            throw beast::system_error{ec};
        }
        return true;
    } catch (std::exception const& e) {
        CUBE_LOG_WARN("Error: %s", e.what());
        return false;
    }
}

void CubePerformance::push_msg_metric() {
    while (true){
        CUBE_LOG_DEBUG("start push msg metric...");
        for (const auto& pair : task_msg_map_) {
            auto task_id = pair.first;
            auto msg_metric_item = pair.second;
            std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
            std::chrono::minutes five_minutes(5);
            auto future_time = now - five_minutes;
            auto future_duration = future_time.time_since_epoch();
            auto future_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(future_duration).count();
            uint64_t future_timestamp_as_uint64 = static_cast<uint64_t>(future_timestamp);
            if(future_timestamp_as_uint64 > msg_metric_item.task_create_time_){
                CUBE_LOG_DEBUG("task_id: %s, future_timestamp: %d, task_create_time_: %d", task_id.c_str(), future_timestamp_as_uint64, msg_metric_item.task_create_time_);
                if(msg_metric_item.msg_type_ == "1"){
                    for (const auto& msg_item : msg_metric_item.msg_list_) {
                        auto label = std::make_pair("msg_info", task_id+std::to_string(msg_item.first)+msg_item.second.target_nid_);
                        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_UNICAST_OWN, msg_item.second.owd_, label);
                        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_UNICAST_MSG_RATE, msg_item.second.is_reachable_, label);

                    }
                }else if(msg_metric_item.msg_type_ == "2"){
                    for (const auto& msg_item : msg_metric_item.msg_list_) {
                        auto label = std::make_pair("msg_info", task_id+std::to_string(msg_item.first)+msg_item.second.target_nid_);
                        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_BROADCAST_OWN, msg_item.second.owd_, label);
                        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_BROADCAST_MSG_RATE, msg_item.second.is_reachable_, label);
                    }
                }
                {
                std::unique_lock<std::mutex> lock(mutex_);
                task_msg_map_.erase(task_id);
                }
            }

        }
        CUBE_LOG_DEBUG("push msg metric after 10s...");
        std::this_thread::sleep_for(std::chrono::seconds(10));
    }

}


void CubePerformance::send_msg_result() {
    while (true){
        CUBE_LOG_DEBUG("send msg result after start...");
        CETINA_GAUGE_SET(K_CUBENET_MSG_SIZE, msg_map_.size());
        //std::unique_lock<std::shared_mutex> msg_lock(MsgMapMtx);
        auto it = msg_map_.begin();
        {
        std::unique_lock<std::mutex> lock(msg_map_mutex_);
        while (it != msg_map_.end()) {
            CUBE_LOG_DEBUG("enter msg_map_...");
            std::vector<MsgItem> msg_list;
            // send batch msg result to task center
            for (size_t i = 0; i < 100 && it != msg_map_.end(); ++i, ++it) {
                std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
                auto item = it->second;
                std::chrono::minutes five_minutes(3);
                auto future_time = now - five_minutes;
                auto future_duration = future_time.time_since_epoch();
                auto future_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(future_duration).count();
                uint64_t future_timestamp_as_uint64 = static_cast<uint64_t>(future_timestamp);
                std::ostringstream msg_key;
                msg_key  << item.task_id_  << "_" << item.msg_id_ << "_" << item.target_node_;
                auto msg_key_str = msg_key.str();
                auto msg_key_item = std::find(clear_msg_.begin(), clear_msg_.end(), msg_key_str);
                if (msg_key_item == clear_msg_.end()) {
                    if (item.send_end_time_ != 0) {
                        msg_list.push_back(item);
                    }else if(future_timestamp_as_uint64 > item.send_start_time_){
                        CUBE_LOG_DEBUG("future_timestamp: %d, send_start_time_: %d", future_timestamp_as_uint64, item.send_start_time_);
                        msg_list.push_back(item);
                    }
                }

            }

            const char* TASK_CENTER_SERVER_IP = "TASK_CENTER_SERVER_IP";
            const char* TASK_CENTER_SERVER_PORT = "TASK_CENTER_SERVER_PORT";
            const char* TASK_CENTER_SERVER_CALLBACK_PATH = "TASK_CENTER_SERVER_CALLBACK_PATH";
            const char* TASK_CENTER_SERVER_IP_VALUE = std::getenv(TASK_CENTER_SERVER_IP);
            const char* TASK_CENTER_SERVER_PORT_VALUE = std::getenv(TASK_CENTER_SERVER_PORT);
            const char* TASK_CENTER_SERVER_CALLBACK_PATH_VALUE = std::getenv(TASK_CENTER_SERVER_CALLBACK_PATH);
            auto is_env_set = TASK_CENTER_SERVER_IP_VALUE == nullptr || TASK_CENTER_SERVER_PORT_VALUE == nullptr || TASK_CENTER_SERVER_CALLBACK_PATH_VALUE == nullptr;
            if (is_env_set){
                CUBE_LOG_WARN("please set env ip port target for task callback.");
            }
            nlohmann::json json_array = nlohmann::json::array();
            for (const auto& msg : msg_list) {
                std::ostringstream msg_key;
                msg_key  << msg.task_id_  << "_" << msg.msg_id_ << "_" << msg.target_node_;
                auto msg_key_str = msg_key.str();
                nlohmann::json  j;
                j["task_id"]  = msg_map_[msg_key_str].task_id_;
                j["msg_type"]  = msg_map_[msg_key_str].msg_type_;
                j["msg_id"]  = msg_map_[msg_key_str].msg_id_;
                j["send_start_time"]  = msg_map_[msg_key_str].send_start_time_;
                j["send_end_time"]  = msg_map_[msg_key_str].send_end_time_;
                j["src_node"]  = msg_map_[msg_key_str].src_node_;
                j["target_node"]  = msg_map_[msg_key_str].target_node_;
                j["src_node_ip"]  = msg_map_[msg_key_str].src_node_ip_;
                j["target_node_ip"]  = msg_map_[msg_key_str].target_node_ip_;
                json_array.push_back(j);
            }

            if (!json_array.empty()) {
                std::string json_data = json_array.dump();
                CUBE_LOG_DEBUG("json_data: %s", json_data.c_str());
                auto status = true;
                if(!is_env_set){
                    std::string host(TASK_CENTER_SERVER_IP_VALUE);
                    std::string port(TASK_CENTER_SERVER_PORT_VALUE);
                    std::string target(TASK_CENTER_SERVER_CALLBACK_PATH_VALUE);
                    status = sendPostRequest(host, port, target, json_data);
                }

                CUBE_LOG_DEBUG("status: %s", status);
                if (status){
                    for (const auto& msg : msg_list) {
                        std::ostringstream msg_key;
                        msg_key  << msg.task_id_  << "_" << msg.msg_id_ << "_" << msg.target_node_;
                        auto msg_key_str = msg_key.str();
                        //clear_msg_.push_back(msg_key_str);
                        CUBE_LOG_DEBUG("delete msg: %s", msg_key_str.c_str());
                        msg_map_.erase(msg_key_str);
                    }
                }else{
                    CUBE_LOG_DEBUG("delete msg");
                }
            } else {
                CUBE_LOG_WARN("msg_item not found in json_array");
            }
        }
        }
        CUBE_LOG_DEBUG("send msg result after 10s...");
        std::this_thread::sleep_for(std::chrono::seconds(10));
    }

}


bool CubePerformance::StartTask(std::string p2p_network, bp::ptree& task_list) {
    CUBE_LOG_DEBUG("StartTask...");
    bench_th_.clear();
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        return false;
    }
    cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        CUBE_LOG_ERROR("get root_rt failed!");
        return false;
    }
    auto total_nodes = root_rt->GetNeighborSize();
    auto neighbors = root_rt->GetAllNeighbor();
    uint32_t th_num = 0;
    for (const auto& pair : tasks_map_) {
        CUBE_LOG_DEBUG("Key: %s", pair.first.c_str());
    }

    // Extract lambda functions outside the loop
    auto unicast_th_call = [this, p2p_net, neighbors, p2p_network](const TaskItem& task_info, const std::string& task_id, uint32_t thread_index) {
        SetCurrentThreadName(("cube_perf_uni_" + std::to_string(thread_index)).c_str());
        CUBE_LOG_DEBUG("unicast coverage and latency test will begin...");
        auto target_node = task_info.target_node_;
        auto send_sleep_ms = task_info.send_sleep_ms_;
        auto msg_start = task_info.msg_start_;
        auto msg_end = task_info.msg_end_;
        auto data_size = task_info.data_size_;
        uint32_t msg_type = kTestMsgReq;
        std::string msg = RandomString(data_size);
        CUBE_LOG_DEBUG("begin unicast coverage and latency test to dest:%s", target_node.c_str());
        for (uint32_t msg_id = msg_start; msg_id <= msg_end; ++msg_id) {
            std::string dest_addr;
            if (target_node == "auto") {
                dest_addr = neighbors[RandomUint32() % neighbors.size()]->GetNid();
            } else {
                dest_addr = HexDecode(target_node);
            }
            std::ostringstream msg_key;
            msg_key  << task_id  << "_" << msg_id << "_" << target_node;

            auto msg_key_str = msg_key.str();
            CUBE_LOG_DEBUG("msg_key_str:%s", msg_key_str.c_str());
            MsgItem  item;
            item.task_id_ = task_id;
            item.msg_id_ = msg_id;
            item.msg_type_ = task_info.msg_type_;
            std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            item.send_start_time_ = timestamp;
            item.send_end_time_ = 0;
            item.xnetworkid_ = task_info.xnetworkid_;
            item.src_node_ = task_info.src_node_;
            item.target_node_ = task_info.target_node_;
            item.src_node_ip_ = task_info.src_node_ip_;
            item.target_node_ip_ = task_info.target_node_ip_;
            {
            std::unique_lock<std::mutex> lock(mutex_);
            msg_map_[msg_key_str] = item;
            }

            nlohmann::json  j;
            j["task_id"]  = item.task_id_;
            j["xnetworkid"]  = item.xnetworkid_;
            j["msg_type"]  = item.msg_type_;
            j["msg_id"]  = item.msg_id_;
            j["send_start_time"]  = item.send_start_time_;
            j["send_end_time"]  = item.send_end_time_;
            j["src_node"]  = item.src_node_;
            j["target_node"]  = item.target_node_;
            j["src_node_ip"]  = item.src_node_ip_;
            j["target_node_ip"]  = item.target_node_ip_;
            CUBE_LOG_DEBUG("JSON format MsgItem: %s", j.dump().c_str());
            auto status = SendTestAdminMessage(p2p_network, dest_addr, msg, msg_type, task_id, task_info.xnetworkid_, msg_id);
            if (!status) {
                CUBE_LOG_WARN("unicast coverage and latency test send failed");
            }
            CUBE_LOG_DEBUG("SEND SUCCESS");
            if (send_sleep_ms != 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(send_sleep_ms));
            }
        }
    };

    auto broadcast_th_call = [this, p2p_net, neighbors, total_nodes, p2p_network](const TaskItem& task_info, const std::string& task_id, uint32_t thread_index) {
        SetCurrentThreadName(("cube_bcast_" + std::to_string(thread_index)).c_str());
        CUBE_LOG_DEBUG("broadcast coverage and latency test will begin...");
        auto target_node = task_info.target_node_;
        auto msg_start = task_info.msg_start_;
        auto msg_end = task_info.msg_end_;
        auto data_size = task_info.data_size_;
        auto send_sleep_ms = task_info.send_sleep_ms_;
        uint32_t msg_type = kTestBroadcastMsgReq;
        std::string msg = RandomString(data_size);
        CUBE_LOG_DEBUG("begin unicast coverage and latency test to dest:%s", target_node.c_str());

        for (uint32_t msg_id = msg_start; msg_id <= msg_end; ++msg_id) {
            auto status = BroadcastAdminTestMessage(p2p_network, msg, msg_type, task_id, msg_id, task_info.xnetworkid_);
            if (!status) {
                CUBE_LOG_WARN("unicast coverage and latency test send failed");
            }
            {
            for (const auto& neighbor : neighbors) {
                std::ostringstream msg_key;
                msg_key  << task_id  << "_" << msg_id << "_" << neighbor->GetHexNid();
                auto msg_key_str = msg_key.str();
                CUBE_LOG_DEBUG("msg_key_str: %s", msg_key_str.c_str());
                MsgItem  item;
                item.task_id_ = task_id;
                item.msg_id_ = msg_id;
                item.msg_type_ = task_info.msg_type_;
                std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
                auto duration = now.time_since_epoch();
                auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
                item.send_start_time_ = timestamp;
                item.send_end_time_ = 0;
                item.src_node_ = task_info.src_node_;
                item.target_node_ = neighbor->GetHexNid();
                item.src_node_ip_ = task_info.src_node_ip_;
                item.target_node_ip_ = task_info.target_node_ip_;
                {
                std::unique_lock<std::mutex> lock(mutex_);
                msg_map_[msg_key_str] = item;
                }
                nlohmann::json  j;
                j["task_id"]  = msg_map_[msg_key_str].task_id_;
                j["msg_type"]  = msg_map_[msg_key_str].msg_type_;
                j["msg_id"]  = msg_map_[msg_key_str].msg_id_;
                j["send_start_time"]  = msg_map_[msg_key_str].send_start_time_;
                j["send_end_time"]  = msg_map_[msg_key_str].send_end_time_;
                j["src_node"]  = msg_map_[msg_key_str].src_node_;
                j["target_node"]  = neighbor->GetHexNid();
                j["src_node_ip"]  = msg_map_[msg_key_str].src_node_ip_;
                j["target_node_ip"]  = std::string("");
                CUBE_LOG_DEBUG("JSON format MsgItem: %s", j.dump().c_str());
            }
            }

            CUBE_LOG_DEBUG("SEND SUCCESS");
            if (send_sleep_ms != 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(send_sleep_ms));
            }
        }
    };

    for (auto& item : task_list) {
        std::string task_id = item.second.get<std::string>("task_id", "");
        CUBE_LOG_DEBUG("task_id:%s", task_id.c_str());
        auto task_info_it = tasks_map_.find(task_id);
        if (task_info_it != tasks_map_.end()) {
            const auto& task_info = task_info_it->second;

            if (task_info.msg_type_ == "1") {
                th_num = th_num + 1;
                auto th = std::thread(unicast_th_call, task_info, task_id, th_num - 1);
                bench_th_.push_back(std::move(th));
            } else if(task_info.msg_type_ == "2"){
                th_num = th_num + 1;
                auto th = std::thread(broadcast_th_call, task_info, task_id, th_num - 1);
                bench_th_.push_back(std::move(th));
            } else{
                CUBE_LOG_WARN("ERROR msg_type[%u]", task_info.msg_type_);
            }

        }
    }
    for (uint32_t i = 0; i < th_num; ++i) {
        bench_th_[i].detach();
    }
    return true;

}

void CubePerformance::OnTimerTestTerminateTestCase(CaseModeEnum case_mode) {
    stop_.store(true);
    // reset test mode: Invalid
    test_mode_ = TestModeEnum::Invalid;
    /*if (case_mode != CaseModeEnum::InvalidMode){
        if (case_mode == CaseModeEnum::MixMode){
            WriteDataToFileAfterCase(CaseModeEnum::UnicastMode);
            WriteDataToFileAfterCase(CaseModeEnum::BroadcastMode);
        }
        WriteDataToFileAfterCase(case_mode);
    }*/
    CUBE_LOG_DEBUG("cube command ontimer terminate testcase");
}

bool CubePerformance::Startup() {
    OnTimerTestPrintStat();
    return true;
}

bool CubePerformance::Shutdown() {
    stop_.store(true);
    return true;
}



bool CubePerformance::RunCommand(const bp::ptree& req, bp::ptree& res) {
    try {
        const auto& op_request_root = req.get_child_optional("request");
        if (!op_request_root) {
            return false;
        }
        const auto& request_root = op_request_root.get();
        auto op_cmd = request_root.get_optional<std::string>("command");
        if (!op_cmd) {
            return false;
        }
        std::string cmd = op_cmd.get();
        std::transform(cmd.begin(), cmd.end(), cmd.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        const auto& op_args_root = request_root.get_child_optional("args");
        if (!op_args_root) {
            return false;
        }
        const auto& args_root = op_args_root.get();

        auto p2p_network = args_root.get<std::string>("p2p_network");
        if (p2p_network.empty()){
            CUBE_LOG_WARN("p2p_network must in args");
            return false;
        }

        if (network_map_.find(p2p_network) == network_map_.end()){
            CUBE_LOG_WARN("p2p_network[%s] not in network_map_", p2p_network.c_str());
            return false;
        }

        if (cmd == "ackmessage") {
            CUBE_LOG_INFO("cube command will run cmd:ackmessage");
            auto task_list = args_root.get_child("task_list");
            bool status = false;

            for (auto& item : task_list) {
                const auto& task = item.second;
                auto xnetworkid = task.get<uint32_t>("xnetworkid");
                auto task_id = task.get<std::string>("task_id");
                auto msg_type = task.get<std::string>("msg_type");
                auto src_node = task.get<std::string>("src_node");
                auto src_node_ip = task.get<std::string>("src_node_ip");
                auto target_node = task.get<std::string>("target_node");
                auto target_node_ip = task.get<std::string>("target_node_ip");
                auto msg_start = task.get<uint32_t>("msg_start");
                auto msg_end = task.get<uint32_t>("msg_end");
                auto msg_num = task.get<uint32_t>("msg_num");
                auto data_size = task.get<uint32_t>("data_size");
                auto send_sleep_ms = task.get<uint16_t>("send_sleep_ms");
                status = AckMessage(task_id, msg_type, target_node, src_node, msg_start, msg_end, msg_num, src_node_ip, target_node_ip, xnetworkid, send_sleep_ms,  data_size);
            }

            bp::ptree response_root;
            if (!status) {
                response_root.put("status", "error");
                response_root.put("info", "run command failed, please check");
            } else {
                response_root.put("status", "ok");
                response_root.put("info", "command triggered, please query result later");
            }
            res.put_child("response", response_root);
            return true;
        } else if (cmd == "starttask") {
            CUBE_LOG_INFO("cube command will run cmd:starttask");
            auto task_list = args_root.get_child("task_list");
            auto status = StartTask(p2p_network, task_list);
            bp::ptree response_root;
            if (!status) {
                response_root.put("status", "error");
                response_root.put("info", "run command failed, please check");
            } else {
                response_root.put("status", "ok");
                response_root.put("info", "command triggered, please query result later");
            }
            res.put_child("response", response_root);
            return true;
        }



    } catch (std::exception& error) {
        CUBE_LOG_WARN("cube command failed, catch exception:%s", error.what());
        return false;
    }

    return false;
}

}  // namespace cubenet

