// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/admin/cube_command.h"

#include <algorithm>
#include <thread>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "include/cubenet/routing/neighbor_table_manager.h"
#include "include/cubenet/utils/compressor.h"
#include "include/cubenet/utils/utils.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

// begin class P2pNodeStat

// Statistics for packet loss rate within a specific time interval
void P2pNodeStat::UpdateDropRateQueue(const uint64_t& timestamp, bool send) {
    std::unique_lock<std::mutex> lock(mutex_);
    // Use 30s as one cycle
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
}

// Record owd value corresponding to a timestamp, forming a time list to calculate owd average within a time interval
void P2pNodeStat::UpdateOwdQueue(const uint64_t& timestamp, const uint64_t& owd_ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    cubenet::OwdItem owd_item{timestamp, owd_ms};
    owd_q_.push_back(owd_item);
    while (owd_q_.size() > keep_max_) {
        owd_q_.pop_front();
    }
}

void P2pNodeStat::AddBroadcastStat(uint32_t msg_id, uint32_t now_total_nodes) {
    std::unique_lock<std::mutex> lock(mutex_);
    cubenet::BroadcastItem bc_item;
    bc_item.msg_id_ = msg_id;
    bc_item.total_size_ = now_total_nodes;

    broadcast_msg_list_[msg_id] = bc_item;
}

void P2pNodeStat::UpdateBroadcastStat(uint32_t msg_id, uint32_t owd) {
    std::unique_lock<std::mutex> lock(mutex_);
    auto ifind = broadcast_msg_list_.find(msg_id);
    if (ifind == broadcast_msg_list_.end()) {
        std::cout << "UpdateBroadcastStat failed, not found msg_id:" << msg_id << std::endl;
        return;
    }
    ifind->second.Update(owd);
}

void P2pNodeStat::PrintStat() {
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
        auto send_tps = (send_count_.load() - old_send_count) / static_cast<float>(PRINT_STAT_INTERVAL / 1000.0);
        ss << "p2p_node.send_tps = " << send_tps << std::endl;
        send_tps_q_.push_back(send_tps);
        while (send_tps_q_.size() > 20) {
            send_tps_q_.pop_front();
        }
    }
    if (old_recv_count > 0) {
        auto recv_tps = (recv_count_.load() - old_recv_count) / static_cast<float>(PRINT_STAT_INTERVAL / 1000.0);
        ss << "p2p_node.recv_tps = " << recv_tps << std::endl;
        recv_tps_q_.push_back(recv_tps);
        while (recv_tps_q_.size() > 20) {
            recv_tps_q_.pop_front();
        }
    }
    if (old_send_bytes > 0) {
        auto send_band = (send_bytes_.load() - old_send_bytes) / 1000.0 / 1000.0
                         / static_cast<float>(PRINT_STAT_INTERVAL / 1000.0);  // MB/s
        ss << "p2p_node.send_band(MB/s) = " << send_band << std::endl;
        send_band_q_.push_back(send_band);
        while (send_band_q_.size() > 20) {
            send_band_q_.pop_front();
        }
    }
    if (old_recv_bytes > 0) {
        auto recv_band = (recv_bytes_.load() - old_recv_bytes) / 1000.0 / 1000.0
                         / static_cast<float>(PRINT_STAT_INTERVAL / 1000.0);  // MB/s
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
           << " recv:" << drop_rate_item.recv_count_ << " drop_rate:" << drop_rate_item.drop_rate_ << "  ";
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

    CUBE_LOG_INFO(ss.str());
}

// Query load test related indicators: tps and bandwidth
void P2pNodeStat::QueryBench(bp::ptree& info) {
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

    CUBE_LOG_INFO("P2pNodeStat querybench info ok");
    return;
}

// Track unicast arrival rate (otherwise it's packet loss rate)
void P2pNodeStat::QueryCoverageRate(bp::ptree& info) {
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

    CUBE_LOG_INFO("P2pNodeStat querycoveragerate info ok");
    return;
}

// Track unicast one-way delay owd
void P2pNodeStat::QueryCoverageLatency(bp::ptree& info) {
    std::unique_lock<std::mutex> lock(mutex_);

    bp::ptree coverage_latency_root;
    for (const auto& item : owd_q_) {
        bp::ptree pitem;
        pitem.put("timestamp", item.timestamp_);
        pitem.put("owd", item.owd_ms_);
        coverage_latency_root.push_back(std::make_pair("", pitem));
    }
    info.put_child("coverage_latency", coverage_latency_root);

    CUBE_LOG_INFO("P2pNodeStat querycoveragelatency info ok");
    return;
}

// Track broadcast coverage rate; 50ms/100ms/200ms coverage rate
void P2pNodeStat::QueryBroadcastCoverageRate(bp::ptree& info) {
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
    CUBE_LOG_INFO("P2pNodeStat querybroadcastcoveragerate info ok");
    return;
}

void P2pNodeStat::Reset() {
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

// end class P2pNodeStat

// begin class CubeCommand

CubeCommand::CubeCommand() {}

bool CubeCommand::Initialize(const P2pNetworkImplPtr& p2p_net) {
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net not found!");
        return false;
    }

    auto handle_message_callback =
        [this](const KadKeyPrefix& kadkey_prefix, const bytes& src_nid, std::shared_ptr<bytes> raw_data) {
            HandleCmdMessage(kadkey_prefix, src_nid, raw_data);
        };

    p2p_net->RegisterMessageHandler(handle_message_callback, kCubeCmdMsg);
    p2p_net_ = p2p_net;

    p2p_stat_ = std::make_shared<P2pNodeStat>();

    // init timer
    auto io_ctx = p2p_net->cube_thread_group_->GetIoContext();
    terminate_test_case_timer_.reset(new Timer(*io_ctx));
    print_stat_timer_.reset(new Timer(*io_ctx));
    return true;
}

bool CubeCommand::Startup() {
    OnTimerPrintStat();
    return true;
}

bool CubeCommand::Shutdown() {
    stop_.store(true);
    if (terminate_test_case_timer_) {
        terminate_test_case_timer_->Cancel();
    }
    if (print_stat_timer_) {
        print_stat_timer_->Cancel();
    }
    return true;
}

void CubeCommand::HandleCmdMessage(const KadKeyPrefix& kadkey_prefix,
                                   const bytes& src_nid,
                                   std::shared_ptr<bytes> raw_data) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return;
    }

    types::AdminMessage admin_message;
    ssz::SSZObjectView<types::AdminMessage>(ssz::Buffer{raw_data->data(), raw_data->size()}).Unpack(admin_message, 0);

    uint32_t msg_type = admin_message.msg_type;

    switch (TestMessageType(msg_type)) {
        case TestMessageType::kTestMsgReq: {
            if (!permit_remote_debug_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());

            uint32_t msg_id = admin_message.msg_id;
            uint64_t timestamp = admin_message.timestamp;
            std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            auto ms_owd = ms_now - timestamp;

            // exchange src and dest, now src is dest
            SendAdminMessage(kadkey_prefix, src, msg, TestMessageType::kTestMsgRes, msg_id, ms_owd);
            break;
        }

        case TestMessageType::kTestMsgRes: {
            p2p_stat_->recv_count_ += 1;
            p2p_stat_->recv_bytes_ += raw_data->size();

            std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            uint32_t ms_owd = admin_message.owd;

            p2p_stat_->UpdateOwdQueue(ms_now, ms_owd);
            p2p_stat_->UpdateDropRateQueue(ms_now, false);
            break;
        }

        case TestMessageType::kTestBroadcastMsgReq: {
            if (!permit_remote_debug_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            uint32_t msg_id = admin_message.msg_id;
            uint64_t send_timestamp = admin_message.timestamp;
            std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            auto ms_owd = ms_now - send_timestamp;
            CUBE_LOG_DEBUG("receive kTestBroadcastMsgReq: msg_id:%u, from:%s", msg_id, HexSubstr(src).c_str());

            // recv broadcast message, but echo back using unicast
            SendAdminMessage(kadkey_prefix, src, msg, TestMessageType::kTestBroadcastMsgRes, msg_id, ms_owd);
            break;
        }

        case TestMessageType::kTestBroadcastMsgRes: {
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            uint32_t ms_owd = admin_message.owd;
            uint32_t msg_id = admin_message.msg_id;
            CUBE_LOG_DEBUG("receive kTestBroadcastMsgRes: msg_id:%u, from:%s", msg_id, HexSubstr(src).c_str());
            p2p_stat_->UpdateBroadcastStat(msg_id, ms_owd);
            break;
        }

        case TestMessageType::kBenchTestUnicastPing: {
            if (!permit_remote_debug_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            p2p_stat_->recv_count_ += 1;
            p2p_stat_->recv_bytes_ += raw_data->size();

            // send pong back
            admin_message.msg_type = kBenchTestUnicastPong;

            int len = raw_data->size();
            std::vector<uint8_t> buf(len);
            ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{buf.data(), buf.size()}};
            auto error = view.Pack(admin_message, 0);
            if (error != ssz::SSZError::OK) {
                CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
                break;
            }
            auto ss_bytes = std::make_shared<bytes>(buf);

            auto status =
                p2p_net_.lock()->SendMessage(kadkey_prefix, src_nid, ss_bytes, NetworkPriority::kLEVEL0, kCubeCmdMsg);
            if (status) {
                p2p_stat_->send_count_ += 1;
                p2p_stat_->send_bytes_ += ss_bytes->size();
            }
            break;
        }

        case TestMessageType::kBenchTestUnicastPong: {
            if (!permit_remote_debug_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            p2p_stat_->recv_count_ += 1;
            p2p_stat_->recv_bytes_ += raw_data->size();

            // stop_ will be seted true when run_seconds use up
            if (stop_.load()) {
                break;
            }

            // continue send ping
            admin_message.msg_type = kBenchTestUnicastPing;

            int len = raw_data->size();
            std::vector<uint8_t> buf(len);
            ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{buf.data(), buf.size()}};
            auto error = view.Pack(admin_message, 0);
            if (error != ssz::SSZError::OK) {
                CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
                break;
            }
            auto ss_bytes = std::make_shared<bytes>(buf);

            auto status =
                p2p_net_.lock()->SendMessage(kadkey_prefix, src_nid, ss_bytes, NetworkPriority::kLEVEL0, kCubeCmdMsg);
            if (status) {
                p2p_stat_->send_count_ += 1;
                p2p_stat_->send_bytes_ += ss_bytes->size();
            }
            break;
        }

        case TestMessageType::kBenchTestUnicastAsyncPing: {
            if (!permit_remote_debug_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            p2p_stat_->recv_count_ += 1;
            p2p_stat_->recv_bytes_ += raw_data->size();
            break;
        }

        case TestMessageType::kBenchTestBroadcastAsyncPing: {
            if (!permit_remote_debug_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            p2p_stat_->recv_count_ += 1;
            p2p_stat_->recv_bytes_ += raw_data->size();

            break;
        }

        case TestMessageType::kTestAddNetwork: {
            if (!permit_remote_debug_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::istringstream ss(msg);
            bp::ptree args_root;
            bp::read_json<boost::property_tree::ptree>(ss, args_root);

            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix real_kad_prefix;
            real_kad_prefix.xnetwork_id_ = xnetwork_id;
            auto seeds_root = args_root.get_child("seeds");
            std::vector<NodeDetail> seeds;
            for (const auto& item : seeds_root) {
                auto seed_item_root = item.second;
                auto protocol_str = seed_item_root.get<std::string>("protocol");
                auto ip = seed_item_root.get<std::string>("ip");
                auto nid = seed_item_root.get<std::string>("nid");
                auto port = seed_item_root.get<uint16_t>("port");

                uint32_t protocol = NetworkType::kUNKNOW;
                if (protocol_str == "tcp") {
                    protocol = NetworkType::kTCP;
                } else if (protocol_str == "ssl") {
                    protocol = NetworkType::kTLS;
                } else if (protocol_str == "kcp") {
                    protocol = NetworkType::kKCP;
                } else if (protocol_str == "noise_tcp") {
                    protocol = NetworkType::kNOISETCP;
                } else {
                    CUBE_LOG_ERROR("parse json http request failed, invalid protocol:%s", protocol_str.c_str());
                    continue;
                }

                NodeDetail nd{HexDecode(nid), ip, port, protocol};
                seeds.push_back(nd);
            }

            auto subnetwork_routingoptions_root = args_root.get_child("subnetworkroutingoptions");
            SubNetworkRoutingOptions subnet_routing_options;
            subnet_routing_options.p2p_mesh_type_ = subnetwork_routingoptions_root.get<std::string>("p2p_mesh_type");
            subnet_routing_options.max_in_degree_nodes_ =
                subnetwork_routingoptions_root.get<uint32_t>("max_in_degree_nodes");
            subnet_routing_options.max_out_degree_nodes_ =
                subnetwork_routingoptions_root.get<uint32_t>("max_out_degree_nodes");

            p2p_net->AddNetwork(real_kad_prefix, seeds, subnet_routing_options);
            CUBE_LOG_INFO("HandleCmdMessage kTestAddNetwork msg");

            break;
        }

        case TestMessageType::kTestRemoveNetwork: {
            if (!permit_remote_debug_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::istringstream ss(msg);
            bp::ptree args_root;
            bp::read_json<boost::property_tree::ptree>(ss, args_root);

            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix real_kad_prefix;
            real_kad_prefix.xnetwork_id_ = xnetwork_id;

            p2p_net->RemoveNetwork(real_kad_prefix);
            CUBE_LOG_INFO("HandleCmdMessage kTestRemoveNetwork msg");

            break;
        }

        case TestMessageType::kTestRemoteNodeNetorkInfoUnicastReq: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeNetorkInfoUnicastReq");

            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }

            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            cubenet::KadKeyPrefix query_kadkey_prefix;

            auto xnetwork_id_ = 0;

            try {
                xnetwork_id_ = static_cast<uint8_t>(std::stoi(msg));
            } catch (std::exception& error) {
                CUBE_LOG_ERROR("transfer msg to int failed，msg:%s, error: %s", msg.c_str(), error.what());
                std::string error_msg = "kTestRemoteNodeNetorkInfoUnicastReq，transfer msg to int failed，msg:" + msg
                                        + ", error: " + error.what();
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }

            query_kadkey_prefix.xnetwork_id_ = xnetwork_id_;

            auto cm =
                p2p_net->connection_manager_wrapper_->GetConnectionManager(KadKeyPrefixToString(query_kadkey_prefix));
            if (cm == nullptr) {
                CUBE_LOG_WARN("cm is nullptr, xnetwork_id:%u", xnetwork_id_);
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 std::string("{}"),
                                 TestMessageType::kTestRemoteNodeNetorkInfoUnicastRes);
                break;
            }
            auto info_root = cm->TraverseNetworkInfo();
            auto transport = p2p_net->connection_manager_wrapper_->GetTransport();
            if (!transport) {
                CUBE_LOG_ERROR("Not find transport!");
                std::string error_msg = "kTestRemoteNodeNetorkInfoBroadcastReq，Not find transport!";
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }
            auto session_info = transport->GetAllSessions();
            info_root.put_child("sessions", session_info);

            auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(query_kadkey_prefix));
            if (!root_rt) {
                CUBE_LOG_ERROR("Not find root_rt!");
                std::string error_msg = "kTestRemoteNodeNetorkInfoBroadcastReq，Not find root_rt!";
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
            }

            auto neighbor_size = root_rt->GetNeighborSize();
            bp::ptree n;
            info_root.put("neighbor_size", neighbor_size);

            std::ostringstream oss;
            bp::write_json(oss, info_root, false);
            auto network_info = oss.str();
            CUBE_LOG_INFO("start send network info: %s", network_info.c_str());

            SendAdminMessage(kadkey_prefix, src, network_info, TestMessageType::kTestRemoteNodeNetorkInfoUnicastRes);
            break;
        }

        case TestMessageType::kTestRemoteNodeNetorkInfoUnicastRes: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeNetorkInfoUnicastRes");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            auto src_node = HexEncode(src);

            {
                std::unique_lock<std::mutex> lock(unicast_network_info_map_mutex_);
                unicast_network_info_map_[src_node] = msg;
                CUBE_LOG_INFO("update remote node %s, msg :%s.", src_node.c_str(), msg.c_str());
            }

            break;
        }

        case TestMessageType::kTestRemoteNodeNetorkInfoBroadcastReq: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeNetorkInfoBroadcastReq");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            cubenet::KadKeyPrefix query_kadkey_prefix;

            auto xnetwork_id_ = 0;

            try {
                xnetwork_id_ = static_cast<uint8_t>(std::stoi(msg));
            } catch (std::exception& error) {
                CUBE_LOG_ERROR("transfer msg to int failed，msg:%s, error: %s", msg.c_str(), error.what());
                std::string error_msg = "kTestRemoteNodeNetorkInfoBroadcastReq，transfer msg to int failed，msg:" + msg
                                        + ", error: " + error.what();
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }

            query_kadkey_prefix.xnetwork_id_ = xnetwork_id_;

            auto cm =
                p2p_net->connection_manager_wrapper_->GetConnectionManager(KadKeyPrefixToString(query_kadkey_prefix));
            if (cm == nullptr) {
                CUBE_LOG_WARN("cm is nullptr, xnetwork_id:%u", xnetwork_id_);
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 std::string("{}"),
                                 TestMessageType::kTestRemoteNodeNetorkInfoBroadcastRes);
                break;
            }
            auto info_root = cm->TraverseNetworkInfo();

            auto transport = p2p_net->connection_manager_wrapper_->GetTransport();
            if (!transport) {
                CUBE_LOG_ERROR("Not find transport!");
                std::string error_msg = "kTestRemoteNodeNetorkInfoBroadcastReq，Not find transport!";
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }
            auto session_info = transport->GetAllSessions();
            info_root.put_child("sessions", session_info);

            auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(query_kadkey_prefix));
            if (!root_rt) {
                CUBE_LOG_ERROR("Not find root_rt!");
                std::string error_msg = "kTestRemoteNodeNetorkInfoBroadcastReq，Not find root_rt!";
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
            }

            auto neighbor_size = root_rt->GetNeighborSize();
            bp::ptree n;
            info_root.put("neighbor_size", neighbor_size);

            std::ostringstream oss;
            bp::write_json(oss, info_root, false);
            auto network_info = oss.str();
            CUBE_LOG_INFO("start send network info: %s", network_info.c_str());

            SendAdminMessage(kadkey_prefix, src, network_info, TestMessageType::kTestRemoteNodeNetorkInfoBroadcastRes);
            break;
        }

        case TestMessageType::kTestRemoteNodeNetorkInfoBroadcastRes: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeNetorkInfoBroadcastRes");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            auto src_node = HexEncode(src);

            {
                std::unique_lock<std::mutex> lock(broadcast_network_info_map_mutex_);
                broadcast_network_info_map_[src_node] = msg;
                CUBE_LOG_INFO("update remote node %s, msg :%s.", src_node.c_str(), msg.c_str());
            }
            break;
        }
        case TestMessageType::kTestRemoteNodeRoutePathInfoUnicastReq: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeRoutePathInfoUnicastReq");

            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }

            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            uint8_t xnetwork_id = 0;

            try {
                xnetwork_id = static_cast<uint8_t>(std::stoi(msg));
            } catch (std::exception& error) {
                CUBE_LOG_ERROR("transfer msg to int failed，msg:%s, error: %s", msg.c_str(), error.what());
                std::string error_msg = "kTestRemoteNodeRoutePathInfoUnicastReq，transfer msg to int failed，msg:" + msg
                                        + ", error: " + error.what();
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }

            cubenet::KadKeyPrefix query_kadkey_prefix;
            query_kadkey_prefix.xnetwork_id_ = xnetwork_id;

            auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(query_kadkey_prefix));
            if (!root_rt) {
                CUBE_LOG_ERROR("Not find root_rt!");
                std::string error_msg = "kTestRemoteNodeRoutePathInfoUnicastReq，Not find root_rt!";
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }
            bp::ptree info_tree;
            auto rsg = root_rt->GetRoutingStrategy();
            info_tree = rsg->GetRoutePathInfo(std::string(""));
            std::ostringstream oss;
            bp::write_json(oss, info_tree, false);
            auto spt_info = oss.str();
            CUBE_LOG_INFO("start send spt info: %s", spt_info.c_str());

            SendAdminMessage(kadkey_prefix, src, spt_info, TestMessageType::kTestRemoteNodeRoutePathInfoUnicastRes);
            break;
        }
        case TestMessageType::kTestRemoteNodeRoutePathInfoUnicastRes: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeRoutePathInfoUnicastRes");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            auto src_node = HexEncode(src);
            {
                std::unique_lock<std::mutex> lock(unicast_spt_map_mutex_);
                std::string path_type = std::to_string(RoutePathType::kROUTE_PATH);
                unicast_spt_map_[path_type][src_node] = msg;
                CUBE_LOG_INFO("path_type: %s, update remote node %s , msg :%s.",
                              path_type.c_str(),
                              src_node.c_str(),
                              msg.c_str());
            }
            break;
        }
        case TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastReq: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeRoutePathInfoBroadcastReq");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());

            uint8_t xnetwork_id = 0;
            cubenet::KadKeyPrefix query_kadkey_prefix;
            query_kadkey_prefix.xnetwork_id_ = xnetwork_id;

            try {
                xnetwork_id = static_cast<uint8_t>(std::stoi(msg));
            } catch (std::exception& error) {
                CUBE_LOG_ERROR("transfer msg to int failed，msg:%s, error: %s", msg.c_str(), error.what());
                std::string error_msg = "kTestRemoteNodeRoutePathInfoBroadcastReq，transfer msg to int failed，msg:"
                                        + msg + ", error: " + error.what();
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }

            auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(query_kadkey_prefix));
            if (!root_rt) {
                CUBE_LOG_ERROR("Not find root_rt!");
                std::string error_msg = "kTestRemoteNodeRoutePathInfoBroadcastReq，Not find root_rt!";
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }
            bp::ptree info_tree;
            auto rsg = root_rt->GetRoutingStrategy();
            info_tree = rsg->GetRoutePathInfo(std::string(""));
            std::ostringstream oss;
            bp::write_json(oss, info_tree, false);
            auto spt_info = oss.str();
            CUBE_LOG_INFO("start send spt info: %s", spt_info.c_str());

            SendAdminMessage(kadkey_prefix, src, spt_info, TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
            break;
        }
        case TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeRoutePathInfoBroadcastRes");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            auto src_node = HexEncode(src);
            {
                std::unique_lock<std::mutex> lock(broadcast_spt_map_mutex_);
                broadcast_spt_map_[std::to_string(RoutePathType::kROUTE_PATH)][src_node] = msg;
                CUBE_LOG_INFO("update remote node %s , msg :%s.", src_node.c_str(), msg.c_str());
            }
            break;
        }
        case TestMessageType::kTestRemoteNodeDijkstraTableInfoUnicastReq: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeDijkstraTableInfoUnicastReq");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());

            uint8_t xnetwork_id = 0;

            try {
                xnetwork_id = static_cast<uint8_t>(std::stoi(msg));
            } catch (std::exception& error) {
                CUBE_LOG_ERROR("transfer msg to int failed，msg:%s, error: %s", msg.c_str(), error.what());
                std::string error_msg = "kTestRemoteNodeDijkstraTableInfoUnicastReq，transfer msg to int failed，msg:"
                                        + msg + ", error: " + error.what();
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }

            cubenet::KadKeyPrefix query_kadkey_prefix;
            query_kadkey_prefix.xnetwork_id_ = xnetwork_id;

            auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(query_kadkey_prefix));
            if (!root_rt) {
                CUBE_LOG_ERROR("Not find root_rt!");
                std::string error_msg = "kTestRemoteNodeDijkstraTableInfoUnicastReq，Not find root_rt!";
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }
            bp::ptree info_tree;
            auto rsg = root_rt->GetRoutingStrategy();
            info_tree = rsg->TraverseDijkstraTableAndRun(std::string(""));
            std::ostringstream oss;
            bp::write_json(oss, info_tree, false);
            auto spt_info = oss.str();
            CUBE_LOG_INFO("start send dijkstra table info: %s", spt_info.c_str());

            SendAdminMessage(kadkey_prefix, src, spt_info, TestMessageType::kTestRemoteNodeDijkstraTableInfoUnicastRes);
            break;
        }
        case TestMessageType::kTestRemoteNodeDijkstraTableInfoUnicastRes: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeDijkstraTableInfoUnicastRes");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            auto src_node = HexEncode(src);
            {
                std::unique_lock<std::mutex> lock(unicast_spt_map_mutex_);
                unicast_spt_map_[std::to_string(RoutePathType::kDIJKSTRA_TABLE_PATH)][src_node] = msg;
                CUBE_LOG_INFO("update remote node %s , msg :%s.", src_node.c_str(), msg.c_str());
            }
            break;
        }
        case TestMessageType::kTestRemoteNodeDijkstraTableInfoBroadcastReq: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeDijkstraTableInfoBroadcastReq");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());

            uint8_t xnetwork_id = 0;

            try {
                xnetwork_id = static_cast<uint8_t>(std::stoi(msg));
            } catch (std::exception& error) {
                CUBE_LOG_ERROR("transfer msg to int failed，msg:%s, error: %s", msg.c_str(), error.what());
                std::string error_msg = "kTestRemoteNodeDijkstraTableInfoBroadcastReq，transfer msg to int failed，msg:"
                                        + msg + ", error: " + error.what();
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }

            cubenet::KadKeyPrefix query_kadkey_prefix;
            query_kadkey_prefix.xnetwork_id_ = xnetwork_id;

            auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(query_kadkey_prefix));
            if (!root_rt) {
                CUBE_LOG_ERROR("Not find root_rt!");
                std::string error_msg = "kTestRemoteNodeDijkstraTableInfoBroadcastReq，Not find root_rt!";
                SendAdminMessage(kadkey_prefix,
                                 src,
                                 error_msg,
                                 TestMessageType::kTestRemoteNodeRoutePathInfoBroadcastRes);
                break;
            }
            bp::ptree info_tree;
            auto rsg = root_rt->GetRoutingStrategy();
            info_tree = rsg->TraverseDijkstraTableAndRun(std::string(""));
            std::ostringstream oss;
            bp::write_json(oss, info_tree, false);
            auto spt_info = oss.str();
            CUBE_LOG_INFO("start send dijkstra table info: %s", spt_info.c_str());

            SendAdminMessage(kadkey_prefix,
                             src,
                             spt_info,
                             TestMessageType::kTestRemoteNodeDijkstraTableInfoBroadcastRes);
            break;
        }
        case TestMessageType::kTestRemoteNodeDijkstraTableInfoBroadcastRes: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeDijkstraTableInfoBroadcastRes");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            auto src_node = HexEncode(src);
            {
                std::unique_lock<std::mutex> lock(broadcast_spt_map_mutex_);
                broadcast_spt_map_[std::to_string(RoutePathType::kDIJKSTRA_TABLE_PATH)][src_node] = msg;
                CUBE_LOG_INFO("update remote node %s , msg :%s.", src_node.c_str(), msg.c_str());
            }
            break;
        }

        case TestMessageType::kTestRemoteNodeQueryOpErrorReq: {
            CUBE_LOG_INFO("revice send network info kTestRemoteNodeQueryOpErrorReq");
            if (!permit_remote_query_) {
                CUBE_LOG_WARN("permit_remote_query_ is false.");
                break;
            }
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::string src(admin_message.src_node.Data(), admin_message.src_node.Size());
            auto src_node = HexEncode(src);
            CUBE_LOG_INFO("kTestRemoteNodeQueryOpErrorReq msg info :src_node :%s, msg: %s",
                          src_node.c_str(),
                          msg.c_str());
            break;
        }
        default: {
            CUBE_LOG_WARN("HandleTestMessage invalid message type:%u", msg_type);
            break;
        }
    }
}

void CubeCommand::OnTimerPrintStat() {
    p2p_stat_->PrintStat();

    print_stat_timer_->ExpiresAfter(std::chrono::milliseconds(PRINT_STAT_INTERVAL));
    print_stat_timer_->AsyncWait(std::bind(&CubeCommand::OnTimerPrintStat, this));
}

void CubeCommand::OnTimerTerminateTestCase() {
    stop_.store(true);
    // reset test mode: Invalid
    test_mode_ = TestModeEnum::Invalid;
    CUBE_LOG_INFO("cube command ontimer terminate testcase");
}

bool CubeCommand::TestWorkingOk() {
    CUBE_LOG_INFO("cube command testworkingok");

    return true;
}

bool CubeCommand::TestUnicastBodySizeLimitSync(uint32_t raw_data_size,
                                               uint32_t compress_data_size,
                                               const std::string& hex_dest_node,
                                               uint8_t xnetwork_id,
                                               uint32_t send_times) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    CUBE_LOG_INFO("unicast ping pong benchtest will begin after 1s...");
    std::this_thread::sleep_for(std::chrono::seconds(1));

    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix;
    kad_prefix.xnetwork_id_ = xnetwork_id;
    std::string dest_addr = HexDecode(hex_dest_node);
    bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};

    types::AdminMessage admin_message;
    // use GenerateDataForTargetCompressedSize to generate string that compresses to target size
    // Function now calculates input_size automatically based on target_compressed_size (21x ratio)
    Compressor compressor;
    std::string msg = compressor.GenerateDataForTargetCompressedSize(0, compress_data_size);
    CUBE_LOG_INFO("GenerateDataForTargetCompressedSize finish");

    // verify compressed size
    bytes compressed;
    compressor.SnappyCompress(msg.data(), msg.size(), &compressed);
    CUBE_LOG_INFO("GenerateDataForTargetCompressedSize: compress_data_size=%u, input_size=%zu, compressed_size=%zu",
                  compress_data_size,
                  msg.size(),
                  compressed.size());

    admin_message.msg = msg;
    admin_message.msg_type = kBenchTestUnicastPing;

    size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
    std::vector<uint8_t> buf(len);
    ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{buf.data(), buf.size()}};
    auto error = view.Pack(admin_message, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
        return false;
    }
    auto ss_bytes = std::make_shared<bytes>(buf);

    CUBE_LOG_INFO("begin unicast ping pong benchtest to dest:%s, send_times:%u", hex_dest_node.c_str(), send_times);
    for (uint32_t i = 0; i < send_times; ++i) {
        auto status =
            p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, NetworkPriority::kLEVEL0, kCubeCmdMsg);
        CUBE_LOG_INFO("begin unicast ping pong benchtest to dest:%s, status:%u", hex_dest_node.c_str(), status);
    }

    return true;
}  // end bool TestUnicastBandwithSync(...)

bool CubeCommand::TestUnicastBandwithSync(uint32_t data_size,
                                          const std::string& hex_dest_node,
                                          uint8_t xnetwork_id,
                                          uint32_t run_seconds) {
    if (test_mode_ != TestModeEnum::Invalid) {
        CUBE_LOG_WARN("unicast ping pong benchtest abort, other test case is running");
        return false;
    }
    // set current test mode: ThreadMode
    test_mode_ = TestModeEnum::ThreadMode;
    stop_.store(false);
    // reset p2p stat data
    p2p_stat_->Reset();

    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    CUBE_LOG_INFO("unicast ping pong benchtest will begin after 1s...");
    std::this_thread::sleep_for(std::chrono::seconds(1));

    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix;
    kad_prefix.xnetwork_id_ = xnetwork_id;
    std::string dest_addr = HexDecode(hex_dest_node);
    bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};

    types::AdminMessage admin_message;
    std::string msg = RandomString(data_size);
    admin_message.msg = msg;
    admin_message.msg_type = kBenchTestUnicastPing;

    size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
    std::vector<uint8_t> buf(len);
    ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{buf.data(), buf.size()}};
    auto error = view.Pack(admin_message, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
        return false;
    }
    auto ss_bytes = std::make_shared<bytes>(buf);

    CUBE_LOG_INFO("begin unicast ping pong benchtest to dest:%s", hex_dest_node.c_str());
    auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, NetworkPriority::kLEVEL0, kCubeCmdMsg);
    if (!status) {
        p2p_stat_->send_fail_ += 1;
    } else {
        p2p_stat_->send_count_ += 1;
        p2p_stat_->send_bytes_ += ss_bytes->size();
    }

    if (run_seconds == 0) {
        run_seconds = 60;
    }

    terminate_test_case_timer_->ExpiresAfter(std::chrono::milliseconds(run_seconds * 1000));
    terminate_test_case_timer_->AsyncWait(std::bind(&CubeCommand::OnTimerTerminateTestCase, this));
    return true;
}  // end bool TestUnicastBandwithSync(...)

bool CubeCommand::TestUnicastBandwithAsync(uint32_t data_size,
                                           uint32_t send_sleep_ms,
                                           const std::string& hex_dest_node,
                                           uint8_t xnetwork_id,
                                           uint32_t thread_num,
                                           uint32_t run_seconds) {
    if (test_mode_ != TestModeEnum::Invalid) {
        CUBE_LOG_WARN("unicast async ping benchtest abort, other test case is running");
        return false;
    }
    // set current test mode: ThreadMode
    test_mode_ = TestModeEnum::ThreadMode;
    stop_.store(false);
    p2p_stat_->Reset();
    bench_th_.clear();

    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto th_call = [this, p2p_net, data_size, send_sleep_ms, hex_dest_node, xnetwork_id](uint32_t thread_index) {
        SetCurrentThreadName(("cube_aduni_bw_" + std::to_string(thread_index)).c_str());
        CUBE_LOG_INFO("unicast async ping benchtest will begin after 1s...");
        std::this_thread::sleep_for(std::chrono::seconds(1));

        KadKeyPrefix kad_prefix = DefaultKadKeyPrefix;
        kad_prefix.xnetwork_id_ = xnetwork_id;
        std::string dest_addr = HexDecode(hex_dest_node);
        bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};

        types::AdminMessage admin_message;
        std::string msg = RandomString(data_size);
        admin_message.msg = msg;
        admin_message.msg_type = kBenchTestUnicastAsyncPing;

        size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
        std::vector<uint8_t> buf(len);
        ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{buf.data(), buf.size()}};
        auto error = view.Pack(admin_message, 0);
        if (error != ssz::SSZError::OK) {
            CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
            return;
        }
        auto ss_bytes = std::make_shared<bytes>(buf);

        CUBE_LOG_INFO("begin unicast async ping benchtest to dest:%s", hex_dest_node.c_str());
        uint32_t idx = 0;
        // stop_ will be seted true when run_seconds use up
        while (!stop_.load()) {
            auto status =
                p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, NetworkPriority::kLEVEL0, kCubeCmdMsg);
            if (!status) {
                p2p_stat_->send_fail_ += 1;
            } else {
                p2p_stat_->send_count_ += 1;
                p2p_stat_->send_bytes_ += ss_bytes->size();
            }
            if (send_sleep_ms != 0 && (idx % 200 == 0)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(send_sleep_ms));
            }
            ++idx;
        }
    };

    for (uint32_t i = 0; i < thread_num; ++i) {
        auto th = std::thread(th_call, i);
        bench_th_.push_back(std::move(th));
        CUBE_LOG_INFO("start %u thread...", i);
    }
    for (uint32_t i = 0; i < thread_num; ++i) {
        bench_th_[i].detach();
    }

    if (run_seconds == 0) {
        run_seconds = 60;
    }

    terminate_test_case_timer_->ExpiresAfter(std::chrono::milliseconds(run_seconds * 1000));
    terminate_test_case_timer_->AsyncWait(std::bind(&CubeCommand::OnTimerTerminateTestCase, this));
    return true;
}  // end bool TestUnicastBandwithSync(...)

bool CubeCommand::TestBroadcastBandwithAsync(uint32_t data_size,
                                             uint32_t send_sleep_ms,
                                             uint8_t xnetwork_id,
                                             uint32_t thread_num,
                                             uint32_t run_seconds) {
    if (test_mode_ != TestModeEnum::Invalid) {
        CUBE_LOG_WARN("broadcast async ping benchtest abort, other test case is running");
        return false;
    }
    // set current test mode: ThreadMode
    test_mode_ = TestModeEnum::ThreadMode;
    stop_.store(false);
    p2p_stat_->Reset();
    bench_th_.clear();

    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto th_call = [this, p2p_net, data_size, send_sleep_ms, xnetwork_id](uint32_t thread_index) {
        SetCurrentThreadName(("cube_adbcast_bw_" + std::to_string(thread_index)).c_str());
        CUBE_LOG_INFO("broadcast async ping benchtest will begin after 1s...");
        std::this_thread::sleep_for(std::chrono::seconds(1));

        KadKeyPrefix kad_prefix = DefaultKadKeyPrefix;
        kad_prefix.xnetwork_id_ = xnetwork_id;

        types::AdminMessage admin_message;
        std::string msg = RandomString(data_size);
        admin_message.msg = msg;
        admin_message.msg_type = kBenchTestBroadcastAsyncPing;

        size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
        std::vector<uint8_t> buf(len);
        ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{buf.data(), buf.size()}};
        auto error = view.Pack(admin_message, 0);
        if (error != ssz::SSZError::OK) {
            CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
            return;
        }
        auto ss_bytes = std::make_shared<bytes>(buf);

        std::vector<bytes> address_list;
        CUBE_LOG_INFO("begin async ping benchtest broadcast to dest_list:%u", address_list.size());
        uint32_t idx = 0;
        while (!stop_.load()) {
            auto status = p2p_net->BroadcastMessage(kad_prefix, ss_bytes, 0, address_list, kCubeCmdMsg);
            if (!status) {
                p2p_stat_->send_fail_ += 1;
            } else {
                p2p_stat_->send_count_ += 1;
                p2p_stat_->send_bytes_ += ss_bytes->size();
            }
            if (send_sleep_ms != 0 && (idx % 200 == 0)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(send_sleep_ms));
            }
            ++idx;
        }
    };

    for (uint32_t i = 0; i < thread_num; ++i) {
        auto th = std::thread(th_call, i);
        bench_th_.push_back(std::move(th));
        CUBE_LOG_INFO("start %u thread...", i);
    }
    for (uint32_t i = 0; i < thread_num; ++i) {
        bench_th_[i].detach();
    }

    if (run_seconds == 0) {
        run_seconds = 60;
    }
    terminate_test_case_timer_->ExpiresAfter(std::chrono::milliseconds(run_seconds * 1000));
    terminate_test_case_timer_->AsyncWait(std::bind(&CubeCommand::OnTimerTerminateTestCase, this));
    return true;
}  // end bool TestUnicastBandwidthAsync(...)

bool CubeCommand::SendAdminMessage(KadKeyPrefix kad_prefix,
                                   const std::string& dest_addr,
                                   const std::string& msg,
                                   uint32_t msg_type,
                                   uint32_t msg_id,
                                   uint32_t owd) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto host_addr = p2p_net->global_host_->GetNid();
    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = dest_addr;
    admin_message.msg = msg;
    admin_message.msg_type = msg_type;
    bool req = false;
    uint64_t timestamp = 0;
    if (msg_id == 0) {
        req = true;
        msg_id = TestMsgIdIns.Id();
        // add timestamp to last 8 bytes
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        admin_message.timestamp = timestamp;
    }
    admin_message.msg_id = msg_id;
    if (owd != (uint32_t)-1) {
        admin_message.owd = owd;
    }
    admin_message.is_broadcast = 0;

    size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
    std::vector<uint8_t> buf(len);
    ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{buf.data(), buf.size()}};
    auto error = view.Pack(admin_message, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
        return false;
    }
    auto ss_bytes = std::make_shared<bytes>(buf);

    bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};
    auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, NetworkPriority::kLEVEL0, kCubeCmdMsg);
    if (req) {  // req
        if (!status) {
            p2p_stat_->send_fail_ += 1;
        } else {
            p2p_stat_->send_count_ += 1;
            p2p_stat_->send_bytes_ += ss_bytes->size();
            p2p_stat_->UpdateDropRateQueue(timestamp, true);
        }
    }
    return status;
}

bool CubeCommand::BroadcastAdminMessage(KadKeyPrefix kad_prefix, const std::string& msg, uint32_t msg_type) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto host_addr = p2p_net->global_host_->GetNid();
    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = std::string("");
    admin_message.msg = msg;
    admin_message.msg_type = msg_type;
    // add timestamp to last 8 bytes
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    admin_message.timestamp = timestamp;
    admin_message.is_broadcast = 1;
    auto msg_id = TestMsgIdIns.Id();
    admin_message.msg_id = msg_id;

    size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
    auto ss_bytes = std::make_shared<bytes>();
    ss_bytes->resize(len);

    ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{ss_bytes->data(), ss_bytes->size()}};
    auto error = view.Pack(admin_message, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
        return false;
    }

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        return false;
    }
    // including self
    auto total_nodes_size = root_rt->GetAllNetNodeSize();

    p2p_stat_->AddBroadcastStat(msg_id, total_nodes_size);

    std::vector<bytes> address_list;
    auto status = p2p_net->BroadcastMessage(kad_prefix, ss_bytes, 0, address_list, kCubeCmdMsg);
    if (status) {
        // std::cout << "broadcast msg:" << msg_id << " ok" << std::endl;
        CUBE_LOG_INFO("broadcast msg:%u ok", msg_id);
    }
    return status;
}

bool CubeCommand::TestUnicastCoverageAndLatency(const std::string& hex_dest_node,
                                                uint8_t xnetwork_id,
                                                uint32_t data_size,
                                                uint32_t run_seconds) {
    if (test_mode_ != TestModeEnum::Invalid) {
        CUBE_LOG_WARN("unicast coverage and latency test abort, other test case is running");
        return false;
    }
    // set current test mode: ThreadMode
    test_mode_ = TestModeEnum::ThreadMode;
    stop_.store(false);
    p2p_stat_->Reset();
    bench_th_.clear();

    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
    kad_prefix.xnetwork_id_ = xnetwork_id;
    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        return false;
    }
    auto neighbors = root_rt->GetAllNeighbor();

    auto th_call = [this, p2p_net, data_size, hex_dest_node, neighbors, kad_prefix]() {
        SetCurrentThreadName("cube_cmduni_cov");
        CUBE_LOG_INFO("unicast coverage and latency test will begin after 1s...");
        std::this_thread::sleep_for(std::chrono::seconds(1));

        std::string msg = RandomString(data_size);
        uint32_t msg_type = kTestMsgReq;

        CUBE_LOG_INFO("begin unicast coverage and latency test to dest:%s", hex_dest_node.c_str());
        // stop_ will be seted true when run_seconds use up
        while (!stop_.load()) {
            std::string dest_addr;
            if (hex_dest_node == "auto") {
                dest_addr = neighbors[RandomUint32() % neighbors.size()]->GetNid();
            } else {
                dest_addr = HexDecode(hex_dest_node);
            }
            auto status = SendAdminMessage(kad_prefix, dest_addr, msg, msg_type);
            if (!status) {
                CUBE_LOG_WARN("unicast coverage and latency test send failed");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }
    };

    auto th = std::thread(th_call);
    bench_th_.push_back(std::move(th));
    bench_th_[0].detach();

    if (run_seconds == 0) {
        run_seconds = 60;
    }
    terminate_test_case_timer_->ExpiresAfter(std::chrono::milliseconds(run_seconds * 1000));
    terminate_test_case_timer_->AsyncWait(std::bind(&CubeCommand::OnTimerTerminateTestCase, this));

    return true;
}  // end bool TestUnicastCoverageAndLatency(...)

bool CubeCommand::TestBroadcastCoverageAndLatency(uint32_t total_nodes,
                                                  uint8_t xnetwork_id,
                                                  uint32_t data_size,
                                                  uint32_t run_seconds) {
    if (test_mode_ != TestModeEnum::Invalid) {
        CUBE_LOG_WARN("broadcast coverage and latency test abort, other test case is running");
        return false;
    }
    // set current test mode: ThreadMode
    test_mode_ = TestModeEnum::ThreadMode;
    stop_.store(false);
    p2p_stat_->Reset();
    p2p_stat_->total_nodes_size_ = total_nodes;
    bench_th_.clear();

    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto th_call = [this, p2p_net, data_size, xnetwork_id]() {
        SetCurrentThreadName("cube_cmdbd_cov");
        CUBE_LOG_INFO("broadcast coverage and latency test will begin after 1s...");
        std::this_thread::sleep_for(std::chrono::seconds(1));

        std::string msg = RandomString(data_size);
        uint32_t msg_type = kTestBroadcastMsgReq;
        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        kad_prefix.xnetwork_id_ = xnetwork_id;

        // stop_ will be seted true when run_seconds use up
        while (!stop_.load()) {
            auto status = BroadcastAdminMessage(kad_prefix, msg, msg_type);
            if (!status) {
                CUBE_LOG_WARN("broadcast coverage and latency test send failed");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }
    };

    auto th = std::thread(th_call);
    bench_th_.push_back(std::move(th));
    bench_th_[0].detach();

    if (run_seconds == 0) {
        run_seconds = 60;
    }

    terminate_test_case_timer_->ExpiresAfter(std::chrono::milliseconds(run_seconds * 1000));
    terminate_test_case_timer_->AsyncWait(std::bind(&CubeCommand::OnTimerTerminateTestCase, this));

    return true;
}  // end bool TestUnicastCoverageAndLatency(...)

bool CubeCommand::TestAddNetwork(KadKeyPrefix kad_prefix,
                                 const std::vector<NodeDetail>& seeds,
                                 const SubNetworkRoutingOptions& subnet_routing_options,
                                 const std::string& args_str) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    for (const auto& seed : seeds) {
        std::string dest = seed.nid_;
        auto host_addr = p2p_net->global_host_->GetNid();
        if (dest == host_addr) {
            continue;
        }
        std::string msg = args_str;

        // AddNetwork for all nodes in seeds
        // attention: must use DefaultKadKeyPrefix, otherwise send will fail
        SendAdminMessage(DefaultKadKeyPrefix, dest, msg, TestMessageType::kTestAddNetwork);
    }

    return p2p_net->AddNetwork(kad_prefix, seeds, subnet_routing_options);
}

bool CubeCommand::TestRemoveNetwork(KadKeyPrefix kad_prefix,
                                    const std::vector<NodeDetail>& seeds,
                                    const std::string& args_str) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    for (const auto& seed : seeds) {
        std::string dest = seed.nid_;
        auto host_addr = p2p_net->global_host_->GetNid();
        if (dest == host_addr) {
            continue;
        }
        std::string msg = args_str;

        // RemoveNetwork for all nodes in seeds
        // attention: must use DefaultKadKeyPrefix, otherwise send will fail
        SendAdminMessage(DefaultKadKeyPrefix, dest, msg, TestMessageType::kTestRemoveNetwork);
    }

    return p2p_net->RemoveNetwork(kad_prefix);
}

/*

    {
      "response": {
        "status": "ok",
        "info":  {
            "a": "b"
        }
      }
    }
*/
bool CubeCommand::AsyncQuery(bp::ptree& res, const bp::ptree& args_root) {
    auto cmd = args_root.get<std::string>("command");
    std::transform(cmd.begin(), cmd.end(), cmd.begin(), [](unsigned char c) {
        return std::tolower(c);
    });

    if (cmd == "testunicastbandwithsync") {
        bp::ptree response_root;
        response_root.put("status", "ok");

        bp::ptree info_root;
        p2p_stat_->QueryBench(info_root);
        response_root.put_child("info", info_root);
        res.put_child("response", response_root);

        CUBE_LOG_INFO("async query unicast ping pong benchtest ok");
        return true;

    } else if (cmd == "testunicastbandwithasync") {
        bp::ptree response_root;
        response_root.put("status", "ok");

        bp::ptree info_root;
        p2p_stat_->QueryBench(info_root);
        response_root.put_child("info", info_root);
        res.put_child("response", response_root);

        CUBE_LOG_INFO("async query unicast async ping benchtest ok");
        return true;

    } else if (cmd == "testbroadcastbandwithasync") {
        bp::ptree response_root;
        response_root.put("status", "ok");

        bp::ptree info_root;
        p2p_stat_->QueryBench(info_root);
        response_root.put_child("info", info_root);
        res.put_child("response", response_root);

        CUBE_LOG_INFO("async query broadcast async ping benchtest ok");
        return true;

    } else if (cmd == "testunicastcoverageandlatency") {
        bp::ptree response_root;
        response_root.put("status", "ok");

        bp::ptree info_root;
        p2p_stat_->QueryCoverageRate(info_root);
        p2p_stat_->QueryCoverageLatency(info_root);
        response_root.put_child("info", info_root);
        res.put_child("response", response_root);

        CUBE_LOG_INFO("async query unicast coverage rate and latency ok");
        return true;

    } else if (cmd == "testbroadcastcoverageandlatency") {
        bp::ptree response_root;
        response_root.put("status", "ok");

        bp::ptree info_root;
        p2p_stat_->QueryBroadcastCoverageRate(info_root);
        response_root.put_child("info", info_root);
        res.put_child("response", response_root);

        CUBE_LOG_INFO("async query broadcast coverage rate and latency ok");
        return true;
    } else if (cmd == "queryremotenodenetworkinfo") {
        bp::ptree response_root;
        auto remote_nid = args_root.get<std::string>("remote_nid");
        response_root.put("status", "ok");
        bp::ptree info_root;
        std::string network_info = "";
        if (remote_nid != "") {
            std::unique_lock<std::mutex> lock(unicast_network_info_map_mutex_);
            auto it = unicast_network_info_map_.find(remote_nid);
            if (it != unicast_network_info_map_.end()) {
                network_info = it->second;
                bp::ptree info_root_item;
                std::istringstream network_info_iss(network_info);
                bp::read_json(network_info_iss, info_root_item);
                info_root.put_child(it->first, info_root_item);
                CUBE_LOG_INFO("query remote node %s, msg :%s.", remote_nid.c_str(), network_info.c_str());
            } else {
                CUBE_LOG_WARN("query remote node %s, msg :%s.", remote_nid.c_str(), network_info.c_str());
            }
        } else {
            std::unique_lock<std::mutex> lock(broadcast_network_info_map_mutex_);
            for (auto it = broadcast_network_info_map_.begin(); it != broadcast_network_info_map_.end(); ++it) {
                bp::ptree info_root_item;
                network_info = it->second;
                std::istringstream network_info_iss(network_info);
                bp::read_json(network_info_iss, info_root_item);
                info_root.put_child(it->first, info_root_item);
                CUBE_LOG_INFO("query remote node %s, msg :%s.", it->first.c_str(), network_info.c_str());
            }
        }
        response_root.put_child("info", info_root);
        res.put_child("response", response_root);

        CUBE_LOG_INFO("async query remote node network info ok");
        return true;
    } else if (cmd == "queryremotenodesptinfo") {
        bp::ptree response_root;
        auto path_type = args_root.get<uint8_t>("path_type");
        auto remote_nid = args_root.get<std::string>("remote_nid");
        response_root.put("status", "ok");
        bp::ptree info_root;
        std::string spt_info = "";
        if (remote_nid != "") {
            std::unique_lock<std::mutex> lock(unicast_spt_map_mutex_);

            auto it = unicast_spt_map_.find(std::to_string(path_type));
            if (it == unicast_spt_map_.end()) {
                CUBE_LOG_WARN("current path_type: %u not found in unicast_spt_map_", path_type);
                response_root.put_child("info", info_root);
                res.put_child("response", response_root);
                return true;
            }

            auto iit = unicast_spt_map_[std::to_string(path_type)].find(remote_nid);
            if (iit != unicast_spt_map_[std::to_string(path_type)].end()) {
                spt_info = iit->second;
                bp::ptree info_root_item;
                std::istringstream spt_info_iss(spt_info);
                bp::read_json(spt_info_iss, info_root_item);
                info_root.put_child(iit->first, info_root_item);
                CUBE_LOG_INFO("query remote node %s, msg :%s.", remote_nid.c_str(), spt_info.c_str());
            } else {
                CUBE_LOG_WARN("query remote node %s, msg :%s.", remote_nid.c_str(), spt_info.c_str());
            }
        } else {
            std::unique_lock<std::mutex> lock(broadcast_spt_map_mutex_);

            auto it = broadcast_spt_map_.find(std::to_string(path_type));
            if (it == broadcast_spt_map_.end()) {
                CUBE_LOG_WARN("current path_type: %u not found in broadcast_spt_map_", path_type);
                response_root.put_child("info", info_root);
                res.put_child("response", response_root);
                return true;
            }

            for (auto iit = broadcast_spt_map_[std::to_string(path_type)].begin();
                 iit != broadcast_spt_map_[std::to_string(path_type)].end();
                 ++iit) {
                bp::ptree info_root_item;
                spt_info = iit->second;
                std::istringstream spt_info_iss(spt_info);
                bp::read_json(spt_info_iss, info_root_item);
                info_root.put_child(iit->first, info_root_item);
                CUBE_LOG_INFO("query remote node %s, msg :%s.", iit->first.c_str(), spt_info.c_str());
            }
        }
        response_root.put_child("info", info_root);
        res.put_child("response", response_root);

        CUBE_LOG_INFO("async query remote node network info ok");
        return true;
    }

    return false;
}

bool CubeCommand::GetPermitRemoteQuery() {
    return permit_remote_query_;
}

bool CubeCommand::GetPermitRemoteDebug() {
    return permit_remote_debug_;
}

void CubeCommand::SetPermitRemoteQuery(bool status) {
    permit_remote_query_ = status;
}

void CubeCommand::SetPermitRemoteDebug(bool status) {
    permit_remote_debug_ = status;
}

bool CubeCommand::ModifyConfig(const std::map<std::string, std::string>& new_config_map) {
    auto ifind = new_config_map.find("cubenet.admin.permit_remote_debug");
    if (ifind != new_config_map.end()) {
        auto value = ifind->second;
        if (value == std::string("true")) {
            SetPermitRemoteDebug(true);
        } else if (value == std::string("false")) {
            SetPermitRemoteDebug(false);
        } else {
            CUBE_LOG_WARN("cubenet.admin.permit_remote_debug value is not true or false");
            return false;
        }
        CUBE_LOG_INFO("cubenet.admin.permit_remote_debug value is %s", value.c_str());
    }

    ifind = new_config_map.find("cubenet.admin.permit_remote_query");
    if (ifind != new_config_map.end()) {
        auto value = ifind->second;
        if (value == std::string("true")) {
            SetPermitRemoteQuery(true);
        } else if (value == std::string("false")) {
            SetPermitRemoteQuery(false);
        } else {
            CUBE_LOG_WARN("cubenet.admin.permit_remote_query value is not true or false");
            return false;
        }
        CUBE_LOG_INFO("cubenet.admin.permit_remote_query value is %s", value.c_str());
    }
    return true;
}

bool CubeCommand::SendRemoteNodeNetworkInfo(uint8_t xnetwork_id, std::string remote_nid) {
    std::string dest_node = "";
    uint32_t msg_type = kTestRemoteNodeNetorkInfoBroadcastReq;
    if (remote_nid != "") {
        dest_node = HexDecode(remote_nid);
        msg_type = kTestRemoteNodeNetorkInfoUnicastReq;

        {
            std::unique_lock<std::mutex> lock(unicast_network_info_map_mutex_);
            if (unicast_network_info_map_.find(dest_node) != unicast_network_info_map_.end()) {
                CUBE_LOG_INFO("remote node network info already exist, remove dest_node:%s.", remote_nid.c_str());
                unicast_network_info_map_.erase(dest_node);
            } else {
                CUBE_LOG_INFO("remote node network info is not exist, dest_node:%s.", remote_nid.c_str());
            }
        }

        auto status = SendAdminMessage(cubenet::DefaultKadKeyPrefix, dest_node, std::to_string(xnetwork_id), msg_type);
        if (status != CubeErrorCode::kSuccess) {
            CUBE_LOG_WARN("send remote node network info failed");
            return false;
        } else {
            CUBE_LOG_INFO("send remote node network info success");
        }

    } else {
        {
            std::unique_lock<std::mutex> lock(broadcast_network_info_map_mutex_);
            CUBE_LOG_INFO("clear broadcast_network_info_map_ size:%zu", broadcast_network_info_map_.size());
            broadcast_network_info_map_.clear();
        }
        auto status = BroadcastAdminMessage(cubenet::DefaultKadKeyPrefix, std::to_string(xnetwork_id), msg_type);
        if (status != CubeErrorCode::kSuccess) {
            CUBE_LOG_WARN("broadcast remote node network info failed");
            return false;
        } else {
            CUBE_LOG_INFO("broadcast remote node network info success");
        }
    }
    return true;
}

bool CubeCommand::SendRemoteNodeSptInfo(uint8_t xnetwork_id, std::string remote_nid, uint8_t path_type) {
    std::string dest_node = "";
    uint32_t msg_type = kTestRemoteNodeRoutePathInfoUnicastReq;

    if (remote_nid != "") {
        dest_node = HexDecode(remote_nid);
        if (path_type == RoutePathType::kROUTE_PATH) {
            std::unique_lock<std::mutex> lock(unicast_spt_map_mutex_);
            msg_type = kTestRemoteNodeRoutePathInfoUnicastReq;
            if (unicast_spt_map_.find(dest_node) != unicast_spt_map_.end()) {
                CUBE_LOG_INFO("remote node network info already exist, path_type: %u, remove dest_node:%s.",
                              path_type,
                              remote_nid.c_str());
                unicast_spt_map_[std::to_string(RoutePathType::kROUTE_PATH)].erase(dest_node);
            } else {
                CUBE_LOG_INFO("remote node network info is not already exist, path_type: %u, dest_node:%s.",
                              path_type,
                              remote_nid.c_str());
            }

        } else if (path_type == RoutePathType::kDIJKSTRA_TABLE_PATH) {
            std::unique_lock<std::mutex> lock(unicast_spt_map_mutex_);
            msg_type = kTestRemoteNodeDijkstraTableInfoUnicastReq;
            if (unicast_spt_map_.find(dest_node) != unicast_spt_map_.end()) {
                CUBE_LOG_INFO("remote node network info already exist, path_type: %u, remove dest_node:%s.",
                              path_type,
                              remote_nid.c_str());
                unicast_spt_map_[std::to_string(RoutePathType::kDIJKSTRA_TABLE_PATH)].erase(dest_node);
            } else {
                CUBE_LOG_INFO("remote node network info is not exist, path_type: %u, dest_node:%s.",
                              path_type,
                              remote_nid.c_str());
            }
        }

        auto status = SendAdminMessage(cubenet::DefaultKadKeyPrefix, dest_node, std::to_string(xnetwork_id), msg_type);
        if (status != CubeErrorCode::kSuccess) {
            CUBE_LOG_WARN("send remote node network info failed");
            return false;
        } else {
            CUBE_LOG_INFO("send remote node network info success");
        }

    } else {
        if (path_type == RoutePathType::kROUTE_PATH) {
            std::unique_lock<std::mutex> lock(broadcast_spt_map_mutex_);
            msg_type = kTestRemoteNodeRoutePathInfoBroadcastReq;
            if (broadcast_spt_map_.find(dest_node) != broadcast_spt_map_.end()) {
                CUBE_LOG_INFO("clear broadcast_spt_map_ size:%zu",
                              broadcast_spt_map_[std::to_string(RoutePathType::kROUTE_PATH)].size());
                broadcast_spt_map_[std::to_string(RoutePathType::kROUTE_PATH)].clear();
            } else {
                CUBE_LOG_INFO("remote node spt info is not exist, path_type: %u, dest_node:%s.",
                              path_type,
                              remote_nid.c_str());
            }

        } else if (path_type == RoutePathType::kDIJKSTRA_TABLE_PATH) {
            std::unique_lock<std::mutex> lock(broadcast_spt_map_mutex_);
            msg_type = kTestRemoteNodeDijkstraTableInfoBroadcastReq;
            if (broadcast_spt_map_.find(dest_node) != broadcast_spt_map_.end()) {
                CUBE_LOG_INFO("clear broadcast_spt_map_ size:%zu",
                              broadcast_spt_map_[std::to_string(RoutePathType::kDIJKSTRA_TABLE_PATH)].size());
                broadcast_spt_map_[std::to_string(RoutePathType::kDIJKSTRA_TABLE_PATH)].clear();
            } else {
                CUBE_LOG_INFO("remote node spt info is not exist, path_type: %u, dest_node:%s.",
                              path_type,
                              remote_nid.c_str());
            }
        }

        auto status = BroadcastAdminMessage(cubenet::DefaultKadKeyPrefix, std::to_string(xnetwork_id), msg_type);
        if (status != CubeErrorCode::kSuccess) {
            CUBE_LOG_WARN("broadcast remote node network info failed");
            return false;
        } else {
            CUBE_LOG_INFO("broadcast remote node network info success");
        }
    }
    return true;
}

bool CubeCommand::RunCommand(const bp::ptree& req, bp::ptree& res) {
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
        std::transform(cmd.begin(), cmd.end(), cmd.begin(), [](unsigned char c) {
            return std::tolower(c);
        });

        const auto& op_args_root = request_root.get_child_optional("args");
        if (!op_args_root) {
            return false;
        }
        const auto& args_root = op_args_root.get();

        if (cmd == "testunicastbandwithsync") {
            CUBE_LOG_INFO("cube command will run cmd:testunicastbandwithsync");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto data_size = args_root.get<uint32_t>("data_size");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            auto run_seconds = args_root.get<uint32_t>("run_seconds");
            auto status = TestUnicastBandwithSync(data_size, hex_dest_node, xnetwork_id, run_seconds);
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

        } else if (cmd == "testunicastbodysizelimitsync") {
            CUBE_LOG_INFO("cube command will run cmd:testunicastbodysizelimitsync");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto raw_data_size = args_root.get<uint32_t>("raw_data_size");
            auto compress_data_size = args_root.get<uint32_t>("compress_data_size");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            auto send_times = args_root.get<uint32_t>("send_times");
            auto status =
                TestUnicastBodySizeLimitSync(raw_data_size, compress_data_size, hex_dest_node, xnetwork_id, send_times);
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

        } else if (cmd == "testunicastbandwithasync") {
            CUBE_LOG_INFO("cube command will run cmd:testunicastbandwithasync");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto data_size = args_root.get<uint32_t>("data_size");
            auto send_sleep_ms = args_root.get<uint32_t>("send_sleep_ms");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            auto thread_num = args_root.get<uint32_t>("thread_num");
            auto run_seconds = args_root.get<uint32_t>("run_seconds");

            auto status =
                TestUnicastBandwithAsync(data_size, send_sleep_ms, hex_dest_node, xnetwork_id, thread_num, run_seconds);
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

        } else if (cmd == "testbroadcastbandwithasync") {
            CUBE_LOG_INFO("cube command will run cmd:testbroadcastbandwithasync");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto data_size = args_root.get<uint32_t>("data_size");
            auto send_sleep_ms = args_root.get<uint32_t>("send_sleep_ms");
            auto thread_num = args_root.get<uint32_t>("thread_num");
            auto run_seconds = args_root.get<uint32_t>("run_seconds");

            auto status = TestBroadcastBandwithAsync(data_size, send_sleep_ms, xnetwork_id, thread_num, run_seconds);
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

        } else if (cmd == "testunicastcoverageandlatency") {
            CUBE_LOG_INFO("cube command will run cmd:testunicastcoverageandlatency");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            auto data_size = args_root.get<uint32_t>("data_size");
            auto run_seconds = args_root.get<uint32_t>("run_seconds");

            auto status = TestUnicastCoverageAndLatency(hex_dest_node, xnetwork_id, data_size, run_seconds);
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

        } else if (cmd == "testbroadcastcoverageandlatency") {
            CUBE_LOG_INFO("cube command will run cmd:testbroadcastcoverageandlatency");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto total_nodes = args_root.get<uint32_t>("total_nodes");
            auto data_size = args_root.get<uint32_t>("data_size");
            auto run_seconds = args_root.get<uint32_t>("run_seconds");

            auto status = TestBroadcastCoverageAndLatency(total_nodes, xnetwork_id, data_size, run_seconds);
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
        } else if (cmd == "testaddnetwork") {
            /*
            {
                "xnetwork_id": 1,
                "seeds": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                        "port": 19230
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                        "port": 19231
                    }
                ],
                "subnetworkroutingoptions": {
                    "p2p_mesh_type": "full",
                    "max_in_degree_nodes": 100,
                    "max_out_degree_nodes": 100
                }
            }
            */
            CUBE_LOG_INFO("cube command will run cmd:testaddnetwork");
            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix kad_prefix;
            kad_prefix.xnetwork_id_ = xnetwork_id;
            auto seeds_root = args_root.get_child("seeds");
            std::vector<NodeDetail> seeds;
            for (const auto& item : seeds_root) {
                auto seed_item_root = item.second;
                auto protocol_str = seed_item_root.get<std::string>("protocol");
                auto ip = seed_item_root.get<std::string>("ip");
                auto nid = seed_item_root.get<std::string>("nid");
                auto port = seed_item_root.get<uint16_t>("port");

                uint32_t protocol = NetworkType::kUNKNOW;
                if (protocol_str == "tcp") {
                    protocol = NetworkType::kTCP;
                } else if (protocol_str == "ssl") {
                    protocol = NetworkType::kTLS;
                } else if (protocol_str == "kcp") {
                    protocol = NetworkType::kKCP;
                } else if (protocol_str == "noise_tcp") {
                    protocol = NetworkType::kNOISETCP;
                } else {
                    CUBE_LOG_ERROR("parse json http request failed, invalid protocol:%s", protocol_str.c_str());
                    continue;
                }

                NodeDetail nd{HexDecode(nid), ip, port, protocol};
                seeds.push_back(nd);
            }
            // for other nodes in seeds
            std::stringstream args_ss;
            bp::write_json<bp::ptree>(args_ss, args_root);

            auto subnetwork_routingoptions_root = args_root.get_child("subnetworkroutingoptions");
            SubNetworkRoutingOptions subnet_routing_options;
            subnet_routing_options.p2p_mesh_type_ = subnetwork_routingoptions_root.get<std::string>("p2p_mesh_type");
            subnet_routing_options.max_in_degree_nodes_ =
                subnetwork_routingoptions_root.get<uint32_t>("max_in_degree_nodes");
            subnet_routing_options.max_out_degree_nodes_ =
                subnetwork_routingoptions_root.get<uint32_t>("max_out_degree_nodes");

            auto status = TestAddNetwork(kad_prefix, seeds, subnet_routing_options, args_ss.str());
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

        } else if (cmd == "testremovenetwork") {
            /*
            {
                "xnetwork_id": 1,
                "seeds": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                        "port": 19230
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                        "port": 19231
                    }
                ]
            }
            */
            CUBE_LOG_INFO("cube command will run cmd:testremovenetwork");
            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix kad_prefix;
            kad_prefix.xnetwork_id_ = xnetwork_id;

            auto seeds_root = args_root.get_child("seeds");
            std::vector<NodeDetail> seeds;
            for (const auto& item : seeds_root) {
                auto seed_item_root = item.second;
                auto protocol_str = seed_item_root.get<std::string>("protocol");
                auto ip = seed_item_root.get<std::string>("ip");
                auto nid = seed_item_root.get<std::string>("nid");
                auto port = seed_item_root.get<uint16_t>("port");

                uint32_t protocol = NetworkType::kUNKNOW;
                if (protocol_str == "tcp") {
                    protocol = NetworkType::kTCP;
                } else if (protocol_str == "ssl") {
                    protocol = NetworkType::kTLS;
                } else if (protocol_str == "kcp") {
                    protocol = NetworkType::kKCP;
                } else if (protocol_str == "noise_tcp") {
                    protocol = NetworkType::kNOISETCP;
                } else {
                    CUBE_LOG_ERROR("parse json http request failed, invalid protocol:%s", protocol_str.c_str());
                    continue;
                }

                NodeDetail nd{HexDecode(nid), ip, port, protocol};
                seeds.push_back(nd);
            }
            // for other nodes in seeds
            std::stringstream args_ss;
            bp::write_json<bp::ptree>(args_ss, args_root);

            auto status = TestRemoveNetwork(kad_prefix, seeds, args_ss.str());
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
        } else if (cmd == "sendremotenodenetworkinfo") {
            CUBE_LOG_INFO("cube command will run cmd:sendremotenodenetworkinfo");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto remote_nid = args_root.get<std::string>("remote_nid");
            auto status = SendRemoteNodeNetworkInfo(xnetwork_id, remote_nid);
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
        } else if (cmd == "sendremotenodesptinfo") {
            CUBE_LOG_INFO("cube command will run cmd:sendremotenodesptinfo");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto path_type = args_root.get<uint8_t>("path_type");
            auto remote_nid = args_root.get<std::string>("remote_nid");
            auto status = SendRemoteNodeSptInfo(xnetwork_id, remote_nid, path_type);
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
        } else if (cmd == "sendremotenodenetworkinfo") {
            CUBE_LOG_INFO("cube command will run cmd:sendremotenodenetworkinfo");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            auto remote_nid = args_root.get<std::string>("remote_nid");
            auto status = SendRemoteNodeNetworkInfo(xnetwork_id, remote_nid);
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

        } else if (cmd == "asyncquery") {
            CUBE_LOG_INFO("cube command will run cmd:asyncquery");
            AsyncQuery(res, args_root);
            return true;
        }

    } catch (std::exception& error) {
        CUBE_LOG_WARN("cube command failed, catch exception:%s", error.what());
        return false;
    }

    return false;
}

}  // namespace cubenet
