// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "example/p2p_node/include/p2p_command.h"

#include <algorithm>
#include <thread>
#include <vector>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>
#include <functional>
#include <iostream>
#include <nlohmann/json.hpp>
#include <boost/algorithm/string.hpp>
#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include <consensus/common/consensus_common.h>
#include <consensus/libraries/common/type_define.h>
#include <consensus/libraries/common/conversion.h>
// #include <consensus/libraries/utils/utils.h>
#include <consensus/libraries/wal/wal.h>
#include <consensus/protocol/mytumbler_message_types.h>

#include "pamir/cetina/cetina.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "include/cubenet/routing/neighbor_table_manager.h"
#include "include/cubenet/utils/utils.h"
#include "src/crypto/mycrypto.h"
#include "src/schema/cubenet.ssz.h"
#include "example/p2p_node/include/validator_crypto_manager.h"

namespace cubenet {

using consensus_spec::Seq;

// begin class P2pNodeState

// Calculate packet drop rate within a specific time interval
void P2pNodeState::UpdateDropRateQueue(const uint64_t& timestamp, bool send) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Use 30s as a cycle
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

// Record the owd value corresponding to a timestamp, forming a time list to calculate the average owd within a time range
void P2pNodeState::UpdateOwdQueue(const uint64_t& timestamp, const uint64_t& owd_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    cubenet::OwdItem owd_item{timestamp, owd_ms};
    owd_q_.push_back(owd_item);
    while (owd_q_.size() > keep_max_) {
        owd_q_.pop_front();
    }
}

void P2pNodeState::AddBroadcastStat(uint32_t msg_id, uint32_t now_total_nodes) {
    std::lock_guard<std::mutex> lock(mutex_);
    cubenet::BroadcastItem bc_item;
    bc_item.msg_id_ = msg_id;
    bc_item.total_size_ = now_total_nodes;

    broadcast_msg_list_[msg_id] = bc_item;
}

void P2pNodeState::UpdateBroadcastStat(uint32_t msg_id, uint32_t owd) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto ifind = broadcast_msg_list_.find(msg_id);
    if (ifind == broadcast_msg_list_.end()) {
        std::cout << "UpdateBroadcastStat failed, not found msg_id:" << msg_id << std::endl;
        return;
    }
    ifind->second.Update(owd);
}

void P2pNodeState::PrintStat() {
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

// Query benchmark related metrics: tps and bandwidth
void P2pNodeState::QueryBench(bp::ptree& info) {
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

    CUBE_LOG_INFO("P2pNodeState querybench info ok");
    return;
}

// Calculate unicast delivery rate (inverse is packet drop rate)
void P2pNodeState::QueryCoverageRate(bp::ptree& info) {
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

    CUBE_LOG_INFO("P2pNodeState querycoveragerate info ok");
    return;
}

// Calculate unicast one-way delay (owd)
void P2pNodeState::QueryCoverageLatency(bp::ptree& info) {
    std::unique_lock<std::mutex> lock(mutex_);

    bp::ptree coverage_latency_root;
    for (const auto& item : owd_q_) {
        bp::ptree pitem;
        pitem.put("timestamp", item.timestamp_);
        pitem.put("owd", item.owd_ms_);
        coverage_latency_root.push_back(std::make_pair("", pitem));
    }
    info.put_child("coverage_latency", coverage_latency_root);

    CUBE_LOG_INFO("P2pNodeState querycoveragelatency info ok");
    return;
}

// Calculate broadcast coverage rate; coverage rate at 50ms/100ms/200ms
void P2pNodeState::QueryBroadcastCoverageRate(bp::ptree& info) {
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
    CUBE_LOG_INFO("P2pNodeState querybroadcastcoveragerate info ok");
    return;
}

void P2pNodeState::Reset() {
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

// end class P2pNodeState

// begin class TestLightNet

TestLightNet::TestLightNet() : router_(std::make_shared<TestRouter>()) {}

void TestLightNet::Hello(std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
    auto& req = ctx->Req();
    CUBE_LOG_INFO("=== P2PCommand HandleHttpMessage ===, Method:%s Path:%s Host:%s BodySize:%u",
                  std::string(req.Method()),
                  std::string(req.Path()),
                  req.Host(),
                  req.BodySize());

    std::string name = req.GetQuery("name");
    if (name.empty()) {
        name = "World";
    }
    ctx->Resp().SetHeader("Content-Type", "text/html; charset=utf-8");
    ctx->Resp().Body("<h1>Hello, " + name + "!</h1>");
    ctx->WriteResponse();
}

void TestLightNet::Echo(std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
    auto& req = ctx->Req();
    CUBE_LOG_INFO("=== P2PCommand HandleHttpMessage ===, Method:%s Path:%s Host:%s BodySize:%u",
                  std::string(req.Method()),
                  std::string(req.Path()),
                  req.Host(),
                  req.BodySize());

    std::string body = req.Body();
    ctx->Resp().SetHeader("Content-Type", "application/json; charset=utf-8");
    ctx->Resp().Body("{\"echo\": \"" + body + "\"}");
    ctx->WriteResponse();
}

void TestLightNet::Default(std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
    auto& req = ctx->Req();
    CUBE_LOG_INFO("=== P2PCommand HandleHttpMessage ===, Method:%s Path:%s Host:%s BodySize:%u",
                  std::string(req.Method()),
                  std::string(req.Path()),
                  req.Host(),
                  req.BodySize());

    ctx->Resp().SetHeader("Content-Type", "text/html; charset=utf-8");
    ctx->Resp().Body(R"({
          "status": "ok",
          "message": "Welcome to LightNetwork",
          "routes": {
              "GET /hello": "Get hello message",
              "POST /echo": "Echo the request body"
          }
      })");
    ctx->WriteResponse();
}

void TestLightNet::HandleHttpMessage(std::shared_ptr<cubenet::lightnet::HttpLightContext> http_light_context) {
    auto& req = http_light_context->Req();

    std::cout << "=== HandleHttpMessage ===" << std::endl;
    std::cout << "Method : " << std::string(req.Method()) << std::endl;
    std::cout << "Path   : " << std::string(req.Path()) << std::endl;
    std::cout << "Host   : " << req.Host() << std::endl;
    std::cout << "BodySize: " << req.BodySize() << std::endl;
    router_->Handle(http_light_context);
}

void TestLightNet::HandleWsMessage(std::shared_ptr<cubenet::lightnet::WsLightContext> ws_light_context) {
    std::cout << "=== HandleWsMessage ===" << std::endl;
    std::cout << "is_text:" << ws_light_context->is_text_ << std::endl;
    std::cout << "is_final:" << ws_light_context->is_final_ << std::endl;
    std::string data = ws_light_context->current_message_;
    std::cout << "data:" << data << std::endl;

    if (data == "hello") {
        std::string response = "hello world";
        ws_light_context->SendBinary(response);
    } else {
        ws_light_context->SendBinary(data);
    }
}

bool TestLightNet::Init() {
    router_->GET("/", std::bind(&TestLightNet::Default, this, std::placeholders::_1));
    router_->POST("/", std::bind(&TestLightNet::Default, this, std::placeholders::_1));
    router_->GET("/hello", std::bind(&TestLightNet::Hello, this, std::placeholders::_1));
    router_->GET("/hello?name=smaug", std::bind(&TestLightNet::Hello, this, std::placeholders::_1));
    router_->POST("/echo", std::bind(&TestLightNet::Echo, this, std::placeholders::_1));
    return true;
}

// end class TestLightNet

// begin class P2PCommand

// P2PCommand::P2PCommand() {}

P2PCommand::P2PCommand(CmdCallback& callbacks,
                       std::map<std::string, std::weak_ptr<P2pNetworkImpl>>& network_map,
                       std::map<std::string, std::shared_ptr<lightnet::LightNetwork>>& lightnet_map)
        : callbacks_(callbacks),
          network_map_(network_map),
          lightnet_map_(lightnet_map),
          test_lightnet_(std::make_shared<TestLightNet>()) {}

bool P2PCommand::Initialize() {
    auto handle_message_callback =
        [this](const KadKeyPrefix& kadkey_prefix, const bytes& src_nid, std::shared_ptr<bytes> raw_data) {
            HandleCmdMessage(kadkey_prefix, src_nid, raw_data);
        };
    callbacks_[kCubeTestCmdMsg] = handle_message_callback;

    p2p_stat_ = std::make_shared<P2pNodeState>();
    test_lightnet_->Init();
    return true;
}

bool P2PCommand::Startup() {
    OnTimerPrintStat();
    return true;
}

bool P2PCommand::Shutdown() {
    stop_.store(true);
    msg_queue_.stop();
    for (auto& thread : send_message_worker_) {
        thread.join();
    }
    mytumbler_propose_thread_->join();
    return true;
}

bool P2PCommand::BroadcastAdminMessage(std::string p2p_network,
                                       KadKeyPrefix kad_prefix,
                                       const std::string& msg,
                                       uint32_t msg_type,
                                       uint32_t msg_id) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    auto host_addr = p2p_net->global_host_->GetNid();
    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = std::string("");
    admin_message.msg = msg;
    admin_message.msg_type = msg_type;
    admin_message.p2p_network = p2p_network;
    // add timestamp to last 8 bytes
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    admin_message.timestamp = timestamp;
    admin_message.is_broadcast = 1;
    if (msg_id == 0) {
        msg_id = TestMsgIdIns.Id();
    }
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
        CUBE_LOG_WARN("Don't find root_rt!");
        return false;
    }

    // including self
    auto total_nodes_size = root_rt->GetAllNetNodeSize();

    p2p_stat_->AddBroadcastStat(msg_id, total_nodes_size);

    std::vector<bytes> address_list;
    auto status = p2p_net->BroadcastMessage(kad_prefix, ss_bytes, 0, address_list, kCubeTestCmdMsg);
    if (status == CubeErrorCode::kSuccess) {
        // std::cout << "broadcast msg:" << msg_id << " ok" << std::endl;
        CUBE_LOG_INFO("broadcast msg:%u ok", msg_id);
        return true;
    }
    return false;
}

bool P2PCommand::GetStopChainPropasalFlow() {
    return stop_chain_propasal_flow_;
}

void P2PCommand::SetStopChainPropasalFlow(bool status) {
    stop_chain_propasal_flow_.store(status);
}

void P2PCommand::SetSyncBlockHeightStatus(bool status) {
    sync_block_height_.store(false);
}

void P2PCommand::WaitChainPropasalFlowStart() {
    while (stop_chain_propasal_flow_ || sync_block_height_) {
        CUBE_LOG_DEBUG("WaitChainPropasalFlowStart ");
        std::this_thread::sleep_for(std::chrono::milliseconds(DEFAULT_WAIT_START_PROPOSAL_INTERVAL));
    }
}

void P2PCommand::PrepareValidatorsAndExecutor(const consensus_spec::NodeId& my_id, const uint64_t last_stable_block) {
    auto nid_list_hex = GetChainConsensusNodes();
    if (nid_list_hex.size() <= 1) {
        CUBE_LOG_WARN("No consensus peer!");
        return;
    }
    std::vector<consensus_spec::NodeId> consensus_ids;
    for (const auto& nid : nid_list_hex) {
        consensus_spec::NodeId consensus_id = HexDecode(nid);
        consensus_ids.push_back(consensus_id);
    }
    validator_crypto_manager_.PrepareNodes(my_id, consensus_ids);

    chain_executor_ = std::make_unique<ChainExecutor>(
        validator_crypto_manager_.my_id_,
        &validator_crypto_manager_,
        [this](const uint64_t seq, const std::string& block_checkpoints) {
            Guard lock(engine_mutex_);
            if (base_engine_) {
                // sign_sequence_callback_
                base_engine_->UpdateFinishedSequence(seq, {block_checkpoints});
            }
        },
        [this](uint64_t seq, uint64_t timestamp, std::string hash, bool epoch_end, bool is_synced) {
            // stable_block_callback_
            this->ExecutorAppendStableBlock(seq, timestamp, hash, epoch_end, is_synced);
        },
        last_stable_block,  // last consensus seq
        last_stable_block);
}

void P2PCommand::CreateWALStorage(const std::string& db_path) {
    if (local_storage_) {
        return;
    }
    std::string createcommand = "mkdir -p " + db_path;
    std::ignore = system(createcommand.c_str());
    consensus_spec::wal::Option option;
    option.path_ = db_path;
    local_storage_ = std::make_shared<consensus_spec::wal::WalLocalStorage>(option);
}

bool P2PCommand::CreateMyTumblerEngineBase(const consensus_spec::NodeId& my_id,
                                           const uint64_t last_stable_block,
                                           const uint64_t last_stable_ts) {
    Guard lock(engine_mutex_);
    uint64_t latest_consensused_seq = last_stable_block;
    uint64_t latest_timestamp = last_stable_ts;
    bool is_epoch_end = false;
    // <Seq, timestamp|is_epoch_end>
    std::pair<uint64_t, std::string> ret = local_storage_->GetLatestRawInfo();
    if (ret.first == 0 || ret.second.empty()) {
        CUBE_LOG_ERROR(
            "consensus cannot get latest consensused seq from db. Please ignore this error for "
            "the first time to run consensus");
    } else {
        if (ret.first >= latest_consensused_seq) {
            auto* ptr = reinterpret_cast<const uint8_t*>(ret.second.data());
            uint64_t read_timestamp = cubenet::Readu64_be(bytes(ptr, ptr + 8));
            ptr += 8;
            uint8_t last_is_epoch_end = *ptr;
            if (ret.first > last_stable_block) {
                CUBE_LOG_INFO("consensus local wal found higher last_store_seq %llu than last_written %llu",
                              ret.first,
                              last_stable_block);
                latest_consensused_seq = ret.first;
                latest_timestamp = read_timestamp;
                is_epoch_end = bool(last_is_epoch_end);
            } else {
                // equal, but in case timestamp differs
                if (read_timestamp > latest_timestamp) {
                    CUBE_LOG_ERROR("consensus local wal found greater timestamp %llu than last_written %llu",
                                   read_timestamp,
                                   latest_timestamp);
                    latest_timestamp = read_timestamp;
                }
            }
        }
    }
    last_raw_seq_.store(latest_consensused_seq);
    last_raw_timestamp_.store(latest_timestamp);
    last_stable_seq_.store(last_stable_block);
    CUBE_LOG_INFO("last_raw_seq is %llu, last_stable_seq is %llu, last_timestamp is %llu, is_epoch_end %d",
                  latest_consensused_seq,
                  last_stable_block,
                  latest_timestamp,
                  is_epoch_end);

    // if (base_engine_ != nullptr) {
    //     ++epoch_number_;
    // } else {
    //     epoch_number_ = 0;
    // }
    epoch_number_ = last_stable_block / EPOCH_INTERVAL;

    consensus_spec::MyTumblerConfig cc(10,  // consensus_window_
                                       (size_t)validator_crypto_manager_.peer_balance_map_->size(),  // threads_
                                       10,                                                           // batch_size_
                                       true,   // enable_pace_keeping_
                                       1000,   // pace_keeping_interval_
                                       20000,  // reliable_channel_resend_timeout_
                                       5000,   // reliable_channel_resend_interval_
                                       100,    // broadcast_proof_interval_
                                       true,   // enable_scalable_mytumbler_
                                       20,     // proposer_shuffle_window_
                                       true);  // need_persist_message_
    // epoch_start_timestamp_ = std::chrono::duration_cast<std::chrono::milliseconds>(
    //                              std::chrono::system_clock::now().time_since_epoch())
    //                              .count();
    epoch_already_finished_.store(false);
    base_engine_ = std::make_unique<consensus_spec::MyTumblerEngineBase>();
    base_engine_->InitCryptoFunc(
        [](const std::string& data) {
            return cubenet::mycrypto::Digester::Digest(data).asString();
        },
        validator_crypto_manager_.ecc_signer_,
        validator_crypto_manager_.aggregator_);
    consensus_spec::SendFunc send_f = [this](const consensus_spec::NodeId& node, const consensus_spec::MessagePtr msg) {
        msg_queue_.push(std::make_pair(node, msg));
    };
    consensus_spec::BroadcastFunc broadcast_f = [this](const consensus_spec::MessagePtr msg) {
        msg_queue_.push(std::make_pair("", msg));
    };
    consensus_spec::CheckProposalValidityFunc check_proposal_validity_f =
        [this](consensus_spec::Seq seq_number,
               const consensus_spec::NodeId& node_id,
               const std::pair<uint32_t, uint32_t> index_epoch,
               std::shared_ptr<consensus_spec::ABuffer> proposal_buf) {
            return this->CheckProposalValidityTh(seq_number, node_id, index_epoch, proposal_buf);
        };
    consensus_spec::ConsensusFinishCallbackFunc consensus_finish_callback_f =
        [this](consensus_spec::Seq seq,
               uint64_t timestamp,
               std::string random_seed,
               std::vector<consensus_spec::ssz_types::VoteStatus>& all_vote_status) {
            return this->HandleConsensusResult(seq, timestamp, random_seed, all_vote_status);
        };
    consensus_spec::HandleBlockProofFunc handle_block_proof_f =
        [this](std::vector<consensus_spec::BlockProofBuffer> stable_proofs,
               std::vector<consensus_spec::BlockProofBuffer> checkpoints) {
            this->HandleProofMessage(std::move(checkpoints));
        };

    // std::map<consensus_spec::Seq, std::set<consensus_spec::NodeId>> init_proposers;
    // for (const auto& id : *(validator_crypto_manager_.peer_balance_map_)) {
    //     init_proposers[1].emplace(id.first);
    // }
    // proposers:
    std::map<consensus_spec::Seq, std::set<consensus_spec::NodeId>> next_proposers;
    uint64_t propose_window_begin = (last_stable_seq_ / PROPOSE_INTERVAL) * PROPOSE_INTERVAL;
    if (propose_window_begin > 0) {
        next_proposers[propose_window_begin] =
            ValidatorCryptoManager::SampleProposers(propose_window_begin - PROPOSE_INTERVAL,
                                                    MAX_PROPOSER_LIMIT,
                                                    *(validator_crypto_manager_.peer_balance_map_));
        next_proposers[propose_window_begin + PROPOSE_INTERVAL] =
            ValidatorCryptoManager::SampleProposers(propose_window_begin,
                                                    MAX_PROPOSER_LIMIT,
                                                    *(validator_crypto_manager_.peer_balance_map_));
    } else {
        propose_window_begin = 0;
        next_proposers[0] = ValidatorCryptoManager::SampleProposers(0,
                                                                    MAX_PROPOSER_LIMIT,
                                                                    *(validator_crypto_manager_.peer_balance_map_));
        next_proposers[PROPOSE_INTERVAL] =
            ValidatorCryptoManager::SampleProposers(0,
                                                    MAX_PROPOSER_LIMIT,
                                                    *(validator_crypto_manager_.peer_balance_map_));
    }
    if (!base_engine_->Configure(spec_version_,
                                 epoch_number_,
                                 validator_crypto_manager_.my_id_,
                                 validator_crypto_manager_.peer_pubkey_map_,
                                 validator_crypto_manager_.peer_balance_map_,
                                 cc,
                                 last_raw_seq_.load(),
                                 last_raw_timestamp_.load(),
                                 last_stable_seq_.load(),
                                 is_epoch_end,
                                 next_proposers,
                                 local_storage_,
                                 send_f,
                                 broadcast_f,
                                 check_proposal_validity_f,
                                 consensus_finish_callback_f,
                                 handle_block_proof_f)) {
        CUBE_LOG_ERROR("fail to config mytumbler engine base");
        return false;
    }
    return true;
}

void P2PCommand::ReadConsensusResult(
    const uint64_t& begin,
    const uint64_t& end,
    std::map<uint64_t, std::pair<types::ConsensusResult, std::string>>& consensus_results_and_hash) {
    for (Seq seq_number = begin; seq_number <= end; ++seq_number) {
        std::vector<std::string> data;
        local_storage_->GetEntries(seq_number, consensus_spec::wal::WAL_ENTRY_TYPE_CONSENSUS_RESULT, data);
        if (data.size() != 1) {
            CUBE_LOG_WARN("cannot read consensus result in wal, may be is synced");
            // consensus_results_and_hash[seq_number] = std::nullopt;
            abort();
        }
        std::string result_hash = cubenet::mycrypto::Digester::Digest(data[0]).asString();
        bytes raw_seq_value = consensus_spec::toBytes(data[0]);
        types::ConsensusResult consensus_result;
        ssz::Buffer buf{raw_seq_value.data(), raw_seq_value.size()};
        auto ob_view = ssz::SSZObjectView<types::ConsensusResult>(buf);
        if (ob_view.Verify(spec_version_) == ssz::SSZError::OK
            && ob_view.Unpack(consensus_result, spec_version_) == ssz::SSZError::OK) {
            consensus_results_and_hash[seq_number] =
                std::make_pair(std::move(consensus_result), std::move(result_hash));
        } else {
            CUBE_LOG_ERROR("cannot decode consensus result for seq %llu", seq_number);
            abort();
        }
    }
}

consensus_spec::bytes encode_message(const consensus_spec::MessagePtr msg, uint16_t version = 0) {
    size_t raw_data_size = ssz::SSZObjectView<consensus_spec::ssz_types::ConsensusMessage>::PackedSize(*msg, version);
    consensus_spec::bytes raw_data(raw_data_size);
    ssz::Buffer buf{raw_data.data(), raw_data_size};
    auto msg_view = ssz::SSZObjectView<consensus_spec::ssz_types::ConsensusMessage>(buf);
    msg_view.Pack(*msg, version);
    return raw_data;
}

consensus_spec::MessagePtr decode_message(consensus_spec::bytes&& data, uint16_t version = 0) {
    ssz::Buffer buffer{&data[0], data.size()};
    ssz::SSZObjectView<consensus_spec::ssz_types::ConsensusMessage> msg_view{buffer};
    auto err = msg_view.Verify(version);
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("msg view verify fail, err_type: %u", static_cast<int>(err));
        return nullptr;
    }
    consensus_spec::MessagePtr msg_data = std::make_shared<consensus_spec::ssz_types::ConsensusMessage>();
    err = msg_view.Unpack(*msg_data, version);
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("msg view unpack fail, err_type: %u", static_cast<int>(err));
        return nullptr;
    }
    return msg_data;
}

void P2PCommand::SendConsensusMessage(const consensus_spec::NodeId& node, const consensus_spec::MessagePtr msg) {
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;
    uint32_t msg_type;
    if (!GetConsensusMsgType(msg, msg_type)) {
        CUBE_LOG_ERROR("get consensus msg type fail");
        return;
    }
    std::string msg_str = cubenet::asString(encode_message(msg, spec_version_));
    CUBE_LOG_DEBUG("before send consensus msg, msg_type: %u", msg_type);
    auto task_id = std::to_string(0);
    bool status = SendUnicastMsg(DEFAULT_P2P_NETWORK_NAME,
                                 node,
                                 kad_prefix,
                                 0,
                                 msg_str,
                                 msg_type,
                                 NetworkPriority::kLEVEL3,
                                 task_id);
    if (!status) {
        // CUBE_LOG_ERROR("send unicast msg fail");
    }
    CUBE_LOG_DEBUG("after send consensus msg, msg_type: %u", msg_type);
}

void P2PCommand::BroadcastConsensusMessage(const consensus_spec::MessagePtr msg) {
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;
    uint32_t msg_type;
    if (!GetConsensusMsgType(msg, msg_type)) {
        CUBE_LOG_ERROR("get consensus msg type fail");
        return;
    }
    consensus_spec::MessageGenericInfo msg_info;
    if (!consensus_spec::GetMessageInfo(msg, msg_info)) {
        CUBE_LOG_ERROR("get consensus message info fail");
        return;
    }
    std::string msg_str = cubenet::asString(encode_message(msg, spec_version_));
    auto msg_id = TestMsgIdIns.Id();
    CUBE_LOG_DEBUG("before broadcast consensus msg, msg_type: %u, seq: %llu, msg_id: %u",
                   msg_type,
                   msg_info.seq_,
                   msg_id);
    auto task_id = std::to_string(msg_id);
    bool status = SendBroadcastMsg(DEFAULT_P2P_NETWORK_NAME,
                                   kad_prefix,
                                   msg_str,
                                   NetworkPriority::kLEVEL3,
                                   msg_type,
                                   task_id,
                                   msg_id);
    if (!status) {
        // CUBE_LOG_ERROR("send broadcast msg fail");
    }
    CUBE_LOG_DEBUG("after broadcast consensus msg, msg_type: %u, seq: %u, msg_id: %u", msg_type, msg_info.seq_, msg_id);
}

bool P2PCommand::GetConsensusMsgType(const consensus_spec::MessagePtr msg, uint32_t& msg_type) {
    if (msg == nullptr) {
        return false;
    }
    bool is_ok = false;
    switch (msg->Index()) {
        case consensus_spec::ConsensusMessageType::ValMessage: {
            msg_type = KTestValMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::BvalMessage: {
            msg_type = KTestBvalMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::AggregatedBvalMessage: {
            msg_type = KTestAggregatedBvalMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::PromMessage: {
            msg_type = KTestPromMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::AuxMessage: {
            msg_type = KTestAuxMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::AggregatedMainVoteMessage: {
            msg_type = KTestAggregatedMainVoteMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::ValReceiptMessage: {
            msg_type = KTestValReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::BvalReceiptMessage: {
            msg_type = KTestBvalReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::AggregatedBvalReceiptMessage: {
            msg_type = KTestAggregatedBvalReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::PromReceiptMessage: {
            msg_type = KTestPromReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::AuxReceiptMessage: {
            msg_type = KTestAuxReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::AggregatedMainVoteReceiptMessage: {
            msg_type = KTestAggregatedMainVoteReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::PassMessage: {
            msg_type = KTestPassMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::PassReceiptMessage: {
            msg_type = KTestPassReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::SkipMessage: {
            msg_type = KTestSkipMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::SkipReceiptMessage: {
            msg_type = KTestSkipReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::ForwardSkipMessage: {
            msg_type = KTestForwardSkipMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::ForwardSkipReceiptMessage: {
            msg_type = KTestForwardSkipReceiptMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::RequestProposalMessage: {
            msg_type = KTestRequestProposalMessage;
            is_ok = true;
            break;
        }
        case consensus_spec::ConsensusMessageType::ResponseProposalMessage: {
            msg_type = KTestResponseProposalMessage;
            is_ok = true;
            break;
        }
        default: {
            CUBE_LOG_ERROR("Invalid consensus msg type");
            break;
        }
    }
    return is_ok;
}

std::pair<bool, std::map<consensus_spec::wal::EntryType, std::vector<bytes>>> P2PCommand::HandleConsensusResult(
    consensus_spec::Seq seq,
    uint64_t timestamp,
    std::string random_seed,
    std::vector<consensus_spec::ssz_types::VoteStatus>& all_vote_status) {
    types::ConsensusResult consensus_result;
    consensus_result.seq_number = seq;
    consensus_result.timestamp = timestamp;
    consensus_result.random_seed = consensus_spec::toBytes(random_seed);
    consensus_result.is_epoch_end = IsEpochEnd(seq);
    for (auto& vote_status : all_vote_status) {
        if (vote_status.is_consensused) {
            consensus_result.proposals.PushBack(vote_status.proposal);
        }
    }
    std::stable_sort(consensus_result.proposals.Acquire().begin(),
                     consensus_result.proposals.Acquire().end(),
                     [](const std::shared_ptr<consensus_spec::ssz_types::Proposal> a,
                        const std::shared_ptr<consensus_spec::ssz_types::Proposal> b) {
                         return a->timestamp < b->timestamp;
                     });
    consensus_result.is_synced = 0;
    SetLastRawSequence(seq, timestamp);
    // bool is_epoch_end = consensus_result.is_epoch_end;
    // if (is_epoch_end) {
    //     epoch_already_finished_.store(true);
    // }

    auto to_append = GeneratePersistentRawSequenceData(consensus_result);
    std::string result_hash = cubenet::mycrypto::Digester::Digest(
                                  to_append[consensus_spec::wal::EntryType::WAL_ENTRY_TYPE_CONSENSUS_RESULT][0])
                                  .asString();
    CUBE_LOG_INFO("consensus result is epoch end: %u, hash %s",
                  consensus_result.is_epoch_end,
                  HexEncode(result_hash).c_str());
    chain_executor_->PutConsensusResult(seq, consensus_result, result_hash);
    return std::make_pair(consensus_result.is_epoch_end, std::move(to_append));
}

std::map<consensus_spec::wal::EntryType, std::vector<bytes>> P2PCommand::GeneratePersistentRawSequenceData(
    const types::ConsensusResult& consensus_result) {
    std::map<consensus_spec::wal::EntryType, std::vector<bytes>> to_append;
    bytes value;
    cubenet::Writeu64_be(consensus_result.timestamp, value);
    value.push_back(consensus_result.is_epoch_end);
    to_append[consensus_spec::wal::EntryType::WAL_ENTRY_TYPE_TIMESTAMP].emplace_back(std::move(value));

    bytes result;
    size_t pack_size = ssz::SSZObjectView<types::ConsensusResult>::PackedSize(consensus_result, 0);
    bytes buffer(pack_size);
    ssz::Buffer buf{buffer.data(), pack_size};
    auto ob_view = ssz::SSZObjectView<types::ConsensusResult>(buf);
    ob_view.Pack(consensus_result, 0);

    result.reserve(pack_size);
    result.insert(result.end(), buffer.data(), buffer.data() + pack_size);
    to_append[consensus_spec::wal::EntryType::WAL_ENTRY_TYPE_CONSENSUS_RESULT].emplace_back(std::move(result));
    return to_append;
}

bool P2PCommand::CheckProposalValidityTh(consensus_spec::Seq seq_number,
                                         const consensus_spec::NodeId& node_id,
                                         const std::pair<uint32_t, uint32_t> index_epoch,
                                         std::shared_ptr<consensus_spec::ABuffer> proposal_buf) {
    auto check_proposal_validity = [this, seq_number, node_id, index_epoch, proposal_buf]() {
        SetCurrentThreadName("cube_proposal");
        if (proposal_buf->Size() == 0) {
            CUBE_LOG_DEBUG("empty proposal check sanity success");
            base_engine_->CheckSanityDone(seq_number, node_id, index_epoch, std::nullopt);
            return;
        }
        // auto tx_id = GetTransactionId((*proposal_buf).ToString());
        auto tx_id = (*proposal_buf).ToString();
        CUBE_LOG_DEBUG("CheckProposalValidityTh tx_id:%s", tx_id.c_str());
        if (tx_id.substr(0, 7) == "default") {
            CUBE_LOG_DEBUG("check default tx_id[%s]", tx_id.c_str());
            base_engine_->CheckSanityDone(seq_number, node_id, index_epoch, std::nullopt);
            proposal_cache_.erase(tx_id);
            return;
        }
        if (proposal_cache_.exists(tx_id)) {
            CUBE_LOG_DEBUG("find current tx_id[%s] in proposal_cache_.", tx_id.c_str());
            base_engine_->CheckSanityDone(seq_number, node_id, index_epoch, std::nullopt);
            CUBE_LOG_DEBUG("proposal_cache_ erase [%s]", tx_id.c_str());
            proposal_cache_.erase(tx_id);
        } else {
            CUBE_LOG_DEBUG("current tx_id[%s] not in proposal_cache_, start fetch transaction from %s",
                           tx_id.c_str(),
                           HexEncode(node_id).c_str());
            pending_proposal_cache_.put(tx_id, PendingProposal(seq_number, node_id, index_epoch));
            cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
            kad_prefix.xnetwork_id_ = 1;
            SendUnicastMsg(DEFAULT_P2P_NETWORK_NAME,
                           node_id,
                           kad_prefix,
                           0,
                           tx_id,
                           KTestFetchTransactionReq,
                           NetworkPriority::kLEVEL3,
                           tx_id);
            CETINA_COUNTER_INC(K_P2P_NODE_NODE_TRANSACTION_NOT_FOUND_NUM);
            CETINA_COUNTER_INC(K_P2P_NODE_FETCH_TRANSACTION_REQ_NUM);
        }
    };
    auto th = std::thread(check_proposal_validity);
    th.detach();
    return true;
}

void P2PCommand::HandleProofMessage(std::vector<consensus_spec::BlockProofBuffer> proof_message) {
    chain_executor_->HandleExecutionProof(proof_message);
}

std::pair<P2PCommand::ProposeState, consensus_spec::Seq> P2PCommand::GetProposeStateAndLastFailedSeq() {
    Guard lock(engine_mutex_);
    if (base_engine_ == nullptr) {
        CUBE_LOG_ERROR("mytumbler engine is not available");
        return {ProposeState::PROPOSE_STATE_NO_ENGINE, 0};
    }
    if (epoch_already_finished_) {
        return {ProposeState::PROPOSE_STATE_EPOCH_END, 0};
    }
    auto result = base_engine_->CanPropose();
    switch (result.first) {
        case consensus_spec::MyTumblerProposeState::PROPOSE_FAILED_EPOCH_END: {
            return std::make_pair(ProposeState::PROPOSE_STATE_EPOCH_END, 0);
        }
        case consensus_spec::MyTumblerProposeState::PROPOSE_FAILED_WINDOW_FULL: {
            return std::make_pair(ProposeState::PROPOSE_STATE_WINDOW_BUSY, 0);
        }
        case consensus_spec::MyTumblerProposeState::PROPOSE_FAILED_IN_CONSENSUS: {
            return std::make_pair(ProposeState::PROPOSE_STATE_IN_CONSENSUS, 0);
        }
        case consensus_spec::MyTumblerProposeState::PROPOSE_FAILED_NOT_PROPOSER: {
            return std::make_pair(ProposeState::PROPOSE_STATE_NOT_PROPOSER, 0);
        }
        case consensus_spec::MyTumblerProposeState::PROPOSE_READY: {
            return std::make_pair(ProposeState::PROPOSE_STATE_IS_READY, result.second);
        }
        default:
            return std::make_pair(ProposeState::PROPOSE_STATE_UNKNOWN, 0);
    }
}

void P2PCommand::PrepareMyTumblerProposeTh() {
    auto mytumbler_propose = [this]() {
        SetCurrentThreadName("cube_mytumbler");
        std::this_thread::sleep_for(std::chrono::milliseconds(100000));
        {
            Guard lock(engine_mutex_);
            if (base_engine_ != nullptr) {
                base_engine_->Start();
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10000));
        uint32_t proposal_circle_interval;
        // uint32_t current_block_height;
        {
            std::lock_guard<std::mutex> lock(chain_data_mutex_);
            auto chain_data_info = GetChainData();
            // current_block_height = chain_data_info["block_info"]["current_block_height"].get<uint32_t>();
            proposal_circle_interval = chain_data_info["meta"]["proposal"]["circle_interval"].get<uint32_t>();
        }
        while (!stop_) {
            std::string pending_proposal = "";
            bool propose_success = false;
            try {
                std::this_thread::sleep_for(std::chrono::milliseconds(proposal_circle_interval));

                cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
                kad_prefix.xnetwork_id_ = 1;

                auto p2p_net = network_map_.find(std::string(DEFAULT_P2P_NETWORK_NAME))->second.lock();
                if (!p2p_net) {
                    CUBE_LOG_INFO("p2p network don't find.");
                    continue;
                }

                auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
                if (!root_rt) {
                    CUBE_LOG_INFO("root_rt don't find.");
                    continue;
                }

                auto host_addr = HexEncode(p2p_net->global_host_->GetNid());
                CUBE_LOG_DEBUG("current host_addr: %s", host_addr.c_str());
                auto chaindata_consensus_nodes = GetChainConsensusNodeMap();
                CUBE_LOG_INFO("QueryNeighborsInfo get %zu neighbors back", chaindata_consensus_nodes.size());
                if (chaindata_consensus_nodes.find(host_addr) == chaindata_consensus_nodes.end()) {
                    CUBE_LOG_DEBUG("I'm not the proposer node, my_id_hex: %s", host_addr);
                    continue;
                }

                auto result = GetProposeStateAndLastFailedSeq();
                switch (result.first) {
                    case ProposeState::PROPOSE_STATE_IS_READY: {
                        chaindata_consensus_nodes_ = std::vector<std::string>();
                        for (auto& node_info : chaindata_consensus_nodes) {
                            chaindata_consensus_nodes_.push_back(node_info.first);
                        }
                        // chaindata_consensus_nodes_ = GetChainConsensusNodes();
                        // CUBE_LOG_INFO("QueryNeighborsInfo get %u neighbors back", chaindata_consensus_nodes_.size());
                        // std::sort(chaindata_consensus_nodes_.begin(), chaindata_consensus_nodes_.end());
                        // size_t mod = chaindata_consensus_nodes_.size();

                        std::string key = pending_proposal;
                        uint8_t val;
                        if (key.empty()) {
                            int retry = 0;
                            bool pop_status = false;
                            while (retry < 10) {
                                if (!transaction_msg_cache_new_.pop(key, val)) {
                                    retry++;
                                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                                } else {
                                    pop_status = true;
                                    pending_proposal = key;
                                    break;
                                }
                            }
                            if (!pop_status) {
                                // empty proposal
                                key = "";
                                // CUBE_LOG_DEBUG("transaction_msg_cache_ is empty");
                                // break;

                                // propose default tx
                                // default_tx_id_++;
                                // key = "default_" + host_addr + "_" + std::to_string(default_tx_id_);
                                // CUBE_LOG_DEBUG("host_addr: %s, default_tx_id: %s", host_addr, key.c_str());
                            } else {
                                // std::hash<std::string> hasher;
                                // size_t hash_value = hasher(key);
                                // size_t nid_index = hash_value % mod;
                                // CUBE_LOG_DEBUG("host_addr: %s, tx_id: %s, status: %u,
                                // chaindata_consensus_nodes_[nid_index]: %s", host_addr, key.c_str(), val,
                                // chaindata_consensus_nodes_[nid_index].c_str());
                                // if(chaindata_consensus_nodes_[nid_index] != host_addr){
                                //     CUBE_LOG_DEBUG("proposal node is not me");
                                //     proposal_cache_.put(key, 0);
                                //     continue;
                                // }
                            }
                        }
                        bool propose_success = Proposing(proposal_circle_interval, key);
                        if (propose_success) {
                            CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_new_.size());
                        }
                    }
                    case ProposeState::PROPOSE_STATE_NO_ENGINE: {
                        CUBE_LOG_DEBUG("No MyTumbler Engine");
                        break;
                    }
                    default: {
                        CUBE_LOG_INFO("Get Propose Txs waiting %d", result.first);
                        break;
                    }
                }  // end switch GetProposeStateAndLastFailedSeq result
            } catch (std::exception& error) {
                CUBE_LOG_WARN("handle transaction req msg, catch exception:%s", error.what());
            }
            if (!propose_success) {
                pending_proposal.clear();
            }
        }
    };
    mytumbler_propose_thread_ = std::make_unique<std::thread>(mytumbler_propose);
    CUBE_LOG_DEBUG("mytumbler propose thread is running.");
}

bool P2PCommand::Proposing(uint32_t proposal_circle_interval, std::string tx_id) {
    Guard lock(engine_mutex_);
    if (base_engine_ == nullptr) {
        CUBE_LOG_ERROR("no mytumbler engine base");
        return false;
    }
    CUBE_LOG_INFO("start consensus, msg:%s", tx_id.c_str());
    auto ts = GetCurrentSequenceTimestamp();
    std::promise<std::pair<consensus_spec::MyTumblerProposeState, consensus_spec::Seq>> prom;
    auto future = prom.get_future();
    base_engine_->Propose(consensus_spec::toBytes(tx_id), tx_id.empty(), ts, &prom);
    auto state = future.get();
    switch (state.first) {
        case consensus_spec::MyTumblerProposeState::PROPOSE_SUCCESS: {
            if (!tx_id.empty()) {
                proposal_cache_.put(tx_id, 0);
            }
            CUBE_LOG_INFO("proposing tx succeed, is empty: %u", tx_id.empty());
            return true;
        }
        default:
            CUBE_LOG_WARN("proposing tx failed, state: %u", state.first);
    }
    return false;
}

std::string P2PCommand::CreateTransaction(const std::string& tx_id, bool real_tx) {
    std::string tx_str;
    uint32_t tx_id_size = tx_id.size();
    cubenet::Writeu32_be(tx_id_size, tx_str);
    tx_str.append(tx_id);
    if (real_tx) {
        tx_str.append(RandomString(ProposalMsgSize));
    }
    return tx_str;
}

std::string P2PCommand::GetTransactionId(const std::string& tx_str) {
    uint32_t tx_id_size = cubenet::Readu32_be(tx_str);
    std::string tx_id = tx_str.substr(4, tx_id_size);
    return tx_id;
}

bool P2PCommand::SetLastStableSequence(const consensus_spec::Seq number) {
    Guard lock(lock_);
    if (number == last_stable_seq_ + 1) {
        last_stable_seq_ = number;
        return true;
    }
    return false;
}

void P2PCommand::SetLastRawSequence(const consensus_spec::Seq number, const uint64_t timestamp) {
    Guard lock(lock_);
    if (number > last_raw_seq_ || (number == last_raw_seq_ && timestamp > last_raw_timestamp_)) {
        last_raw_seq_ = number;
        last_raw_timestamp_ = timestamp;
    }
}

uint64_t P2PCommand::GetLastSequenceTimestamp() {
    Guard lock(lock_);
    return last_raw_timestamp_.load();
}

uint64_t P2PCommand::GetCurrentSequenceTimestamp() {
    uint64_t timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();

    uint64_t last_timestamp = GetLastSequenceTimestamp();
    if (last_timestamp >= timestamp) {
        timestamp = last_timestamp + 1;
    }
    return timestamp;
}

void P2PCommand::HandleTransactionReqMsgTh() {
    auto handle_transaction_req_msg = [this]() {
        SetCurrentThreadName("cube_tx_req");
        while (true) {
            try {
                {
                    std::lock_guard<std::mutex> lock(chain_data_mutex_);
                    auto chain_data_info = GetChainData();
                    auto proposal_circle_interval =
                        chain_data_info["meta"]["proposal"]["circle_interval"].get<uint32_t>();
                    std::this_thread::sleep_for(std::chrono::milliseconds(proposal_circle_interval));
                }
                cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
                kad_prefix.xnetwork_id_ = 1;

                auto p2p_net = network_map_.find(std::string(DEFAULT_P2P_NETWORK_NAME))->second.lock();
                if (!p2p_net) {
                    CUBE_LOG_INFO("p2p network don't find.");
                    continue;
                }

                auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
                if (!root_rt) {
                    CUBE_LOG_INFO("root_rt don't find.");
                    continue;
                }

                auto host_addr = HexEncode(p2p_net->global_host_->GetNid());
                CUBE_LOG_DEBUG("current host_addr: %s", host_addr.c_str());

                std::map<std::string, uint8_t> transaction_msg_map_copy;
                for (int i = 0; i < 50; ++i) {
                    std::string key;
                    uint8_t val;
                    auto pop_status = transaction_msg_cache_.pop(key, val);
                    if (!pop_status) {
                        CUBE_LOG_DEBUG("transaction_msg_cache_ is empty");
                        break;
                    }
                    transaction_msg_map_copy[key] = val;
                }
                CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_.size());

                /*
                {
                    std::lock_guard<std::mutex> lock(transaction_mutex_);
                    for (const auto& pair : transaction_msg_map_) {
                        transaction_msg_map_copy[pair.first] = pair.second;
                    }
                }

                 */

                CUBE_LOG_DEBUG("transaction_msg_map_copy size: %zu", transaction_msg_map_copy.size());
                for (const auto& pair : transaction_msg_map_copy) {
                    WaitChainPropasalFlowStart();

                    CubeInfo cube_info;
                    p2p_net->QueryNetworkInfo(cube_info);

                    chaindata_consensus_nodes_ = GetChainConsensusNodes();
                    CUBE_LOG_INFO("QueryNeighborsInfo get %zu neighbors back", chaindata_consensus_nodes_.size());
                    std::sort(chaindata_consensus_nodes_.begin(), chaindata_consensus_nodes_.end());

                    size_t mod = chaindata_consensus_nodes_.size();
                    std::hash<std::string> hasher;
                    size_t hash_value = hasher(pair.first);

                    /*
                    {
                        std::lock_guard<std::mutex> lock(transaction_mutex_);
                        transaction_msg_map_[pair.first] = 1;
                        CUBE_LOG_DEBUG("set pair.first[%s] status 1", pair.first.c_str());
                    }

                    if(pair.second == 1){
                        CUBE_LOG_DEBUG("current pair.first[%s] status 1, send repeat!", pair.first.c_str());
                    }

                     */

                    size_t nid_index = hash_value % mod;
                    CUBE_LOG_DEBUG("host_addr: %s, msg_id: %s, status: %u, chaindata_consensus_nodes_[nid_index]: %s",
                                   host_addr,
                                   pair.first.c_str(),
                                   pair.second,
                                   chaindata_consensus_nodes_[nid_index].c_str());

                    if (chaindata_consensus_nodes_[nid_index] != host_addr) {
                        CUBE_LOG_DEBUG("proposal node is not me, [%s]", chaindata_consensus_nodes_[nid_index]);
                        /*
                        std::lock_guard<std::mutex> lock(transaction_mutex_);
                        transaction_msg_map_.erase(pair.first);
                        SendUnicastMsg(DEFAULT_P2P_NETWORK_NAME, HexDecode(chaindata_consensus_nodes_[nid_index]),
                        kad_prefix, 0, RandomString(ForwardProposalReqSize), KTestForwardProposalReq,
                        NetworkPriority::kLEVEL3, pair.first);
                         */
                        continue;
                    }

                    {
                        uint32_t current_block_height;
                        {
                            std::lock_guard<std::mutex> lock(chain_data_mutex_);
                            auto chain_data_info = GetChainData();
                            current_block_height =
                                chain_data_info["block_info"]["current_block_height"].get<uint32_t>();
                            CUBE_LOG_DEBUG("start send proposal msg. current_block_height: %u", current_block_height);
                            auto label = std::make_pair("block_height", std::to_string(current_block_height));
                            // CETINA_GAUGE_SET_WITH_LABEL(K_P2P_NODE_EXEC_STATE, ExecState::ProposalReq, label);
                        }

                        for (const auto& nid : chaindata_consensus_nodes_) {
                            if (nid == HexEncode(p2p_net->global_host_->GetNid())) {
                                continue;
                            }
                            {
                                std::lock_guard<std::mutex> lock(proposal_mutex_);
                                proposal_msg_map_[pair.first][nid] = 0;
                            }
                            CETINA_GAUGE_SET(K_P2P_NODE_PROPOSAL_MSG_MAP_SIZE, proposal_msg_map_.size());

                            std::map<std::string, std::string> own_labels;
                            own_labels["block_height"] = current_block_height;
                            own_labels["nid"] = nid;
                            own_labels["state"] = std::to_string(ExecState::ProposalReq);
                            // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 0, own_labels);
                        }
                        auto msg_id = TestMsgIdIns.Id();
                        auto task_id = std::to_string(current_block_height) + "," + pair.first + "," + host_addr + "_"
                                       + std::to_string(msg_id);
                        CUBE_LOG_DEBUG("proposal msg. task_id: %s", task_id.c_str());
                        auto status = SendBroadcastMsg(DEFAULT_P2P_NETWORK_NAME,
                                                       kad_prefix,
                                                       RandomString(ProposalMsgSize),
                                                       NetworkPriority::kLEVEL3,
                                                       KTestSendProposalReq,
                                                       task_id,
                                                       msg_id);
                        if (status) {
                            {
                                std::lock_guard<std::mutex> lock(all_blockheight_mutex_);
                                all_blockheight_map_[std::to_string(current_block_height)] = 0;
                            }
                            CUBE_LOG_DEBUG("SetStopChainPropasalFlow true!");
                            SetStopChainPropasalFlow(true);
                        } else {
                            CUBE_LOG_WARN("send KTestSendProposalReq failed!");
                        }
                    }
                }
            } catch (std::exception& error) {
                CUBE_LOG_WARN("handle transaction req msg, catch exception:%s", error.what());
            }
        }
    };

    auto th = std::thread(handle_transaction_req_msg);
    th.detach();
    CUBE_LOG_DEBUG("handle transaction req msg result thread is running.");
}

void P2PCommand::HandleBroadcastBlockHeightReqMsgTh() {
    uint32_t block_height_circle_interval;
    {
        std::lock_guard<std::mutex> lock(chain_data_mutex_);
        auto chain_data_info = GetChainData();
        block_height_circle_interval =
            chain_data_info["meta"]["broadcast_block_height"]["circle_interval"].get<uint32_t>();
    }
    auto broadcast_blockheight_req_msg = [this, block_height_circle_interval]() {
        SetCurrentThreadName("cube_broad_bh");
        while (true) {
            try {
                std::this_thread::sleep_for(std::chrono::milliseconds(block_height_circle_interval));
                cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
                kad_prefix.xnetwork_id_ = 0;

                auto p2p_net = network_map_.find(std::string(DEFAULT_P2P_NETWORK_NAME))->second.lock();
                if (!p2p_net) {
                    CUBE_LOG_INFO("p2p network don't find.");
                    continue;
                }

                auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
                if (!root_rt) {
                    CUBE_LOG_INFO("root_rt don't find.");
                    continue;
                }

                auto next_neighbor = root_rt->GetRandomNeighbor(1);
                if (next_neighbor.size() == 0) {
                    CUBE_LOG_WARN("current next_neighbor size:%d", next_neighbor.size());
                    continue;
                }
                nlohmann::json chain_data_info;

                try {
                    std::lock_guard<std::mutex> lock(chain_data_mutex_);
                    auto node_info_path = std::string("../conf/chain_data.json");
                    std::ifstream inputFile(node_info_path);
                    inputFile >> chain_data_info;
                    inputFile.close();
                } catch (std::exception& e) {
                    CUBE_LOG_ERROR("json parsed failed, catch exception: %s", e.what());
                    continue;
                }

                uint32_t current_block_height = chain_data_info["block_info"]["current_block_height"];
                CUBE_LOG_DEBUG("current_block_height: %u", current_block_height);

                SendBroadcastMsg(DEFAULT_P2P_NETWORK_NAME,
                                 kad_prefix,
                                 RandomString(BroadcastBlockHeightMsgSize),
                                 NetworkPriority::kLEVEL1,
                                 KTestBroadcastBlockHeightReq,
                                 std::to_string(current_block_height),
                                 0);
                CUBE_LOG_DEBUG("broadcast block height msg, seq: %u", current_block_height);

            } catch (std::exception& error) {
                CUBE_LOG_WARN("broadcast blockheight req, catch exception:%s", error.what());
            }
        }
    };
    auto broadcast_bh_th = std::thread(broadcast_blockheight_req_msg);
    broadcast_bh_th.detach();
    CUBE_LOG_DEBUG("broadcast blockheight thread is running.");
}

void P2PCommand::HandleSyncBlockHeightReqMsgTh() {
    uint32_t sync_block_height_circle_interval;
    {
        std::lock_guard<std::mutex> lock(chain_data_mutex_);
        auto chain_data_info = GetChainData();
        sync_block_height_circle_interval =
            chain_data_info["meta"]["sync_block_height"]["circle_interval"].get<uint32_t>();
    }
    auto sync_blockheight_req_msg = [this, sync_block_height_circle_interval]() {
        SetCurrentThreadName("cube_sync_bh");
        CUBE_LOG_DEBUG("start sync blockheight req msg");
        while (true) {
            try {
                CUBE_LOG_DEBUG("start sync blockheight req msg after 2s");
                std::this_thread::sleep_for(std::chrono::milliseconds(sync_block_height_circle_interval));
                cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
                kad_prefix.xnetwork_id_ = 0;

                CUBE_LOG_DEBUG("get p2p_net");
                auto p2p_net = network_map_.find(std::string(DEFAULT_P2P_NETWORK_NAME))->second.lock();
                if (!p2p_net) {
                    CUBE_LOG_INFO("p2p network don't find.");
                    continue;
                }
                CUBE_LOG_DEBUG("get root_rt");
                auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
                if (!root_rt) {
                    CUBE_LOG_INFO("root_rt don't find.");
                    continue;
                }

                CUBE_LOG_DEBUG("get chain_data_info");
                nlohmann::json chain_data_info;
                try {
                    std::lock_guard<std::mutex> lock(chain_data_mutex_);
                    auto node_info_path = std::string("../conf/chain_data.json");
                    std::ifstream inputFile(node_info_path);
                    inputFile >> chain_data_info;
                    inputFile.close();
                } catch (std::exception& e) {
                    CUBE_LOG_ERROR("json parsed failed, catch exception: %s", e.what());
                    continue;
                }

                CUBE_LOG_DEBUG("get current_block_height");
                uint32_t current_block_height = chain_data_info["block_info"]["current_block_height"];
                CUBE_LOG_DEBUG("current_block_height: %u", current_block_height);

                CubeInfo cube_info;
                p2p_net->QueryNetworkInfo(cube_info);

                auto all_nodes = cube_info.multi_cubeinfo_[0].neighbors_;
                CUBE_LOG_INFO("QueryNetworkInfo get %u neighbors back", all_nodes.size());
                for (const auto& node : all_nodes) {
                    CUBE_LOG_DEBUG("QueryNeighborsInfo node[%s]", HexEncode(node.nid_).c_str());
                    if (node_blockheight_map_[HexEncode(node.nid_)] > current_block_height) {
                        CUBE_LOG_DEBUG("SetSyncBlockHeightStatus true");
                        SetSyncBlockHeightStatus(true);
                        CUBE_LOG_DEBUG("nid: [%s] send sync blockheight", HexEncode(node.nid_).c_str());
                        SendUnicastMsg(DEFAULT_P2P_NETWORK_NAME,
                                       node.nid_,
                                       kad_prefix,
                                       0,
                                       RandomString(SyncBlockHeightReqSize),
                                       KTestSyncBlockHeightReq,
                                       NetworkPriority::kLEVEL1,
                                       std::to_string(current_block_height));
                    }
                }

                /*
                auto all_nodes = root_rt->GetAllNeighbor();
                CUBE_LOG_INFO("QueryNeighborsInfo get %u neighbors back", all_nodes.size());
                for (const auto& node : all_nodes) {
                    CUBE_LOG_DEBUG("QueryNeighborsInfo node[%s]", node->GetHexNid().c_str());
                    // if (node_blockheight_map_[node->GetHexNid()] > (current_block_height + DEFAULT_BLOCK_HEIGHT)){
                    if (node_blockheight_map_[node->GetHexNid()] > current_block_height){
                        CUBE_LOG_DEBUG("SetSyncBlockHeightStatus true");
                        SetSyncBlockHeightStatus(true);
                        CUBE_LOG_DEBUG("node->GetHexNid(): [%s] send sync blockheight", node->GetHexNid().c_str());
                        SendUnicastMsg(DEFAULT_P2P_NETWORK_NAME, node->GetNid(), kad_prefix, 0,
                RandomString(SyncBlockHeightReqSize), KTestSyncBlockHeightReq, NetworkPriority::kLEVEL1,
                std::to_string(current_block_height));
                    }
                }
                */
                if (sync_block_height_) {
                    CUBE_LOG_DEBUG("SetSyncBlockHeightStatus false");
                    SetSyncBlockHeightStatus(false);
                }

            } catch (std::exception& error) {
                CUBE_LOG_WARN("broadcast blockheight req, catch exception:%s", error.what());
            }
        }
    };

    auto sync_bh_th = std::thread(sync_blockheight_req_msg);
    sync_bh_th.detach();
    CUBE_LOG_DEBUG("sync blockheight thread is running.");
}

void P2PCommand::HandleFetchTransactionReq(std::string p2p_network, std::string src_node, std::string task_id) {
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;
    SendUnicastMsg(p2p_network,
                   src_node,
                   kad_prefix,
                   0,
                   task_id,
                   KTestFetchTransactionRsp,
                   NetworkPriority::kLEVEL3,
                   task_id);
    CUBE_LOG_INFO("HandleFetchTransactionReq task_id: %s, src: %s", task_id.c_str(), HexEncode(src_node).c_str());
}

void P2PCommand::HandleFetchTransactionRsp(std::string p2p_network, std::string src_node, std::string task_id) {
    if (is_real_consensus_) {
        CUBE_LOG_INFO("HandleFetchTransactionRsp task_id: %s, src: %s", task_id.c_str(), HexEncode(src_node).c_str());
        PendingProposal pending_proposal;
        auto get_status = pending_proposal_cache_.get(task_id, pending_proposal);
        if (!get_status) {
            CUBE_LOG_ERROR("receive FetchTransactionRsp but find no pending proposal for sanity check");
            return;
        }
        base_engine_->CheckSanityDone(pending_proposal.seq_number,
                                      pending_proposal.node_id,
                                      pending_proposal.index_epoch,
                                      std::nullopt);
        pending_proposal_cache_.erase(task_id);
        CETINA_COUNTER_INC(K_P2P_NODE_FETCH_TRANSACTION_RSP_NUM);
        return;
    }

    CUBE_LOG_INFO("HandleFetchTransactionRsp task_id: %s, src: %s", task_id.c_str(), HexEncode(src_node).c_str());
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }
    auto host_addr = p2p_net->global_host_->GetNid();
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;
    SendUnicastMsg(p2p_network,
                   src_node,
                   kad_prefix,
                   0,
                   task_id,
                   KTestSendProposalRsp,
                   NetworkPriority::kLEVEL3,
                   task_id);
    CETINA_COUNTER_INC(K_P2P_NODE_FETCH_TRANSACTION_RSP_NUM);
}

void P2PCommand::HandleForwardTransactionReq(std::string p2p_network, std::string task_id) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    transaction_msg_cache_.put(task_id, 0);
    CUBE_LOG_DEBUG("insert transaction msg in transaction_msg_map_, task_id: %s", task_id.c_str());
}

void P2PCommand::HandleForwardTransactionNewReq(std::string p2p_network, std::string transactionmsg) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    transaction_msg_cache_new_.put(transactionmsg, 0);
    CUBE_LOG_DEBUG("insert transaction msg in transaction_msg_cache_new_ size:%u, transactionmsg: %s",
                   transaction_msg_cache_new_.size(),
                   transactionmsg.c_str());
}

void P2PCommand::HandleTransactionMsgReq(std::string p2p_network, std::string task_id) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    transaction_msg_cache_.put(task_id, 0);
    CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_.size());
    CUBE_LOG_DEBUG("insert transaction msg in transaction_msg_map_, task_id: %s", task_id.c_str());
}

void P2PCommand::HandleTransactionMsgNewReq(std::string p2p_network, std::string transactionmsg) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    transaction_msg_cache_new_.put(transactionmsg, 0);
    CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_new_.size());
    CUBE_LOG_DEBUG("insert transaction msg in transaction_msg_cache_new_ size:%u, transactionmsg: %s",
                   transaction_msg_cache_new_.size(),
                   transactionmsg.c_str());
}

void P2PCommand::HandleForwardProposalReq(std::string task_id) {
    transaction_msg_cache_.put(task_id, 0);
    CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_.size());
    /*
    std::lock_guard<std::mutex> lock(transaction_mutex_);
    transaction_msg_map_[task_id] = 0;
     */
}

void P2PCommand::HandleProposalMsgReq(std::string p2p_network, std::string task_id, std::string src_node) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        CUBE_LOG_WARN("Don't find root_rt");
        return;
    }

    auto host_addr = HexEncode(p2p_net->global_host_->GetNid());

    std::vector<std::string> msg_list;
    boost::split(msg_list, task_id, boost::is_any_of(","));
    CUBE_LOG_INFO("HandleProposalMsgReq task_id: %s", task_id.c_str());
    auto transaction_msg_id = msg_list[1];

    {
        if (transaction_msg_cache_.exists(transaction_msg_id)) {
            // send KTestSendProposalRsp
            CUBE_LOG_DEBUG("find current transaction_msg_id[%s] in transaction_msg_map_.", transaction_msg_id.c_str());
            SendUnicastMsg(p2p_network,
                           src_node,
                           kad_prefix,
                           0,
                           RandomString(ProposalMsgSize),
                           KTestSendProposalRsp,
                           NetworkPriority::kLEVEL3,
                           task_id);
            CUBE_LOG_DEBUG("transaction_msg_map_ erase [%s]",
                           transaction_msg_map_.find(transaction_msg_id)->first.c_str());
            // transaction_msg_map_.erase(transaction_msg_map_.find(transaction_msg_id));
            transaction_msg_cache_.erase(transaction_msg_id);
            CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_.size());
            return;
        };
    }
    /*
    {
        std::lock_guard<std::mutex> lock(transaction_mutex_);
        if (transaction_msg_map_.find(transaction_msg_id) != transaction_msg_map_.end()) {
            // send KTestSendProposalRsp
            CUBE_LOG_DEBUG("find current transaction_msg_id[%s] in transaction_msg_map_.", transaction_msg_id.c_str());
            SendUnicastMsg(p2p_network, src_node, kad_prefix, 0, RandomString(ProposalMsgSize), KTestSendProposalRsp,
    NetworkPriority::kLEVEL3, task_id); CUBE_LOG_DEBUG("transaction_msg_map_ erase [%s]",
    transaction_msg_map_.find(transaction_msg_id)->first.c_str());
            transaction_msg_map_.erase(transaction_msg_map_.find(transaction_msg_id));
            CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_map_.size());
            return;
        }
    }

     */

    {
        CUBE_LOG_DEBUG("current transaction_msg_id[%s] not in transaction_msg_map_, start fetch transaction from %s",
                       transaction_msg_id.c_str(),
                       HexEncode(src_node).c_str());
        SendUnicastMsg(p2p_network,
                       src_node,
                       kad_prefix,
                       0,
                       RandomString(TransactionFetchReqMsgSize),
                       KTestFetchTransactionReq,
                       NetworkPriority::kLEVEL3,
                       task_id);
        CETINA_COUNTER_INC(K_P2P_NODE_NODE_TRANSACTION_NOT_FOUND_NUM);
        CETINA_COUNTER_INC(K_P2P_NODE_FETCH_TRANSACTION_REQ_NUM);
    }
}

bool P2PCommand::IsVoteOK(std::map<std::string, uint8_t> target, std::string map_name, std::string block_height) {
    auto total_count = 0;
    auto recv_count = 0;
    for (const auto& [nid, st] : target) {
        CUBE_LOG_DEBUG("%s ok , block_height: %s, nid: %s, status: %u",
                       map_name.c_str(),
                       block_height.c_str(),
                       nid.c_str(),
                       st);
        total_count = total_count + 1;
        if (st == 1) {
            recv_count = recv_count + 1;
        }
    }
    // Need to satisfy 2/3
    // if (total_count > 0 && recv_count * 3 >= total_count * 2) {
    if (total_count > 0 && recv_count * 3 >= total_count * 3) {
        CUBE_LOG_DEBUG("%s ok, total_count: %u, recv_count: %u, block_height: %s",
                       map_name.c_str(),
                       total_count,
                       recv_count,
                       block_height.c_str());
        return true;
    } else {
        CUBE_LOG_DEBUG("%s fail, total_count: %u, recv_count: %u, block_height: %s",
                       map_name.c_str(),
                       total_count,
                       recv_count,
                       block_height.c_str());
        return false;
    }
}

void P2PCommand::HandleProposalMsgRsp(std::string p2p_network, std::string task_id, std::string src_node) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        CUBE_LOG_WARN("Don't find root_rt");
        return;
    }

    auto host_addr = HexEncode(p2p_net->global_host_->GetNid());

    std::vector<std::string> msg_list;
    boost::split(msg_list, task_id, boost::is_any_of(","));
    CUBE_LOG_INFO("HandleProposalMsgRsp task_id: %s", task_id.c_str());
    auto block_height = msg_list[0];
    auto proposal_msg_id = msg_list[1];

    CUBE_LOG_DEBUG("src nid: %s, proposal_msg_id: %s", HexEncode(src_node).c_str(), proposal_msg_id.c_str());
    {
        std::lock_guard<std::mutex> lock(proposal_mutex_);
        proposal_msg_map_[proposal_msg_id][HexEncode(src_node)] = 1;

        std::map<std::string, std::string> own_labels;
        own_labels["block_height"] = block_height;
        own_labels["nid"] = HexEncode(src_node);
        own_labels["state"] = std::to_string(ExecState::ProposalReq);
        // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 1, own_labels);

        if (!IsVoteOK(proposal_msg_map_[proposal_msg_id], std::string("proposal_msg_map_"), block_height)) {
            CUBE_LOG_DEBUG("proposal vote fail, block_height: %s, proposal_msg_id: %s",
                           block_height.c_str(),
                           proposal_msg_id.c_str());
            return;
        }
    }

    auto label = std::make_pair("block_height", block_height);
    // CETINA_GAUGE_SET_WITH_LABEL(K_P2P_NODE_EXEC_STATE, ExecState::ProposalRsp, label);

    // send FstVoteReqMsg
    auto msg_id = TestMsgIdIns.Id();
    task_id = task_id + "," + host_addr + "_" + std::to_string(msg_id);
    auto status = SendBroadcastMsg(p2p_network,
                                   kad_prefix,
                                   RandomString(VoteMsgSize),
                                   NetworkPriority::kLEVEL3,
                                   KTestSendFstVoteReq,
                                   task_id,
                                   msg_id);
    if (status) {
        CUBE_LOG_INFO("FstVoteMsq broadcast msg_id:%u ok", msg_id);
        CUBE_LOG_INFO("QueryNeighborsInfo get %zu neighbors back", chaindata_consensus_nodes_.size());
        for (const auto& nid : chaindata_consensus_nodes_) {
            if (nid == HexEncode(p2p_net->global_host_->GetNid())) {
                continue;
            }
            {
                std::lock_guard<std::mutex> lock(fst_vote_mutex_);
                CUBE_LOG_DEBUG("block_height: %s, QueryNeighborsInfo node[%s], fst_vote_msg_map_ size: %zu",
                               block_height.c_str(),
                               nid.c_str(),
                               fst_vote_msg_map_.size());
                fst_vote_msg_map_[block_height][nid] = 0;
                CETINA_GAUGE_SET(K_P2P_NODE_FST_VOTE_MSG_MAP_SIZE, fst_vote_msg_map_.size());
                // CETINA_GAUGE_SET_WITH_LABEL(K_P2P_NODE_EXEC_STATE, ExecState::FstVoteReq, label);

                std::map<std::string, std::string> own_labels;
                own_labels["block_height"] = block_height;
                own_labels["nid"] = nid;
                own_labels["state"] = std::to_string(ExecState::FstVoteReq);
                // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 0, own_labels);
            }
        }

        {
            /*
            std::lock_guard<std::mutex> lock(transaction_mutex_);
            if (transaction_msg_map_.find(proposal_msg_id) != transaction_msg_map_.end()) {
                CUBE_LOG_DEBUG("transaction_msg_map_ erase [%s]",
            transaction_msg_map_.find(proposal_msg_id)->first.c_str());
                transaction_msg_map_.erase(transaction_msg_map_.find(proposal_msg_id));
                CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_map_.size());
                return;
            }
             */
            if (transaction_msg_cache_.exists(proposal_msg_id)) {
                CUBE_LOG_DEBUG("transaction_msg_map_ erase [%s]", proposal_msg_id.c_str());
                // transaction_msg_map_.erase(transaction_msg_map_.find(proposal_msg_id));
                transaction_msg_cache_.erase(proposal_msg_id);
                CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_.size());
                return;
            }
        }

    } else {
        CUBE_LOG_ERROR("FstVoteMsq broadcast msg_id:%u error", msg_id);
    }
}

void P2PCommand::HandleFstVoteMsgReq(std::string p2p_network,
                                     uint32_t msg_id,
                                     std::string src_node,
                                     std::string task_id) {
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;
    auto msg = RandomString(VoteMsgSize);
    CUBE_LOG_DEBUG("send KTestSendFstVoteRsp to %s, task_id: %s", HexEncode(src_node).c_str(), task_id.c_str());
    SendUnicastMsg(p2p_network, src_node, kad_prefix, 0, msg, KTestSendFstVoteRsp, NetworkPriority::kLEVEL3, task_id);
}

void P2PCommand::HandleFstVoteMsgRsp(std::string p2p_network, std::string src_node, std::string task_id) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;

    std::vector<std::string> msg_list;
    boost::split(msg_list, task_id, boost::is_any_of(","));
    CUBE_LOG_INFO("HandleFstVoteMsgRsp task_id: %s", task_id.c_str());
    auto block_height = msg_list[0];

    CUBE_LOG_DEBUG("src nid: %s, block_height: %s", HexEncode(src_node).c_str(), block_height.c_str());
    {
        std::lock_guard<std::mutex> lock(fst_vote_mutex_);
        fst_vote_msg_map_[block_height][HexEncode(src_node)] = 1;

        std::map<std::string, std::string> own_labels;
        own_labels["block_height"] = block_height;
        own_labels["nid"] = HexEncode(src_node);
        own_labels["state"] = std::to_string(ExecState::FstVoteReq);
        // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 1, own_labels);

        if (!IsVoteOK(fst_vote_msg_map_[block_height], std::string("fst_vote_msg_map_"), block_height)) {
            CUBE_LOG_DEBUG("fst vote fail, block_height: %s", block_height.c_str());
            return;
        }
    }

    auto label = std::make_pair("block_height", block_height);
    // CETINA_GAUGE_SET_WITH_LABEL(K_P2P_NODE_EXEC_STATE, ExecState::FstVoteRsp, label);

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        CUBE_LOG_WARN("Don't find root_rt");
        return;
    }

    auto host_addr = HexEncode(p2p_net->global_host_->GetNid());

    auto msg_id = TestMsgIdIns.Id();
    task_id = task_id + "," + host_addr + "_" + std::to_string(msg_id);
    auto status = SendBroadcastMsg(p2p_network,
                                   kad_prefix,
                                   RandomString(VoteMsgSize),
                                   NetworkPriority::kLEVEL3,
                                   KTestSendScdVoteReq,
                                   task_id,
                                   msg_id);

    if (status) {
        CUBE_LOG_INFO("ScdVoteMsq broadcast msg_id:%u ok", msg_id);
        CUBE_LOG_INFO("QueryNeighborsInfo get %zu neighbors back", chaindata_consensus_nodes_.size());
        for (const auto& nid : chaindata_consensus_nodes_) {
            if (host_addr != nid) {
                CUBE_LOG_DEBUG("block_height: %s, QueryNeighborsInfo node[%s]", block_height.c_str(), nid.c_str());
                std::lock_guard<std::mutex> lock(scd_vote_mutex_);
                scd_vote_msg_map_[block_height][nid] = 0;
                CETINA_GAUGE_SET(K_P2P_NODE_SCD_VOTE_MSG_MAP_SIZE, scd_vote_msg_map_.size());
                std::map<std::string, std::string> own_labels;
                own_labels["block_height"] = block_height;
                own_labels["nid"] = nid;
                own_labels["state"] = std::to_string(ExecState::ScdVoteReq);
                // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 0, own_labels);
            }
        }
        // CETINA_GAUGE_SET_WITH_LABEL(K_P2P_NODE_EXEC_STATE, ExecState::ScdVoteReq, label);

    } else {
        CUBE_LOG_ERROR("ScdVoteMsq broadcast msg_id:%u error", msg_id);
    }
}

void P2PCommand::HandleScdVoteMsgReq(std::string p2p_network,
                                     uint32_t msg_id,
                                     std::string src_node,
                                     std::string task_id) {
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;
    CUBE_LOG_INFO("HandleScdVoteMsgReq task_id: %s", task_id.c_str());
    auto msg = RandomString(VoteMsgSize);
    SendUnicastMsg(p2p_network, src_node, kad_prefix, 0, msg, KTestSendScdVoteRsp, NetworkPriority::kLEVEL3, task_id);
}

void P2PCommand::HandleScdVoteMsgRsp(std::string p2p_network, std::string task_id, std::string src_node) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    std::vector<std::string> msg_list;
    boost::split(msg_list, task_id, boost::is_any_of(","));
    CUBE_LOG_INFO("HandleScdVoteMsgRsp task_id: %s", task_id.c_str());
    auto block_height = msg_list[0];

    CUBE_LOG_DEBUG("src_node nid: %s, block_height: %s", HexEncode(src_node).c_str(), block_height.c_str());
    {
        std::lock_guard<std::mutex> lock(scd_vote_mutex_);
        scd_vote_msg_map_[block_height][HexEncode(src_node)] = 1;

        std::map<std::string, std::string> own_labels;
        own_labels["block_height"] = block_height;
        own_labels["nid"] = HexEncode(src_node);
        own_labels["state"] = std::to_string(ExecState::ScdVoteReq);
        // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 1, own_labels);

        if (!IsVoteOK(scd_vote_msg_map_[block_height], std::string("scd_vote_msg_map_"), block_height)) {
            CUBE_LOG_DEBUG("scd vote fail, block_height: %s", block_height.c_str());
            return;
        }
    }

    auto label = std::make_pair("block_height", block_height);
    // CETINA_GAUGE_SET_WITH_LABEL(K_P2P_NODE_EXEC_STATE, ExecState::ScdVoteRsp, label);

    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;

    {
        std::lock_guard<std::mutex> lock(all_blockheight_mutex_);
        all_blockheight_map_[block_height] = 1;
    }

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        CUBE_LOG_WARN("Don't find root_rt");
        return;
    }

    auto host_addr = HexEncode(p2p_net->global_host_->GetNid());

    auto msg_id = TestMsgIdIns.Id();
    task_id = task_id + "," + host_addr + "_" + std::to_string(msg_id);

    CUBE_LOG_DEBUG("HandleScdVoteMsgRsp task_id: %s", task_id.c_str());

    auto status = SendBroadcastMsg(p2p_network,
                                   kad_prefix,
                                   RandomString(SendBlockHeightReqSize),
                                   NetworkPriority::kLEVEL3,
                                   KTestSendThdVoteReq,
                                   task_id,
                                   0);
    auto is_ready = false;
    if (status) {
        all_blockheight_map_[block_height] = 1;
        CUBE_LOG_INFO("QueryNeighborsInfo get %zu neighbors back", chaindata_consensus_nodes_.size());

        auto label = std::make_pair("block_height", block_height);
        // CETINA_GAUGE_SET_WITH_LABEL(K_P2P_NODE_EXEC_STATE, ExecState::ThdVoteReq, label);

        {
            std::lock_guard<std::mutex> lock(thd_vote_mutex_);
            if (thd_vote_msg_map_.find(block_height) == thd_vote_msg_map_.end()) {
                for (const auto& nid : chaindata_consensus_nodes_) {
                    if (nid != host_addr) {
                        CUBE_LOG_DEBUG("QueryNeighborsInfo node[%s]", nid.c_str());
                        thd_vote_msg_map_[block_height][nid] = 0;
                        std::map<std::string, std::string> own_labels;
                        own_labels["block_height"] = block_height;
                        own_labels["nid"] = nid;
                        own_labels["state"] = std::to_string(ExecState::ThdVoteReq);
                        // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 0, own_labels);
                    }
                }
                CETINA_GAUGE_SET(K_P2P_NODE_THD_VOTE_MSG_MAP_SIZE, thd_vote_msg_map_.size());
            } else {
                is_ready = true;
                thd_vote_msg_map_[block_height][HexEncode(src_node)] = 1;

                std::map<std::string, std::string> own_labels;
                own_labels["block_height"] = block_height;
                own_labels["nid"] = HexEncode(src_node);
                own_labels["state"] = std::to_string(ExecState::ThdVoteReq);
                // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 1, own_labels);

                if (!IsVoteOK(thd_vote_msg_map_[block_height], std::string("thd_vote_msg_map_"), block_height)) {
                    CUBE_LOG_DEBUG("thd vote fail, block_height: %s", block_height.c_str());
                    return;
                }
            }
        }

        if (is_ready) {
            std::lock_guard<std::mutex> lock(chain_data_mutex_);
            auto current_block_height = GetCurrentBlockHeight();
            CUBE_LOG_DEBUG("current_block_height: %u, block_height: %s", current_block_height, block_height.c_str());
            if (std::to_string(current_block_height) == block_height) {
                IncreaceBlockHeight();
                UpdateStateInfo(p2p_network);
                CleanMessage(task_id);
                CUBE_LOG_DEBUG("SetStopChainPropasalFlow false");
                SetStopChainPropasalFlow(false);
            }
        }

    } else {
        CUBE_LOG_ERROR("ThdVoteMsq broadcast msg_id:%s error", task_id.c_str());
    }
}

void P2PCommand::HandleSendThdVoteReq(std::string p2p_network, std::string src_node, std::string task_id) {
    CUBE_LOG_INFO("HandleSendThdVoteReq task_id: %s, src: %s", task_id.c_str(), HexEncode(src_node).c_str());
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        CUBE_LOG_WARN("Don't find root_rt");
        return;
    }

    auto host_addr = HexEncode(p2p_net->global_host_->GetNid());
    std::vector<std::string> msg_list;
    boost::split(msg_list, task_id, boost::is_any_of(","));
    CUBE_LOG_INFO("HandleSendThdVoteReq task_id: %s", task_id.c_str());
    auto block_height = msg_list[0];

    {
        std::lock_guard<std::mutex> lock(thd_vote_mutex_);
        if (thd_vote_msg_map_.find(block_height) == thd_vote_msg_map_.end()) {
            CUBE_LOG_INFO("current block_height[%s] is not ready", block_height.c_str());
            for (const auto& nid : chaindata_consensus_nodes_) {
                CUBE_LOG_DEBUG("QueryNeighborsInfo node[%s]", nid.c_str());
                if (nid != host_addr) {
                    thd_vote_msg_map_[block_height][nid] = 0;
                    std::map<std::string, std::string> own_labels;
                    own_labels["block_height"] = block_height;
                    own_labels["state"] = std::to_string(ExecState::ThdVoteReq);
                    own_labels["nid"] = nid;
                    // CETINA_GAUGE_SET_WITH_LABELS(K_P2P_NODE_RECV_STATE, 1, own_labels);
                }
            }
            thd_vote_msg_map_[block_height][HexEncode(src_node)] = 1;

            CETINA_GAUGE_SET(K_P2P_NODE_THD_VOTE_MSG_MAP_SIZE, thd_vote_msg_map_.size());
            return;
        }
    }

    {
        std::lock_guard<std::mutex> lock(thd_vote_mutex_);
        thd_vote_msg_map_[block_height][HexEncode(src_node)] = 1;

        if (!IsVoteOK(thd_vote_msg_map_[block_height], std::string("thd_vote_msg_map_"), block_height)) {
            CUBE_LOG_DEBUG("thd vote fail, block_height: %s", block_height.c_str());
            return;
        }
        auto label = std::make_pair("block_height", block_height);
        // CETINA_GAUGE_SET_WITH_LABEL(K_P2P_NODE_EXEC_STATE, ExecState::ThdVoteRsp, label);
    }

    if (all_blockheight_map_.find(block_height) == all_blockheight_map_.end()) {
        CUBE_LOG_INFO("current block_height[%s] is not ready", block_height.c_str());
        return;
    }

    {
        std::lock_guard<std::mutex> lock(chain_data_mutex_);
        auto current_block_height = GetCurrentBlockHeight();
        CUBE_LOG_DEBUG("current_block_height: %u, block_height: %s", current_block_height, block_height.c_str());
        if (std::to_string(current_block_height) == block_height) {
            IncreaceBlockHeight();
            UpdateStateInfo(p2p_network);
            CleanMessage(task_id);
            CUBE_LOG_DEBUG("SetStopChainPropasalFlow false");
            SetStopChainPropasalFlow(false);
        }
    }
}

void P2PCommand::HandleBroadcastBlockHeightReq(std::string src_node, std::string task_id) {
    CUBE_LOG_INFO("HandleBroadcastBlockHeightReq src node: %s, task_id: %s",
                  HexEncode(src_node).c_str(),
                  task_id.c_str());
    uint32_t tid = std::stoul(task_id);
    node_blockheight_map_[HexEncode(src_node)] = tid;
}

void P2PCommand::HandleSyncBlockHeightReq(std::string p2p_network, std::string src_node, std::string task_id) {
    CUBE_LOG_DEBUG("receive sync block heigh req, other seq: %lu, from: %s", std::stoul(task_id), HexEncode(src_node));
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 0;
    uint64_t seq = std::stoul(task_id) + 1;
    ;
    std::string tid;
    if (is_real_consensus_) {
        bytes key;
        key.emplace_back(DBKeyConstant::PREFIX_STABLE_BLOCK);
        cubenet::Writeu64_be(seq, key);
        bytes value;
        if (block_storage_->Get(key, value) != LOCALSTORAGE_ERROR_OK) {
            CUBE_LOG_ERROR("get stable block height %llu fail", seq);
        }
        uint64_t ts = cubenet::Readu64_be(value);
        CUBE_LOG_DEBUG("send sync block height rsp, seq: %llu, timestamp: %llu", seq, ts);
        cubenet::Writeu64_be(seq, tid);
        cubenet::Writeu64_be(ts, tid);
    } else {
        seq = std::stoul(task_id) + 1;
        tid = std::to_string(seq);
    }
    auto msg = RandomString(1 * 1024);
    SendUnicastMsg(p2p_network, src_node, kad_prefix, 0, msg, KTestSyncBlockHeightRsp, NetworkPriority::kLEVEL3, tid);
}

void P2PCommand::HandleSyncBlockHeightRsp(std::string p2p_network, std::string src_node, std::string task_id) {
    // 1. write to consensus local wal
    // 2. notify consensus engine
    // 3. update stable
    uint64_t target_block_height = cubenet::Readu64_be(task_id);
    uint64_t timestamp = cubenet::Readu64_be(task_id.substr(8));
    auto last_stable = last_stable_seq_.load();
    if (target_block_height <= last_stable) {
        CUBE_LOG_WARN("outdated sync response, incoming stable seq: %llu, last stable seq: %llu",
                      target_block_height,
                      last_stable);
        return;
    }

    // bytes value;
    // cubenet::Writeu64_be(timestamp, value);
    // value.push_back(uint8_t(is_epoch_end));
    // std::map<consensus_spec::wal::EntryType, std::vector<bytes>> to_append;
    // to_append[consensus_spec::wal::WAL_ENTRY_TYPE_TIMESTAMP].push_back(std::move(value));
    // if (local_storage_) {
    //     local_storage_->Append(target_block_height, to_append);
    // } else {
    //     CUBE_LOG_ERROR("consensus msg storage is null");
    // }
    CUBE_LOG_INFO("synced stable block %llu, timestamp %llu", target_block_height, timestamp);
    types::ConsensusResult consensus_result;
    consensus_result.seq_number = target_block_height;
    consensus_result.timestamp = timestamp;
    // random seed ignore
    consensus_result.is_epoch_end = IsEpochEnd(target_block_height);
    // proposals ignore
    consensus_result.is_synced = 1;
    SetLastRawSequence(target_block_height, timestamp);

    chain_executor_->PutConsensusResult(target_block_height, consensus_result, "0000");

    // base_engine_->UpdateSyncRawSeq(target_block_height, timestamp, is_epoch_end);
    // uint64_t seq = last_stable_seq_ + 1;
    // while (seq <= target_block_height) {
    //     if (SetLastStableSequence(seq)) {
    //         base_engine_->UpdateStableSeq(seq, std::set<consensus_spec::NodeId>());
    //     }
    //     ++seq;
    // }

    // std::lock_guard<std::mutex> lock(chain_data_mutex_);
    // uint32_t current_block_height = GetCurrentBlockHeight();
    // while (target_block_height > current_block_height) {
    //     IncreaceBlockHeightAndUpdateTimeStamp(timestamp);
    //     ++current_block_height;
    // }
    UpdateStateInfo(p2p_network);
    if (is_real_consensus_) {
        return;
    }
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }
    CUBE_LOG_INFO("GetAllNeighborTable.size: %u", p2p_net->network_manager_->GetAllNeighborTable().size());
    if (p2p_net->network_manager_->GetAllNeighborTable().size() > 1) {
        cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
        kad_prefix.xnetwork_id_ = 1;
        auto status = SendBroadcastMsg(p2p_network,
                                       kad_prefix,
                                       RandomString(SendBlockHeightReqSize),
                                       NetworkPriority::kLEVEL3,
                                       KTestSendThdVoteReq,
                                       task_id,
                                       0);
        if (status) {
            CUBE_LOG_DEBUG("send KTestSendThdVoteReq msg ok, task_id: %s, ", task_id.c_str());
        } else {
            CUBE_LOG_DEBUG("send KTestSendThdVoteReq msg fail, task_id: %s, ", task_id.c_str());
        }
    }
}

void P2PCommand::UpdateStateInfo(std::string p2p_network) {
    CUBE_LOG_INFO("start UpdateStateInfo");
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = 1;

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    auto node_info_path = std::string("../conf/chain_data.json");
    if (!root_rt) {
        CUBE_LOG_WARN("Don't find root_rt");
        nlohmann::json chain_data_info;
        try {
            std::ifstream inputFile(node_info_path);
            inputFile >> chain_data_info;
            inputFile.close();
        } catch (std::exception& e) {
            CUBE_LOG_ERROR("json parsed failed, catch exception: %s", e.what());
            return;
        }

        chain_data_info["state_info"]["current_state"]["is_consensus"] = 0;

        try {
            std::string tmp_file = node_info_path + ".tmp";
            std::ofstream outputFile(tmp_file);
            outputFile << chain_data_info.dump(4);
            outputFile.close();

            std::rename(tmp_file.c_str(), node_info_path.c_str());
        } catch (const std::exception& e) {
            CUBE_LOG_WARN("json dump failed, catch exception:%s", e.what());
        }

        return;
    }

    auto host_addr = HexEncode(p2p_net->global_host_->GetNid());

    auto cm = p2p_net->connection_manager_wrapper_->GetConnectionManager(KadKeyPrefixToString(kad_prefix));
    auto all_nodes = cm->GetAllNodes();

    CUBE_LOG_INFO("QueryNeighborsInfo get %u neighbors back", all_nodes.size());

    CUBE_LOG_DEBUG("update current state!");

    nlohmann::json chain_data_info;
    try {
        std::ifstream inputFile(node_info_path);
        inputFile >> chain_data_info;
        inputFile.close();
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("json parsed failed, catch exception: %s", e.what());
        return;
    }

    auto block_height = chain_data_info["block_info"]["current_block_height"].get<uint32_t>();
    CUBE_LOG_INFO("current blockheight: %u", block_height);
    auto is_change_consensus = false;
    CUBE_LOG_INFO("is_change_consensus");
    uint8_t chain_consensus_nodes_size = chain_data_info["state_info"]["current_state"]["consensus_nodes"].size();
    auto is_consensus_node = chain_data_info["state_info"]["current_state"]["is_consensus"].get<uint32_t>();
    ;
    CUBE_LOG_INFO("chain_consensus_nodes_size: %u, all_nodes: %u", chain_consensus_nodes_size, all_nodes.size());
    CUBE_LOG_INFO("GetNodeType: %u", is_consensus_node);
    if (all_nodes.size() == 1) {
        CUBE_LOG_DEBUG("only one in in current network");
        return;
    }

    /*
    if (is_consensus_node == 1){
        CUBE_LOG_DEBUG("chain_consensus_nodes_size1");
        chain_consensus_nodes_size = chain_consensus_nodes_size - 1;
    }else{
        CUBE_LOG_INFO("non consensus");
    }
     */

    if (all_nodes.size() == chain_consensus_nodes_size) {
        CUBE_LOG_INFO("all_nodes size: %u, chain_data_info consensus nodes size: %u",
                      all_nodes.size(),
                      chain_data_info["state_info"]["current_state"]["consensus_nodes"].size());
        for (const auto& node_json : chain_data_info["state_info"]["current_state"]["consensus_nodes"]) {
            auto is_exist = false;
            for (const auto& node : all_nodes) {
                CUBE_LOG_DEBUG("node_json nid: %s, node nid: %s",
                               node_json.at("nid").get<std::string>().c_str(),
                               node.second->GetHexNid().c_str());
                if (node_json.at("nid").get<std::string>() == node.second->GetHexNid()) {
                    is_exist = true;
                    break;
                }
            }
            if (!is_exist) {
                is_change_consensus = true;
                break;
            }
        }
    } else {
        CUBE_LOG_INFO("all_nodes size: %u, chain_data_info consensus nodes size: %u",
                      all_nodes.size(),
                      chain_data_info["state_info"]["current_state"]["consensus_nodes"].size());
        is_change_consensus = true;
    }

    auto is_own_consensus = 0;

    if (is_change_consensus) {
        // epoch_already_finished_.store(true);
        nlohmann::json new_nodes = nlohmann::json::array();
        for (const auto& node : all_nodes) {
            if (host_addr == node.second->GetHexNid()) {
                is_own_consensus = 1;
            }

            new_nodes.push_back({{"ip", node.second->GetEndpoints()[0].ip_},
                                 {"nid", node.second->GetHexNid()},
                                 {"port", node.second->GetEndpoints()[0].port_},
                                 {"protocol", node.second->GetEndpoints()[0].protocol_}});
        }

        CUBE_LOG_DEBUG("global_host_ endpoints size: %u", p2p_net->global_host_->GetNodeEndPoints().size());

        chain_data_info["state_info"]["current_state"]["consensus_nodes"] = new_nodes;
        chain_data_info["state_info"]["current_state"]["is_consensus"] = is_own_consensus;

        CUBE_LOG_DEBUG("update history state!");
        chain_data_info["state_info"]["history_state"][std::to_string(block_height)] =
            chain_data_info["state_info"]["history_state"]["0"];
        chain_data_info["state_info"]["history_state"][std::to_string(block_height)]["consensus_nodes"] =
            chain_data_info["state_info"]["current_state"]["consensus_nodes"];
        chain_data_info["state_info"]["history_state"][std::to_string(block_height)]["is_consensus"] = is_own_consensus;

        try {
            std::string tmp_file = node_info_path + ".tmp";
            std::ofstream outputFile(tmp_file);
            outputFile << chain_data_info.dump(4);
            outputFile.close();

            std::rename(tmp_file.c_str(), node_info_path.c_str());
        } catch (const std::exception& e) {
            CUBE_LOG_WARN("json dump failed, catch exception:%s", e.what());
        }
    }
}

void P2PCommand::CleanMessage(std::string task_id) {
    std::vector<std::string> msg_list;
    boost::split(msg_list, task_id, boost::is_any_of(","));
    try {
        if (msg_list.size() > 2) {
            CUBE_LOG_DEBUG(
                "block_height: %s, transaction_msg_: %s,  proposal_msg_map_: %s,  fst_vote_msg_map_: %s,  "
                "scd_vote_msg_map_: %s,  thd_vote_msg_map_: %s",
                msg_list[0].c_str(),
                msg_list[1].c_str(),
                msg_list[1].c_str(),
                msg_list[3].c_str(),
                msg_list[4].c_str(),
                msg_list[5].c_str());
        } else {
            CUBE_LOG_DEBUG("block_height: %s", msg_list[0].c_str());
        }

        {
            /*
            std::lock_guard<std::mutex> lock(transaction_mutex_);
            CUBE_LOG_DEBUG("transaction_msg_map_ size: %u", transaction_msg_map_.size());
            if (transaction_msg_map_.find(msg_list[1]) != transaction_msg_map_.end() && msg_list.size() > 2) {
                CUBE_LOG_DEBUG("transaction_msg_map_ erase [%s]",
            transaction_msg_map_.find(msg_list[1])->first.c_str());
                transaction_msg_map_.erase(transaction_msg_map_.find(msg_list[1]));
                CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_map_.size());
            }
             */

            CUBE_LOG_DEBUG("transaction_msg_map_ size: %u", transaction_msg_cache_.size());

            if (msg_list.size() > 2) {
                if (transaction_msg_cache_.exists(msg_list[1])) {
                    CUBE_LOG_DEBUG("transaction_msg_map_ erase [%s]", msg_list[1].c_str());
                    transaction_msg_cache_.erase(msg_list[1]);
                    CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_.size());
                }
            }
        }

        {
            // The key in proposal pool is the same as in transaction pool to avoid the same transaction being proposed repeatedly
            std::lock_guard<std::mutex> lock(proposal_mutex_);
            if (msg_list.size() > 2) {
                CUBE_LOG_DEBUG("proposal_msg_map_ size: %zu", proposal_msg_map_.size());
                if (proposal_msg_map_.find(msg_list[1]) != proposal_msg_map_.end()) {
                    CUBE_LOG_DEBUG("proposal_msg_map_ erase [%s]", proposal_msg_map_.find(msg_list[1])->first.c_str());
                    proposal_msg_map_.erase(proposal_msg_map_.find(msg_list[1]));
                    CETINA_GAUGE_SET(K_P2P_NODE_PROPOSAL_MSG_MAP_SIZE, proposal_msg_map_.size());
                }
            }
        }

        {
            std::lock_guard<std::mutex> lock(fst_vote_mutex_);
            CUBE_LOG_DEBUG("fst_vote_msg_map_ size: %zu", fst_vote_msg_map_.size());
            if (fst_vote_msg_map_.find(msg_list[0]) != fst_vote_msg_map_.end()) {
                CUBE_LOG_DEBUG("fst_vote_msg_map_ erase [%s]", fst_vote_msg_map_.find(msg_list[0])->first.c_str());
                fst_vote_msg_map_.erase(fst_vote_msg_map_.find(msg_list[0]));
                CETINA_GAUGE_SET(K_P2P_NODE_FST_VOTE_MSG_MAP_SIZE, fst_vote_msg_map_.size());
            }
        }

        {
            std::lock_guard<std::mutex> lock(scd_vote_mutex_);
            CUBE_LOG_DEBUG("scd_vote_msg_map_ size: %zu", scd_vote_msg_map_.size());
            if (scd_vote_msg_map_.find(msg_list[0]) != scd_vote_msg_map_.end()) {
                CUBE_LOG_DEBUG("scd_vote_msg_map_ erase [%s]", scd_vote_msg_map_.find(msg_list[0])->first.c_str());
                scd_vote_msg_map_.erase(scd_vote_msg_map_.find(msg_list[0]));
                CETINA_GAUGE_SET(K_P2P_NODE_SCD_VOTE_MSG_MAP_SIZE, scd_vote_msg_map_.size());
            }
        }

        {
            std::lock_guard<std::mutex> lock(thd_vote_mutex_);
            CUBE_LOG_DEBUG("thd_vote_msg_map_ size: %zu", thd_vote_msg_map_.size());
            if (thd_vote_msg_map_.find(msg_list[0]) != thd_vote_msg_map_.end()) {
                CUBE_LOG_DEBUG("thd_vote_msg_map_ erase [%s]", thd_vote_msg_map_.find(msg_list[0])->first.c_str());
                thd_vote_msg_map_.erase(thd_vote_msg_map_.find(msg_list[0]));
                CETINA_GAUGE_SET(K_P2P_NODE_THD_VOTE_MSG_MAP_SIZE, thd_vote_msg_map_.size());
            }
        }
    } catch (std::exception& error) {
        CUBE_LOG_WARN("clean failed, catch exception:%s", error.what());
    }
}

void P2PCommand::IncreaceBlockHeight() {
    CUBE_LOG_DEBUG("increacre block height!");
    auto node_info_path = std::string("../conf/chain_data.json");

    nlohmann::json chain_data_info;
    try {
        std::ifstream inputFile(node_info_path);
        inputFile >> chain_data_info;
        inputFile.close();
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("json parsed failed, catch exception: %s", e.what());
        return;
    }

    uint32_t current_block_height = chain_data_info["block_info"]["current_block_height"];
    CUBE_LOG_DEBUG("current_block_height: %u", current_block_height);
    chain_data_info["block_info"]["current_block_height"] = current_block_height + 1;
    CETINA_GAUGE_SET(K_P2P_NODE_NODE_BLOCKHEIGHT, chain_data_info["block_info"]["current_block_height"]);
    CUBE_LOG_DEBUG("increace block_height: %u", current_block_height + 1);

    try {
        std::string tmp_file = node_info_path + ".tmp";
        std::ofstream outputFile(tmp_file);
        outputFile << chain_data_info.dump(4);
        outputFile.close();

        std::rename(tmp_file.c_str(), node_info_path.c_str());
    } catch (const std::exception& e) {
        CUBE_LOG_WARN("json dump failed, catch exception:%s", e.what());
    }
}

void P2PCommand::IncreaceBlockHeightAndUpdateTimeStamp(uint64_t timestamp) {
    CUBE_LOG_DEBUG("increacre block height!");
    auto node_info_path = std::string("../conf/chain_data.json");
    nlohmann::json chain_data_info;
    try {
        std::ifstream inputFile(node_info_path);
        inputFile >> chain_data_info;
        inputFile.close();
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("json parsed failed, catch exception: %s", e.what());
        return;
    }

    uint32_t current_block_height = chain_data_info["block_info"]["current_block_height"];
    CUBE_LOG_DEBUG("current_block_height: %u", current_block_height);
    chain_data_info["block_info"]["current_block_height"] = current_block_height + 1;
    CETINA_GAUGE_SET(K_P2P_NODE_NODE_BLOCKHEIGHT, chain_data_info["block_info"]["current_block_height"]);
    CUBE_LOG_DEBUG("increace block_height: %u", current_block_height + 1);
    uint64_t current_stable_ts = chain_data_info["block_info"]["current_stable_ts"];
    if (timestamp > current_stable_ts) {
        chain_data_info["block_info"]["current_stable_ts"] = timestamp;
    }

    try {
        std::string tmp_file = node_info_path + ".tmp";
        std::ofstream outputFile(tmp_file);
        outputFile << chain_data_info.dump(4);
        outputFile.close();

        std::rename(tmp_file.c_str(), node_info_path.c_str());
    } catch (const std::exception& e) {
        CUBE_LOG_WARN("json dump failed, catch exception:%s", e.what());
    }
}

void P2PCommand::HandleCmdMessage(const KadKeyPrefix& kadkey_prefix,
                                  const bytes& src_nid,
                                  std::shared_ptr<bytes> raw_data) {
    types::AdminMessage admin_message;
    ssz::SSZObjectView<types::AdminMessage>(ssz::Buffer{raw_data->data(), raw_data->size()}).Unpack(admin_message, 0);
    uint32_t msg_type = admin_message.msg_type;
    std::string p2p_network = admin_message.p2p_network.Acquire<std::string>();
    uint32_t msg_id = admin_message.msg_id;
    auto src_node = admin_message.src_node.Acquire<std::string>();
    auto dest_node = admin_message.dest_node.Acquire<std::string>();
    auto task_id = admin_message.task_id.Acquire<std::string>();
    auto msg = admin_message.msg.Acquire<std::string>();
    CUBE_LOG_DEBUG("current p2p_network: %s", p2p_network.c_str());

    if (is_real_consensus_) {
        switch (TestMessageType(msg_type)) {
            case TestMessageType::KTestValMessage:
            case TestMessageType::KTestBvalMessage:
            case TestMessageType::KTestAggregatedBvalMessage:
            case TestMessageType::KTestPromMessage:
            case TestMessageType::KTestAuxMessage:
            case TestMessageType::KTestAggregatedMainVoteMessage:
            case TestMessageType::KTestValReceiptMessage:
            case TestMessageType::KTestBvalReceiptMessage:
            case TestMessageType::KTestAggregatedBvalReceiptMessage:
            case TestMessageType::KTestPromReceiptMessage:
            case TestMessageType::KTestAuxReceiptMessage:
            case TestMessageType::KTestAggregatedMainVoteReceiptMessage:
            case TestMessageType::KTestPassMessage:
            case TestMessageType::KTestPassReceiptMessage:
            case TestMessageType::KTestSkipMessage:
            case TestMessageType::KTestSkipReceiptMessage:
            case TestMessageType::KTestForwardSkipMessage:
            case TestMessageType::KTestForwardSkipReceiptMessage:
            case TestMessageType::KTestRequestProposalMessage:
            case TestMessageType::KTestResponseProposalMessage: {
                auto msg_str = admin_message.msg.Acquire<std::string>();
                CUBE_LOG_DEBUG("receive consensus message from: %s, msg_type: %u, msg_id: %u",
                               HexEncode(src_node).c_str(),
                               msg_type,
                               msg_id);
                Guard lock(engine_mutex_);
                if (base_engine_) {
                    base_engine_->OnConsensusMessage(src_node,
                                                     decode_message(consensus_spec::toBytes(msg_str), spec_version_));
                }
                return;
            }
            default:
                break;
        }
    }

    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net");
        return;
    }

    switch (TestMessageType(msg_type)) {
        case TestMessageType::KTestForwardProposalReq: {
            CUBE_LOG_DEBUG("HandleForwardProposalReq Handler");
            HandleForwardProposalReq(task_id);
            break;
        }

        case TestMessageType::KTestSendTransactionReq: {
            CUBE_LOG_DEBUG("TransactionMsgReq Handler");
            HandleTransactionMsgReq(p2p_network, task_id);
            break;
        }

        case TestMessageType::KTestSendTransactionNewReq: {
            CUBE_LOG_DEBUG("TransactionMsgNewReq Handler");
            HandleTransactionMsgNewReq(p2p_network, msg);
            break;
        }

        case TestMessageType::KTestForwardTransactionReq: {
            CUBE_LOG_DEBUG("HandleForwardTransactionReq Handler");
            HandleForwardTransactionReq(p2p_network, task_id);
            break;
        }

        case TestMessageType::KTestForwardTransactionNewReq: {
            CUBE_LOG_DEBUG("HandleForwardTransactionNewReq Handler");
            HandleForwardTransactionNewReq(p2p_network, msg);
            break;
        }

        case TestMessageType::KTestSendProposalReq: {
            CUBE_LOG_DEBUG("KTestSendProposalReq Handler");
            HandleProposalMsgReq(p2p_network, task_id, src_node);
            break;
        }
        case TestMessageType::KTestSendProposalRsp: {
            CUBE_LOG_DEBUG("KTestSendProposalRsp Handler");
            HandleProposalMsgRsp(p2p_network, task_id, src_node);
            break;
        }
        case TestMessageType::KTestSendFstVoteReq: {
            CUBE_LOG_DEBUG("KTestSendFstVoteReq Handler");
            HandleFstVoteMsgReq(p2p_network, msg_id, src_node, task_id);
            break;
        }

        case TestMessageType::KTestSendFstVoteRsp: {
            CUBE_LOG_DEBUG("KTestSendFstVoteRsp Handler");
            HandleFstVoteMsgRsp(p2p_network, src_node, task_id);
            break;
        }

        case TestMessageType::KTestSendScdVoteReq: {
            CUBE_LOG_DEBUG("KTestSendScdVoteReq Handler");
            HandleScdVoteMsgReq(p2p_network, msg_id, src_node, task_id);
            break;
        }

        case TestMessageType::KTestSendScdVoteRsp: {
            CUBE_LOG_DEBUG("KTestSendScdVoteRsp Handler");
            HandleScdVoteMsgRsp(p2p_network, task_id, src_node);
            break;
        }
        case TestMessageType::KTestBroadcastBlockHeightReq: {
            CUBE_LOG_DEBUG("KTestBroadcastBlockHeightReq Handler");
            HandleBroadcastBlockHeightReq(src_node, task_id);
            break;
        }

        case TestMessageType::KTestSyncBlockHeightReq: {
            CUBE_LOG_DEBUG("KTestSyncBlockHeightReq Handler");
            HandleSyncBlockHeightReq(p2p_network, src_node, task_id);
            break;
        }

        case TestMessageType::KTestSyncBlockHeightRsp: {
            CUBE_LOG_DEBUG("KTestSyncBlockHeightRsp Handler");
            HandleSyncBlockHeightRsp(p2p_network, src_node, task_id);
            break;
        }

        case TestMessageType::KTestFetchTransactionReq: {
            CUBE_LOG_DEBUG("KTestFetchTransactionReq Handler");
            HandleFetchTransactionReq(p2p_network, src_node, task_id);
            break;
        }
        case TestMessageType::KTestFetchTransactionRsp: {
            CUBE_LOG_DEBUG("KTestFetchTransactionRsp Handler");
            HandleFetchTransactionRsp(p2p_network, src_node, task_id);
            break;
        }
        case TestMessageType::KTestSendThdVoteReq: {
            CUBE_LOG_DEBUG("KTestSendThdVoteReq Handler");
            HandleSendThdVoteReq(p2p_network, src_node, task_id);
            break;
        }

        case TestMessageType::KTestSendUnicastCircleReq: {
            auto src = admin_message.src_node.Acquire<std::string>();
            auto forward_num = std::stoull(admin_message.task_id.Acquire<std::string>());
            uint32_t xnetwork_id = admin_message.xnetwork_id;
            cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
            kad_prefix.xnetwork_id_ = xnetwork_id;
            CUBE_LOG_INFO("KTestSendUnicastCircleReq message type:%u, msg_id:%u, from:%s, task_id: %s",
                          msg_type,
                          msg_id,
                          HexEncode(src).c_str(),
                          HexEncode(task_id).c_str());
            CubeInfo cube_info;
            p2p_net->QueryNetworkInfo(cube_info);
            auto neighbors = cube_info.multi_cubeinfo_[0].neighbors_;

            std::vector<uint32_t> index_vec;
            while (true) {
                uint32_t random_index = RandomUint32() % neighbors.size();
                auto it = std::find(index_vec.begin(), index_vec.end(), random_index);
                if (it == index_vec.end()) {
                    index_vec.push_back(random_index);
                }
                if (index_vec.size() > forward_num) {
                    break;
                }
            }

            for (auto index : index_vec) {
                auto node = neighbors[index].nid_;
                TestSendMsgCircle(p2p_network, node, kad_prefix, msg_id, msg, 0, forward_num);
            }

            // TestSendMsgCircle(p2p_network, src, kad_prefix, msg_id, msg, times);
            break;
        }

        case TestMessageType::KTestSendUnicastReq: {
            auto src = admin_message.src_node.Acquire<std::string>();
            CUBE_LOG_INFO("KTestSendUnicastReq message type:%u, msg_id:%u, from:%s",
                          msg_type,
                          msg_id,
                          HexEncode(src).c_str());
            {
                std::lock_guard<std::mutex> lock(msg_map_mutex_);
                auto it = msg_map_.find(HexEncode(src));
                if (it != msg_map_.end()) {
                    msg_map_[HexEncode(src)][std::to_string(msg_id)] = 1;
                } else {
                    std::map<std::string, uint8_t> dest_map;
                    dest_map[std::to_string(msg_id)] = 1;
                    msg_map_[HexEncode(src)] = dest_map;
                }
            }
            break;
        }
        case TestMessageType::KTestSendDirectMessageReq: {
            auto src = admin_message.src_node.Acquire<std::string>();
            CUBE_LOG_INFO("KTestSendUnicastReq message type:%u, msg_id:%u, from:%s", msg_type, msg_id, src.c_str());
            {
                std::lock_guard<std::mutex> lock(msg_map_mutex_);
                auto it = msg_map_.find(HexEncode(src));
                if (it != msg_map_.end()) {
                    msg_map_[HexEncode(src)][std::to_string(msg_id)] = 1;
                } else {
                    std::map<std::string, uint8_t> dest_map;
                    dest_map[std::to_string(msg_id)] = 1;
                    msg_map_[HexEncode(src)] = dest_map;
                }
            }
            break;
        }
        case TestMessageType::KTestSendBroadcastReq: {
            auto src = admin_message.src_node.Acquire<std::string>();
            {
                std::lock_guard<std::mutex> lock(msg_map_mutex_);
                auto it = msg_map_.find(HexEncode(src));
                if (it != msg_map_.end()) {
                    msg_map_[HexEncode(src)][std::to_string(msg_id)] = 1;
                } else {
                    std::map<std::string, uint8_t> dest_map;
                    dest_map[std::to_string(msg_id)] = 1;
                    msg_map_[HexEncode(src)] = dest_map;
                }
                CUBE_LOG_INFO("KTestSendBroadcastReq message type:%u, from:%s, msg_id:%u, msg_id_result:%u",
                              msg_type,
                              HexSubstr(src).c_str(),
                              msg_id,
                              msg_map_[HexEncode(src)][std::to_string(msg_id)]);
            }
            SendAdminMessage(p2p_network,
                             DefaultKadKeyPrefix,
                             src,
                             msg,
                             TestMessageType::kTestBroadcastMsgRes,
                             msg_id,
                             -1);
            break;
        }

        case TestMessageType::kTestBroadcastMsgRes: {
            std::lock_guard<std::mutex> lock(msg_result_map_mutex_);
            auto src = admin_message.src_node.Acquire<std::string>();
            msg_result_map_[msg][HexEncode(src)] = 1;
            CUBE_LOG_INFO("kTestBroadcastMsgRes message type:%u, from:%s, msg_id:%u, msg_id_result:%u",
                          msg_type,
                          HexSubstr(src).c_str(),
                          msg_id,
                          msg_map_[HexEncode(src)][std::to_string(msg_id)]);
            break;
        }
        case TestMessageType::kTestAddNodeList: {
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::istringstream ss(msg);
            bp::ptree args_root;
            bp::read_json<boost::property_tree::ptree>(ss, args_root);
            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix real_kad_prefix;
            real_kad_prefix.xnetwork_id_ = xnetwork_id;
            auto nodes_root = args_root.get_child("add_nodes");
            std::vector<NodeDetail> nodes;
            for (const auto& item : nodes_root) {
                auto node_item_root = item.second;
                auto protocol_str = node_item_root.get<std::string>("protocol");
                auto ip = node_item_root.get<std::string>("ip");
                auto nid = node_item_root.get<std::string>("nid");
                auto port = node_item_root.get<uint16_t>("port");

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
                nodes.push_back(nd);
            }

            p2p_net->AddNodeList(nodes, real_kad_prefix);
            CUBE_LOG_INFO("HandleCmdMessage kTestAddNodeList msg");
            break;
        }

        case TestMessageType::kTestRemoveNodeList: {
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::istringstream ss(msg);
            bp::ptree args_root;
            bp::read_json<boost::property_tree::ptree>(ss, args_root);
            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix real_kad_prefix;
            real_kad_prefix.xnetwork_id_ = xnetwork_id;
            auto nodes_root = args_root.get_child("remove_nodes");
            std::vector<NodeDetail> nodes;
            for (const auto& item : nodes_root) {
                auto node_item_root = item.second;
                auto protocol_str = node_item_root.get<std::string>("protocol");
                auto ip = node_item_root.get<std::string>("ip");
                auto nid = node_item_root.get<std::string>("nid");
                auto port = node_item_root.get<uint16_t>("port");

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
                nodes.push_back(nd);
            }

            p2p_net->RemoveNodeList(nodes, real_kad_prefix);
            CUBE_LOG_INFO("HandleCmdMessage kTestRemoveNodeList msg");
            break;
        }

        case TestMessageType::kTestUpdateNodeList: {
            std::string msg(admin_message.msg.Data(), admin_message.msg.Size());
            std::istringstream ss(msg);
            bp::ptree args_root;
            bp::read_json<boost::property_tree::ptree>(ss, args_root);
            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix real_kad_prefix;
            real_kad_prefix.xnetwork_id_ = xnetwork_id;
            auto remove_nodes_root = args_root.get_child("remove_nodes");
            std::vector<NodeDetail> remove_nodes;
            for (const auto& item : remove_nodes_root) {
                auto node_item_root = item.second;
                auto protocol_str = node_item_root.get<std::string>("protocol");
                auto ip = node_item_root.get<std::string>("ip");
                auto nid = node_item_root.get<std::string>("nid");
                auto port = node_item_root.get<uint16_t>("port");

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
                remove_nodes.push_back(nd);
            }

            auto add_nodes_root = args_root.get_child("add_nodes");
            std::vector<NodeDetail> add_nodes;
            for (const auto& item : add_nodes_root) {
                auto node_item_root = item.second;
                auto protocol_str = node_item_root.get<std::string>("protocol");
                auto ip = node_item_root.get<std::string>("ip");
                auto nid = node_item_root.get<std::string>("nid");
                auto port = node_item_root.get<uint16_t>("port");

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
                add_nodes.push_back(nd);
            }

            p2p_net->UpdateNodeList(add_nodes, remove_nodes, real_kad_prefix);
            CUBE_LOG_INFO("HandleCmdMessage kTestUpdateNodeList msg");
            break;
        }

        case TestMessageType::kTestAddNetworkWithOptions: {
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
            CUBE_LOG_INFO("HandleCmdMessage kTestAddNetworkWithOptions msg");

            break;
        }

        case TestMessageType::kTestAddNetwork: {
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

            p2p_net->AddNetwork(real_kad_prefix, seeds);
            CUBE_LOG_INFO("HandleCmdMessage kTestAddNetwork msg");

            break;
        }

        case TestMessageType::kTestRemoveNetwork: {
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

        default: {
            CUBE_LOG_WARN("HandleTestMessage invalid message type:%u", msg_type);
            break;
        }
    }
}

void P2PCommand::OnTimerPrintStat() {
    p2p_stat_->PrintStat();
}

void P2PCommand::OnTimerTerminateTestCase() {
    stop_.store(true);
    // reset test mode: Invalid
    test_mode_ = TestModeEnum::Invalid;
    CUBE_LOG_INFO("cube command ontimer terminate testcase");
}

bool P2PCommand::TestWorkingOk() {
    CUBE_LOG_INFO("cube command testworkingok");

    return true;
}

uint32_t P2PCommand::GetNodeType() {
    std::lock_guard<std::mutex> lock(chain_data_mutex_);
    nlohmann::json chain_data_info = GetChainData();
    auto is_consensus = chain_data_info["state_info"]["current_state"]["is_consensus"].get<uint32_t>();
    return is_consensus;
}

uint32_t P2PCommand::GetCurrentBlockHeight() {
    nlohmann::json chain_data_info = GetChainData();
    auto current_block_height = chain_data_info["block_info"]["current_block_height"].get<uint32_t>();
    return current_block_height;
}

std::pair<uint64_t, uint64_t> P2PCommand::GetCurrentBlockHeightAndTimeStamp() {
    nlohmann::json chain_data_info = GetChainData();
    auto current_block_height = chain_data_info["block_info"]["current_block_height"].get<uint64_t>();
    auto current_stable_ts = chain_data_info["block_info"]["current_stable_ts"].get<uint64_t>();
    return {current_block_height, current_stable_ts};
}

std::vector<std::string> P2PCommand::GetChainConsensusNodes() {
    nlohmann::json chain_data_info = GetChainData();
    std::vector<std::string> nid_list;
    for (const auto& node_json : chain_data_info["state_info"]["current_state"]["consensus_nodes"]) {
        nid_list.push_back(node_json.at("nid").get<std::string>());
    }
    return nid_list;
}

std::unordered_map<std::string, bool> P2PCommand::GetChainConsensusNodeMap() {
    nlohmann::json chain_data_info = GetChainData();
    std::unordered_map<std::string, bool> nid_map;
    for (const auto& node_json : chain_data_info["state_info"]["current_state"]["consensus_nodes"]) {
        nid_map.emplace(node_json.at("nid").get<std::string>(), true);
    }
    return nid_map;
}

nlohmann::json P2PCommand::GetChainData() {
    nlohmann::json chain_data_info;
    auto node_info_path = std::string("../conf/chain_data.json");
    try {
        if (!FileExists(node_info_path)) {
            CUBE_LOG_WARN("Don't find node_info_path!");
            return chain_data_info;
        }
        std::ifstream inputFile(node_info_path);
        inputFile >> chain_data_info;
        inputFile.close();
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("json parsed failed, catch exception: %s", e.what());
        return chain_data_info;
    }
    return chain_data_info;
}

bool P2PCommand::TestSendTransactionMsg(std::string p2p_network, const std::string& transactionmsg) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    uint32_t send_thread_count;
    uint32_t circle_interval;
    {
        std::lock_guard<std::mutex> lock(chain_data_mutex_);
        auto chain_data_info = GetChainData();
        send_thread_count = chain_data_info["meta"]["transaction"]["send_thread_count"].get<uint32_t>();
        circle_interval = chain_data_info["meta"]["transaction"]["circle_interval"].get<uint32_t>();
    }

    auto perf_send_msg = [this, p2p_net, p2p_network, circle_interval, transactionmsg](uint32_t thread_index) {
        SetCurrentThreadName(("cube_perf_sd_" + std::to_string(thread_index)).c_str());
        CUBE_LOG_DEBUG("msg101: ");
        auto host_addr = p2p_net->global_host_->GetNid();
        CUBE_LOG_DEBUG("msg102: ");

        while (perf_send_msg_.load()) {
            try {
                std::this_thread::sleep_for(std::chrono::milliseconds(circle_interval));
                CUBE_LOG_DEBUG("msg103: ");
                auto nid_list = GetChainConsensusNodes();
                CUBE_LOG_DEBUG("msg104: ");
                std::random_device rd;
                std::mt19937 gen(rd());
                std::uniform_int_distribution<> dis(0, nid_list.size() - 1);
                CUBE_LOG_DEBUG("msg105: ");
                int random_index = dis(gen);
                auto random_nid = nid_list[random_index];
                CUBE_LOG_DEBUG("msg106: ");
                auto msg_id = TestMsgIdIns.Id();
                CUBE_LOG_DEBUG("random_nid :%s,  host_addr: %s", random_nid.c_str(), HexEncode(host_addr).c_str());

                if (GetNodeType() == 1) {
                    transaction_msg_cache_.put(transactionmsg, 0);
                    CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_.size());
                    CUBE_LOG_DEBUG("insert transaction msg:%u in transaction_msg_map_, from: %s",
                                   msg_id,
                                   HexEncode(host_addr).c_str());
                    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
                    kad_prefix.xnetwork_id_ = 1;
                    auto task_id = random_nid + "_" + std::to_string(msg_id);
                    CUBE_LOG_DEBUG("send transaction msg[%s].", task_id.c_str());
                    SendBroadcastMsg(p2p_network,
                                     kad_prefix,
                                     transactionmsg,
                                     NetworkPriority::kLEVEL0,
                                     KTestSendTransactionReq,
                                     task_id,
                                     msg_id);
                } else {
                    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
                    kad_prefix.xnetwork_id_ = 0;
                    auto task_id = random_nid + "_" + std::to_string(msg_id);
                    CUBE_LOG_DEBUG("forward transaction msg[%s].", task_id.c_str());
                    std::vector<bytes> address_list;
                    for (const auto& node_nid : nid_list) {
                        CUBE_LOG_DEBUG("QueryNeighborsInfo node[%s]", node_nid.c_str());
                        auto nd = HexDecode(node_nid);
                        address_list.push_back({nd.begin(), nd.end()});
                    }

                    SendMulticastMessage(p2p_network,
                                         kad_prefix,
                                         transactionmsg,
                                         NetworkPriority::kLEVEL0,
                                         KTestForwardTransactionReq,
                                         task_id,
                                         address_list,
                                         msg_id);
                }

            } catch (std::exception& error) {
                CUBE_LOG_WARN("perf send msg failed, catch exception:%s", error.what());
            }
        }
    };
    for (uint32_t i = 0; i < send_thread_count; ++i) {
        auto th = std::thread(perf_send_msg, i);
        th.detach();
        CUBE_LOG_DEBUG("perf-%u thread is running.", i);
    }
    return true;
}

bool P2PCommand::TestSendTransactionMsgNew(std::string p2p_network, const std::string& transactionmsg) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    auto host_addr = p2p_net->global_host_->GetNid();

    try {
        auto nid_list = GetChainConsensusNodes();
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, nid_list.size() - 1);
        int random_index = dis(gen);
        auto random_nid = nid_list[random_index];
        auto msg_id = TestMsgIdIns.Id();
        CUBE_LOG_DEBUG("random_nid :%s,  host_addr: %s", random_nid.c_str(), HexEncode(host_addr).c_str());

        if (GetNodeType() == 1) {
            transaction_msg_cache_new_.put(transactionmsg, 0);
            CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_new_.size());
            CUBE_LOG_DEBUG("insert transaction msg:%u in transaction_msg_cache_new_, from: %s",
                           msg_id,
                           HexEncode(host_addr).c_str());
            cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
            kad_prefix.xnetwork_id_ = 1;
            auto task_id = std::to_string(msg_id);
            CUBE_LOG_DEBUG("send transaction msg[%s].", task_id.c_str());
            SendBroadcastMsg(p2p_network,
                             kad_prefix,
                             transactionmsg,
                             NetworkPriority::kLEVEL0,
                             KTestSendTransactionNewReq,
                             task_id,
                             msg_id);
        } else {
            cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
            kad_prefix.xnetwork_id_ = 0;
            auto task_id = std::to_string(msg_id);
            CUBE_LOG_DEBUG("forward transaction msg[%s].", task_id.c_str());
            std::vector<bytes> address_list;
            for (const auto& node_nid : nid_list) {
                CUBE_LOG_DEBUG("QueryNeighborsInfo node[%s]", node_nid.c_str());
                auto nd = HexDecode(node_nid);
                address_list.push_back({nd.begin(), nd.end()});
            }

            SendMulticastMessage(p2p_network,
                                 kad_prefix,
                                 transactionmsg,
                                 NetworkPriority::kLEVEL0,
                                 KTestForwardTransactionNewReq,
                                 task_id,
                                 address_list,
                                 msg_id);
        }
    } catch (std::exception& error) {
        CUBE_LOG_WARN("perf send msg failed, catch exception:%s", error.what());
    }

    return true;
}

bool P2PCommand::TestSendTransactionMsgNewWithPerf(std::string p2p_network, const std::string& transactionmsg) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    uint32_t send_thread_count;
    uint32_t circle_interval;
    {
        std::lock_guard<std::mutex> lock(chain_data_mutex_);
        auto chain_data_info = GetChainData();
        send_thread_count = chain_data_info["meta"]["transaction"]["send_thread_count"].get<uint32_t>();
        circle_interval = chain_data_info["meta"]["transaction"]["circle_interval"].get<uint32_t>();
    }

    auto perf_send_msg = [this, p2p_net, p2p_network, circle_interval, transactionmsg](uint32_t thread_index) {
        SetCurrentThreadName(("cube_perf_nsd_" + std::to_string(thread_index)).c_str());
        auto host_addr = p2p_net->global_host_->GetNid();

        while (perf_send_msg_new_.load()) {
            try {
                std::this_thread::sleep_for(std::chrono::milliseconds(circle_interval));
                auto nid_list = GetChainConsensusNodes();
                std::random_device rd;
                std::mt19937 gen(rd());
                std::uniform_int_distribution<> dis(0, nid_list.size() - 1);
                int random_index = dis(gen);
                auto random_nid = nid_list[random_index];
                auto msg_id = TestMsgIdIns.Id();
                CUBE_LOG_DEBUG("random_nid :%s,  host_addr: %s", random_nid.c_str(), HexEncode(host_addr).c_str());

                bp::ptree msg_root;
                std::istringstream ss(transactionmsg);
                bp::read_json<boost::property_tree::ptree>(ss, msg_root);
                auto& data_root = msg_root.get_child("data");
                data_root.erase("content");
                std::string hex_random_str = HexEncode(RandomString(64) + host_addr);
                boost::hash<std::string> string_hash;
                uint32_t hex_random_str_hash = string_hash(hex_random_str);
                std::string new_content = std::to_string(hex_random_str_hash) + "_" + hex_random_str;
                data_root.put("content", new_content);
                std::stringstream ssout;
                bp::write_json<bp::ptree>(ssout, msg_root, false);
                auto new_transactionmsg = ssout.str();

                if (GetNodeType() == 1) {
                    transaction_msg_cache_new_.put(new_transactionmsg, 0);
                    CETINA_GAUGE_SET(K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE, transaction_msg_cache_new_.size());
                    CUBE_LOG_DEBUG("insert transaction msg_id:%u hash:%u in transaction_msg_cache_new_, from: %s",
                                   msg_id,
                                   hex_random_str_hash,
                                   HexEncode(host_addr).c_str());
                    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
                    kad_prefix.xnetwork_id_ = 1;
                    auto task_id = std::to_string(msg_id);
                    CUBE_LOG_DEBUG("send transaction msg[%u].", hex_random_str_hash);
                    SendBroadcastMsg(p2p_network,
                                     kad_prefix,
                                     new_transactionmsg,
                                     NetworkPriority::kLEVEL0,
                                     KTestSendTransactionNewReq,
                                     task_id,
                                     msg_id);
                } else {
                    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
                    kad_prefix.xnetwork_id_ = 0;
                    auto task_id = random_nid + "_" + std::to_string(msg_id);
                    CUBE_LOG_DEBUG("forward transaction msg[%u].", hex_random_str_hash);
                    std::vector<bytes> address_list;
                    for (const auto& node_nid : nid_list) {
                        CUBE_LOG_DEBUG("QueryNeighborsInfo node[%s]", node_nid.c_str());
                        auto nd = HexDecode(node_nid);
                        address_list.push_back({nd.begin(), nd.end()});
                    }

                    SendMulticastMessage(p2p_network,
                                         kad_prefix,
                                         new_transactionmsg,
                                         NetworkPriority::kLEVEL0,
                                         KTestForwardTransactionNewReq,
                                         task_id,
                                         address_list,
                                         msg_id);
                }

            } catch (std::exception& error) {
                CUBE_LOG_WARN("perf send msg failed, catch exception:%s", error.what());
            }
        }
    };
    for (uint32_t i = 0; i < send_thread_count; ++i) {
        auto th = std::thread(perf_send_msg, i);
        th.detach();
        CUBE_LOG_DEBUG("perf-%u thread is running.", i);
    }
    return true;
}

bool P2PCommand::TestSendDirectMessage(std::string p2p_network,
                                       const std::string& dest_addr,
                                       const KadKeyPrefix& kad_prefix,
                                       uint32_t msg_id,
                                       std::string msg) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    uint32_t msg_type = KTestSendDirectMessageReq;

    auto host_addr = p2p_net->global_host_->GetNid();
    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = dest_addr;
    admin_message.p2p_network = p2p_network;
    admin_message.msg = msg;
    admin_message.msg_type = msg_type;
    uint64_t timestamp = 0;
    if (msg_id == 0) {
        msg_id = TestMsgIdIns.Id();
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        admin_message.timestamp = timestamp;
    }
    admin_message.msg_id = msg_id;
    admin_message.owd = -1;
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
    uint32_t priority = NetworkPriority::kLEVEL0;
    auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, priority, kCubeTestCmdMsg);
    if (status != CubeErrorCode::kSuccess) {
        CUBE_LOG_ERROR("SendMessage Error, msg_id:%u", msg_id);
        return false;
    }
    CUBE_LOG_INFO("SendMessage Successful, msg_id:%u", msg_id);
    return true;
}

bool P2PCommand::TestSendUnicast(std::string p2p_network,
                                 const std::string& dest_addr,
                                 const KadKeyPrefix& kad_prefix,
                                 uint32_t msg_id,
                                 std::string msg) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    uint32_t msg_type = KTestSendUnicastReq;

    auto host_addr = p2p_net->global_host_->GetNid();

    if (host_addr == dest_addr) {
        CUBE_LOG_WARN("host_addr can't send dest_addr!");
    }

    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = dest_addr;
    admin_message.p2p_network = p2p_network;
    admin_message.msg = msg;
    admin_message.msg_type = msg_type;
    uint64_t timestamp = 0;
    if (msg_id == 0) {
        msg_id = TestMsgIdIns.Id();
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        admin_message.timestamp = timestamp;
    }
    admin_message.msg_id = msg_id;
    admin_message.owd = -1;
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
    uint32_t priority = NetworkPriority::kLEVEL0;
    auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, priority, kCubeTestCmdMsg);
    if (status != CubeErrorCode::kSuccess) {
        CUBE_LOG_ERROR("SendMessage Error, msg_id:%u", msg_id);
        return false;
    }
    CUBE_LOG_INFO("SendMessage Successful, msg_id:%u", msg_id);
    return true;
}

bool P2PCommand::SendUnicastMsg(std::string p2p_network,
                                const std::string& dest_addr,
                                const KadKeyPrefix& kad_prefix,
                                uint32_t msg_id,
                                std::string msg,
                                uint32_t msg_type,
                                uint32_t priority,
                                std::string task_id) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    auto host_addr = p2p_net->global_host_->GetNid();

    if (host_addr == dest_addr) {
        CUBE_LOG_WARN("host_addr can't send dest_addr!");
    }

    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = dest_addr;
    admin_message.p2p_network = p2p_network;
    admin_message.task_id = task_id;
    admin_message.msg = msg;
    admin_message.msg_type = msg_type;
    uint64_t timestamp = 0;
    if (msg_id == 0) {
        msg_id = TestMsgIdIns.Id();
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        admin_message.timestamp = timestamp;
    }
    admin_message.msg_id = msg_id;
    admin_message.owd = -1;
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
    auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, priority, kCubeTestCmdMsg);
    if (status != CubeErrorCode::kSuccess) {
        CUBE_LOG_ERROR("SendMessage Error, msg_id:%u", msg_id);
        return false;
    }
    CUBE_LOG_INFO("SendMessage Successful, msg_id:%u", msg_id);
    return status;
}

bool P2PCommand::TestSendMsgCircle(std::string p2p_network,
                                   const std::string& dest_addr,
                                   const KadKeyPrefix& kad_prefix,
                                   uint32_t msg_id,
                                   std::string msg,
                                   uint64_t times,
                                   uint32_t forward_num) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    uint32_t msg_type = KTestSendUnicastCircleReq;

    auto host_addr = p2p_net->global_host_->GetNid();

    if (host_addr == dest_addr) {
        CUBE_LOG_WARN("host_addr can't send dest_addr!");
        return false;
    }

    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = dest_addr;
    admin_message.p2p_network = p2p_network;
    admin_message.msg = msg;
    admin_message.msg_type = msg_type;
    admin_message.task_id = std::to_string(forward_num);
    CUBE_LOG_DEBUG("times: %llu", times);
    uint64_t timestamp = 0;
    if (msg_id == 0) {
        msg_id = TestMsgIdIns.Id();
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        admin_message.timestamp = timestamp;
    }
    admin_message.msg_id = msg_id;
    admin_message.owd = -1;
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
    uint32_t priority = NetworkPriority::kLEVEL0;
    auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, priority, kCubeTestCmdMsg);
    if (status != CubeErrorCode::kSuccess) {
        CUBE_LOG_ERROR("SendMessage Error, msg_id:%u", msg_id);
        return false;
    }
    CUBE_LOG_INFO("SendMessage Successful, msg_id:%u", msg_id);
    return true;
}

bool P2PCommand::SendAdminMessage(std::string p2p_network,
                                  const KadKeyPrefix& kadkey_prefix,
                                  const std::string& dest_addr,
                                  const std::string& msg,
                                  uint32_t msg_type,
                                  uint32_t msg_id,
                                  uint32_t owd) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    auto host_addr = p2p_net->global_host_->GetNid();
    types::AdminMessage admin_message;
    admin_message.src_node = host_addr;
    admin_message.dest_node = dest_addr;
    admin_message.msg = msg;
    admin_message.p2p_network = p2p_network;
    admin_message.msg_type = msg_type;
    uint64_t timestamp = 0;
    if (msg_id == 0) {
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
    auto status =
        p2p_net->SendMessage(kadkey_prefix, dest_addr_bytes, ss_bytes, NetworkPriority::kLEVEL0, kCubeTestCmdMsg);
    if (status == CubeErrorCode::kSuccess) {
        return true;
    }
    return false;
}

bool P2PCommand::TestMsgidResult(bp::ptree& res, uint32_t msg_id, const std::string& hex_dest_node) {
    auto msg_id_result = msg_map_[hex_dest_node][std::to_string(msg_id)];
    CUBE_LOG_INFO("TestMsgidResult: hex_dest_node:%s, msg_id:%u, msg_id_result:%u",
                  hex_dest_node.c_str(),
                  msg_id,
                  msg_id_result);
    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put("msg_id_result", msg_id_result);
    res.put_child("response", response_root);

    return true;
}

bool P2PCommand::TestClearMsgResult(bp::ptree& res) {
    msg_map_.clear();
    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put("info", "msg result clear success");
    res.put_child("response", response_root);
    CUBE_LOG_INFO("msg result clear success");
    return true;
}

bool P2PCommand::TestInitializeWithContent(std::string p2p_network,
                                           std::string config_path,
                                           std::string node_str,
                                           uint64_t network_id,
                                           std::string verification_info,
                                           std::string private_key_file,
                                           std::string private_key_content,
                                           std::string key_passwd,
                                           std::string nid,
                                           uint16_t tcp_port) {
    CUBE_LOG_DEBUG("TestInitializeWithContent start");
    auto p2p_net = std::make_shared<P2pNetworkImpl>();
    network_map_[p2p_network] = p2p_net;
    for (const auto& pair : callbacks_) {
        uint32_t key = pair.first;
        auto callback = pair.second;
        p2p_net->RegisterMessageHandler(callback, key);
    }

    std::string config_str = "";
    if (FileExists(config_path)) {
        ReadFileContent(config_path, config_str);
    } else {
        CUBE_LOG_WARN("config_path[%s] not found!", config_path.c_str());
        return false;
    }

    if (!p2p_net->InitializeWithContent(config_str,
                                        network_id,
                                        verification_info,
                                        private_key_file,
                                        private_key_content,
                                        key_passwd,
                                        HexDecode(nid),
                                        tcp_port)) {
        CUBE_LOG_ERROR("p2p_net init with content failed, config_str: %s", config_str.c_str());
        return false;
    }
    CUBE_LOG_DEBUG("current node_str is %s", node_str.c_str());
    if (node_str != std::string("")) {
        CUBE_LOG_DEBUG("start init network...");
        auto config_path = std::string("../conf/node_info.conf");
        WriteFileContent(config_path, node_str);
    } else {
        CUBE_LOG_DEBUG("current node_str is empty, skip init network");
    }
    CUBE_LOG_DEBUG("TestInitialize end");

    return true;
}

bool P2PCommand::TestInitializeWithContentLikeChain(std::string p2p_network,
                                                     std::string config_path,
                                                     std::string node_str,
                                                     uint64_t network_id) {
    CUBE_LOG_DEBUG("TestInitializeWithContentLikeChain start");
    auto p2p_net = std::make_shared<P2pNetworkImpl>();
    network_map_[p2p_network] = p2p_net;
    for (const auto& pair : callbacks_) {
        uint32_t key = pair.first;
        auto callback = pair.second;
        p2p_net->RegisterMessageHandler(callback, key);
    }

    CUBE_LOG_DEBUG("msg11");

    std::string config_str = "";
    if (FileExists(config_path)) {
        ReadFileContent(config_path, config_str);
    } else {
        CUBE_LOG_WARN("config_path[%s] not found!", config_path.c_str());
        return false;
    }
    CUBE_LOG_DEBUG("msg12");

    if (!p2p_net->InitializeWithContent(config_str, network_id)) {
        CUBE_LOG_ERROR("p2p_net init with content failed, config_str: %s", config_str.c_str());
        return false;
    }
    CUBE_LOG_DEBUG("TestInitialize end");

    auto write_callback = [this](const std::string& file, const std::string& content) -> bool {
        try {
            std::string tmp_file = file + ".tmp";
            std::ofstream os(tmp_file, std::ios::trunc | std::ios::binary);
            if (!os) {
                return false;
            }

            os.write(reinterpret_cast<char const*>(content.data()), content.size());
            os.close();

            std::rename(tmp_file.c_str(), file.c_str());
        } catch (const std::exception& e) {
            CUBE_LOG_ERROR("write_callback failed, catch exception:%s", e.what());
            return false;
        }

        return true;
    };

    if (node_str != std::string("")) {
        CUBE_LOG_DEBUG("start init network...");
        auto genesis_config_path = std::string("../conf/genesis.json");
        // WriteFileContent(genesis_config_path, node_str);
        write_callback(genesis_config_path, node_str);
        auto chain_data_config_path = std::string("../conf/chain_data.json");
        // WriteFileContent(chain_data_config_path, node_str);
        write_callback(chain_data_config_path, node_str);
    }

    return true;
}

bool P2PCommand::TestInitialize(std::string p2p_network, std::string config_path, uint64_t network_id) {
    CUBE_LOG_DEBUG("TestInitialize start");
    auto p2p_net = std::make_shared<P2pNetworkImpl>();
    network_map_[p2p_network] = p2p_net;
    for (const auto& pair : callbacks_) {
        uint32_t key = pair.first;
        auto callback = pair.second;
        p2p_net->RegisterMessageHandler(callback, key);
    }

    if (!p2p_net->Initialize(config_path, network_id)) {
        CUBE_LOG_ERROR("p2p_net init failed");
        return false;
    }
    CUBE_LOG_DEBUG("TestInitialize end");
    return true;
}

/*
  {
    "request": {
      "command": "testlightnetworkinitialize",
      "args": {
        "p2p_network": "lightnet_name",  // Will actually be used as the lightnet network name
        "config_path": "../conf/lightnet.conf",
        "http_port": 8080,
        "ws_port": 9090
      }
    }
  }
*/
bool P2PCommand::TestLightNetworkInitialize(std::string lightnet_network,
                                            std::string config_path,
                                            uint16_t http_port,
                                            uint16_t ws_port) {
    CUBE_LOG_DEBUG("TestLightNetworkInitialize start");
    auto light_net = std::make_shared<lightnet::LightNetwork>();
    lightnet_map_[lightnet_network] = light_net;

    if (!light_net->Initialize(config_path, http_port, ws_port)) {
        CUBE_LOG_ERROR("light_net init failed");
        return false;
    }

    // Register the router's message handler with LightNetwork
    light_net->RegisterHttpMessageHandler([this](std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
        test_lightnet_->HandleHttpMessage(ctx);
    });
    light_net->RegisterWsMessageHandler([this](std::shared_ptr<cubenet::lightnet::WsLightContext> ctx) {
        test_lightnet_->HandleWsMessage(ctx);
    });

    if (!light_net->Startup()) {
        CUBE_LOG_ERROR("light_net startup failed");
        return false;
    }
    CUBE_LOG_DEBUG("TestLightNetworkInitialize end");
    return true;
}

bool P2PCommand::TestLightNetworkShutdown(std::string lightnet_network) {
    CUBE_LOG_DEBUG("TestLightNetworkShutdown start");
    auto it = lightnet_map_.find(lightnet_network);
    if (it == lightnet_map_.end()) {
        CUBE_LOG_WARN("Don't find light_net!");
        return false;
    }
    auto light_net = it->second;
    if (!light_net->Shutdown()) {
        CUBE_LOG_ERROR("light_net shutdown failed");
        return false;
    }
    CUBE_LOG_DEBUG("TestLightNetworkShutdown end");
    lightnet_map_.erase(lightnet_network);
    return true;
}

bool P2PCommand::TestShutdown(std::string p2p_network) {
    CUBE_LOG_DEBUG("TestShutdown start");
    auto it = network_map_.find(p2p_network);
    if (it == network_map_.end()) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    auto p2p_net = it->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    if (!p2p_net->Shutdown()) {
        CUBE_LOG_ERROR("p2p_net start failed");
        return false;
    }
    CUBE_LOG_DEBUG("TestShutdown end");
    network_map_.erase(p2p_network);
    p2p_stat_->Reset();
    return true;
}

bool P2PCommand::TestCheckNodeExistAndReachable(std::string p2p_network, const std::string& nid) {
    CUBE_LOG_DEBUG("TestCheckNodeExistAndReachable start");
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    if (!p2p_net->CheckNodeExistAndReachable(HexDecode(nid))) {
        CUBE_LOG_ERROR("p2p_net CheckNodeExistAndReachable failed");
        return false;
    }
    CUBE_LOG_DEBUG("TestCheckNodeExistAndReachable end");
    return true;
}

bool P2PCommand::TestStartUp(std::string p2p_network, uint64_t is_consensus) {
    CUBE_LOG_DEBUG("TestStartUp start");
    for (const auto& pair : network_map_) {
        std::cout << pair.first << std::endl;
        CUBE_LOG_DEBUG("network_map key: %s", pair.first.c_str());
    }
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    auto node_info_path = std::string("../conf/node_info.conf");
    if (FileExists(node_info_path)) {
        CUBE_LOG_DEBUG("init network...");
        auto init_network = [this, node_info_path, p2p_net, is_consensus]() {
            CUBE_LOG_DEBUG("TestStartUp start");
            try {
                if (p2p_net->Startup()) {
                    CUBE_LOG_DEBUG("start init network...");
                    std::string node_info_str = "";
                    bp::ptree node_info_root;
                    bp::read_json<boost::property_tree::ptree>(node_info_path, node_info_root);
                    CUBE_LOG_DEBUG("start add root nodes");

                    auto state_nodes_root = node_info_root.get_child("state_info");
                    auto current_state_nodes_root = state_nodes_root.get_child("current_state");
                    auto nodes_root = current_state_nodes_root.get_child("consensus_nodes");

                    KadKeyPrefix root_kad_prefix;
                    root_kad_prefix.xnetwork_id_ = 0;

                    std::vector<NodeDetail> add_nodes;
                    std::vector<NodeDetail> seeds;
                    std::vector<NodeDetail> update_add_nodes;
                    auto count = 0;
                    for (const auto& item : nodes_root) {
                        auto node_item_root = item.second;
                        auto protocol_str = node_item_root.get<std::string>("protocol");
                        auto ip = node_item_root.get<std::string>("ip");
                        auto nid = node_item_root.get<std::string>("nid");
                        auto port = node_item_root.get<uint16_t>("port");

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
                        if (count < 4) {
                            seeds.push_back(nd);
                        }
                        if (count < 64) {
                            update_add_nodes.push_back(nd);
                        };

                        add_nodes.push_back(nd);
                        ++count;
                    }

                    p2p_net->AddNodeList(seeds, root_kad_prefix);
                    if (is_consensus != 0) {
                        CUBE_LOG_DEBUG("is_consensus: 0, don't create consensus kad_prefix.");
                    } else {
                        CUBE_LOG_DEBUG("start add consensus network...");
                        KadKeyPrefix consensus_kad_prefix;
                        consensus_kad_prefix.xnetwork_id_ = 1;
                        SubNetworkRoutingOptions subnet_routing_options;
                        subnet_routing_options.p2p_mesh_type_ = "full";
                        subnet_routing_options.max_in_degree_nodes_ = 100;
                        subnet_routing_options.max_out_degree_nodes_ = 100;
                        p2p_net->AddNetwork(consensus_kad_prefix, seeds, subnet_routing_options);

                        CUBE_LOG_DEBUG("start update consensus nodes...");
                        std::vector<NodeDetail> remove_nodes;
                        p2p_net->UpdateNodeList(seeds, remove_nodes, consensus_kad_prefix);
                    }
                } else {
                    CUBE_LOG_ERROR("p2p_net start failed");
                }

            } catch (std::exception& error) {
                CUBE_LOG_WARN("handle transaction req msg, catch exception:%s", error.what());
            }
        };

        auto th = std::thread(init_network);
        th.detach();
        CUBE_LOG_DEBUG("init network thread is running.");
    } else {
        if (p2p_net->Startup()) {
            CUBE_LOG_DEBUG("start network success...");
            return true;
        }
        return false;
    }
    return true;
}

bool P2PCommand::TestStartUpLikeChain(std::string p2p_network) {
    CUBE_LOG_DEBUG("TestStartUpLikeChain start");
    for (const auto& pair : network_map_) {
        std::cout << pair.first << std::endl;
        CUBE_LOG_DEBUG("network_map key: %s", pair.first.c_str());
    }
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    const std::string filePath = "../conf/" + p2p_network + ".conf";
    std::ifstream inputFile(filePath);
    nlohmann::json j;
    inputFile >> j;
    auto host_nid = j["cubenet"]["p2p"]["nid"].get<std::string>();
    inputFile.close();

    auto node_info_path = std::string("../conf/chain_data.json");

    uint64_t current_block_height = 0;
    uint64_t current_stable_ts = 0;
    {
        // first try read from json
        std::lock_guard<std::mutex> lock(chain_data_mutex_);
        auto current_block_info = GetCurrentBlockHeightAndTimeStamp();
        current_block_height = current_block_info.first;
        current_stable_ts = current_block_info.second;
    }

    CreateWALStorage("../consensus_storage");
    std::string db_path = "../block_storage";
    std::string createcommand = "mkdir -p " + db_path;
    std::ignore = system(createcommand.c_str());
    bool enable_compaction = true;
    block_storage_ = std::make_unique<LocalStorage>();
    if (!block_storage_->Configure(db_path, enable_compaction)) {
        printf("create db failed");
        abort();
    }

    {
        // try read from rocksdb
        bytes key;
        key.emplace_back(DBKeyConstant::LATEST_STABLE);
        bytes value;
        if (block_storage_->Get(key, value) != LOCALSTORAGE_ERROR_OK) {
            CUBE_LOG_ERROR("get latest block height fail");
        } else {
            auto* ptr = reinterpret_cast<const uint8_t*>(value.data());
            current_block_height = cubenet::Readu64_be(bytes(ptr, ptr + 8));
            ptr += 8;
            current_stable_ts = cubenet::Readu64_be(bytes(ptr, ptr + 8));
        }
    }
    CUBE_LOG_INFO("init read storage, last stable seq: %llu, timestamp: %llu", current_block_height, current_stable_ts);

    if (FileExists(node_info_path)) {
        CUBE_LOG_DEBUG("init network...");
        auto init_network = [this, node_info_path, p2p_net, host_nid]() {
            SetCurrentThreadName("cube_init_net");
            CUBE_LOG_DEBUG("TestStartUp start");
            try {
                if (p2p_net->Startup()) {
                    CUBE_LOG_DEBUG("start init network...");
                    std::string node_info_str = "";
                    bp::ptree node_info_root;
                    bp::read_json<boost::property_tree::ptree>(node_info_path, node_info_root);
                    CUBE_LOG_DEBUG("start add root nodes");

                    KadKeyPrefix root_kad_prefix;
                    root_kad_prefix.xnetwork_id_ = 0;
                    auto state_nodes_root = node_info_root.get_child("state_info");
                    auto current_state_nodes_root = state_nodes_root.get_child("current_state");
                    auto consensus_nodes_root = current_state_nodes_root.get_child("consensus_nodes");
                    CUBE_LOG_DEBUG("msg101");
                    std::vector<NodeDetail> consensus_nodes;
                    auto is_consensus = 0;
                    auto count = 0;
                    CUBE_LOG_DEBUG("msg102");
                    for (const auto& item : consensus_nodes_root) {
                        auto node_item_root = item.second;
                        auto protocol_str = node_item_root.get<std::string>("protocol");
                        auto ip = node_item_root.get<std::string>("ip");
                        auto nid = node_item_root.get<std::string>("nid");
                        auto port = node_item_root.get<uint16_t>("port");

                        if (host_nid == nid) {
                            is_consensus = 1;
                        }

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
                        consensus_nodes.push_back(nd);
                        ++count;
                    }

                    CUBE_LOG_DEBUG("msg103");

                    std::ifstream inputFile(node_info_path);
                    nlohmann::json chain_data_info;
                    inputFile >> chain_data_info;
                    CUBE_LOG_DEBUG("msg104");
                    inputFile.close();

                    CUBE_LOG_DEBUG("msg105");
                    chain_data_info["state_info"]["current_state"]["is_consensus"] = is_consensus;
                    std::ofstream outputFile(node_info_path);
                    outputFile << chain_data_info.dump(4);
                    outputFile.close();

                    CUBE_LOG_DEBUG("msg106");

                    p2p_net->AddNodeList(consensus_nodes, root_kad_prefix);
                    if (is_consensus != 1) {
                        CUBE_LOG_DEBUG("is_consensus: 0, don't create consensus kad_prefix.");
                    } else {
                        CUBE_LOG_DEBUG("start add consensus network...");
                        KadKeyPrefix consensus_kad_prefix;
                        consensus_kad_prefix.xnetwork_id_ = 1;
                        SubNetworkRoutingOptions subnet_routing_options;
                        subnet_routing_options.p2p_mesh_type_ = "full";
                        subnet_routing_options.max_in_degree_nodes_ = 100;
                        subnet_routing_options.max_out_degree_nodes_ = 100;
                        p2p_net->AddNetwork(consensus_kad_prefix, consensus_nodes, subnet_routing_options);
                        CUBE_LOG_DEBUG("start add consensus nodes...");
                        p2p_net->AddNodeList(consensus_nodes, consensus_kad_prefix);
                    }
                } else {
                    CUBE_LOG_ERROR("p2p_net start failed");
                }

            } catch (std::exception& error) {
                CUBE_LOG_WARN("TestStartUpLikeChain, catch exception:%s", error.what());
            }
        };

        auto th = std::thread(init_network);
        th.detach();
        CUBE_LOG_DEBUG("init network thread is running.");
    } else {
        if (p2p_net->Startup()) {
            CUBE_LOG_DEBUG("start network success...");
            return true;
        }
        return false;
    }
    CUBE_LOG_DEBUG("ssss: %u", p2p_net->global_host_->GetNodeEndPoints().size());
    if (is_real_consensus_) {
        // send_message_worker;
        const int worker_number = 8;
        for (int i = 0; i < worker_number; ++i) {
            send_message_worker_.emplace_back([this]() {
                while (true) {
                    std::pair<consensus_spec::NodeId, consensus_spec::MessagePtr> msg_item;
                    if (!msg_queue_.pop(msg_item)) {
                        // Queue has stopped
                        break;
                    }
                    if (msg_item.first.empty()) {
                        this->BroadcastConsensusMessage(msg_item.second);
                    } else {
                        this->SendConsensusMessage(msg_item.first, msg_item.second);
                    }
                }
            });
        }

        PrepareValidatorsAndExecutor(HexDecode(host_nid), current_block_height);
        if (validator_crypto_manager_.peer_pubkey_map_->count(HexDecode(host_nid)) == 0) {
            CUBE_LOG_INFO("I'm not a validator, no consensus");
        } else {
            if (!CreateMyTumblerEngineBase(HexDecode(host_nid), current_block_height, current_stable_ts)) {
                CUBE_LOG_ERROR("create mytumbler engine base fail");
                return false;
            }
        }
        // Consensus results that are not yet stable are directly put into executor
        std::map<uint64_t, std::pair<types::ConsensusResult, std::string>> consensus_results;
        ReadConsensusResult(last_stable_seq_.load() + 1, last_raw_seq_.load(), consensus_results);
        for (const auto& it : consensus_results) {
            chain_executor_->PutConsensusResult(it.first, it.second.first, it.second.second);
        }
        PrepareMyTumblerProposeTh();
    } else {
        HandleTransactionReqMsgTh();
    }
    HandleBroadcastBlockHeightReqMsgTh();
    HandleSyncBlockHeightReqMsgTh();

    return true;
}

bool P2PCommand::TestSendBroadcast(std::string p2p_network,
                                   const KadKeyPrefix& kadkey_prefix,
                                   uint32_t msg_id,
                                   std::string msg,
                                   uint32_t send_times) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    for (uint32_t i = 0; i < send_times; ++i) {
        types::AdminMessage admin_message;
        uint32_t msg_type = KTestSendBroadcastReq;
        auto host_addr = p2p_net->global_host_->GetNid();
        admin_message.src_node = host_addr;
        admin_message.dest_node = std::string("");
        admin_message.msg = msg;
        admin_message.p2p_network = p2p_network;
        admin_message.msg_type = msg_type;
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        admin_message.timestamp = timestamp;
        admin_message.is_broadcast = 1;
        msg_id = msg_id + 1;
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

        auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kadkey_prefix));
        if (!root_rt) {
            return false;
        }
        std::vector<bytes> address_list;
        uint32_t priority = NetworkPriority::kLEVEL0;
        auto status = p2p_net->BroadcastMessage(kadkey_prefix, ss_bytes, priority, address_list, kCubeTestCmdMsg);
        if (status == CubeErrorCode::kSuccess) {
            CUBE_LOG_INFO("broadcast msg_id:%u ok", msg_id);
        } else {
            CUBE_LOG_ERROR("broadcast msg_id:%u error", msg_id);
            return false;
        }
    }
    return true;
}

bool P2PCommand::SendBroadcastMsg(std::string p2p_network,
                                  const KadKeyPrefix& kadkey_prefix,
                                  std::string msg,
                                  uint32_t priority,
                                  uint32_t msg_type,
                                  std::string task_id,
                                  uint32_t msg_id) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("p2p_net not find.");
        return false;
    }

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kadkey_prefix));
    if (!root_rt) {
        CUBE_LOG_WARN("root_rt not find.");
        return false;
    }

    auto next_neighbor = root_rt->GetRandomNeighbor(1);
    if (next_neighbor.size() == 0) {
        CUBE_LOG_WARN("current next_neighbor size:%d", next_neighbor.size());
        return false;
    }
    auto nid = next_neighbor[0]->GetHexNid();
    CUBE_LOG_INFO("DEST NID :%s", nid);

    auto status = true;
    types::AdminMessage admin_message;
    auto host_addr = p2p_net->global_host_->GetNid();
    admin_message.src_node = host_addr;
    admin_message.dest_node = nid;
    admin_message.task_id = task_id;
    admin_message.msg = msg;
    admin_message.p2p_network = p2p_network;
    admin_message.msg_type = msg_type;
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    admin_message.timestamp = timestamp;
    admin_message.is_broadcast = 1;
    if (msg_id == 0) {
        msg_id = TestMsgIdIns.Id();
    }
    admin_message.msg_id = msg_id;
    size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
    auto ss_bytes = std::make_shared<bytes>();
    ss_bytes->resize(len);
    ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{ss_bytes->data(), ss_bytes->size()}};
    auto error = view.Pack(admin_message, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
        status = false;
    }

    std::vector<bytes> address_list;
    status = p2p_net->BroadcastMessage(kadkey_prefix, ss_bytes, priority, address_list, kCubeTestCmdMsg);
    if (status == CubeErrorCode::kSuccess) {
        CUBE_LOG_INFO("broadcast msg_id:%u ok", msg_id);
        return true;
    } else {
        CUBE_LOG_ERROR("broadcast msg_id:%u error", msg_id);
    }

    return false;
}

bool P2PCommand::SendMulticastMessage(std::string p2p_network,
                                      const KadKeyPrefix& kadkey_prefix,
                                      std::string msg,
                                      uint32_t priority,
                                      uint32_t msg_type,
                                      std::string task_id,
                                      std::vector<bytes> address_list,
                                      uint32_t msg_id) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("p2p_net not find.");
        return false;
    }

    auto root_rt = p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kadkey_prefix));
    if (!root_rt) {
        CUBE_LOG_WARN("root_rt not find.");
        return false;
    }

    auto next_neighbor = root_rt->GetRandomNeighbor(1);
    if (next_neighbor.size() == 0) {
        CUBE_LOG_WARN("current next_neighbor size:%d", next_neighbor.size());
        return false;
    }
    auto nid = next_neighbor[0]->GetHexNid();
    CUBE_LOG_INFO("DEST NID :%s", nid);

    auto status = true;
    types::AdminMessage admin_message;
    auto host_addr = p2p_net->global_host_->GetNid();
    admin_message.src_node = host_addr;
    admin_message.dest_node = nid;
    admin_message.task_id = task_id;
    admin_message.msg = msg;
    admin_message.p2p_network = p2p_network;
    admin_message.msg_type = msg_type;
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    admin_message.timestamp = timestamp;
    admin_message.is_broadcast = 1;
    if (msg_id == 0) {
        msg_id = TestMsgIdIns.Id();
    }
    admin_message.msg_id = msg_id;
    size_t len = ssz::SSZObjectView<types::AdminMessage>::PackedSize(admin_message, 0);
    auto ss_bytes = std::make_shared<bytes>();
    ss_bytes->resize(len);
    ssz::SSZObjectView<types::AdminMessage> view{ssz::Buffer{ss_bytes->data(), ss_bytes->size()}};
    auto error = view.Pack(admin_message, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("AdminMessage SerializeToArray failed");
        status = false;
    }
    /*
    std::vector<bytes> address_list;
    auto all_nodes = root_rt->GetAllNeighbor();
    CUBE_LOG_INFO("QueryNeighborsInfo get %u neighbors back", all_nodes.size());
    for (const auto& node : all_nodes) {
        CUBE_LOG_DEBUG("QueryNeighborsInfo node[%s]", node->GetHexNid().c_str());
        auto node_nid = node->GetHexNid();
        address_list.push_back({node_nid.begin(), node_nid.end()});
    }
     */

    status = p2p_net->MulticastMessage(kadkey_prefix, ss_bytes, priority, address_list, kCubeTestCmdMsg);
    if (status == CubeErrorCode::kSuccess) {
        CUBE_LOG_INFO("muticast msg_id:%u ok", msg_id);
        return true;
    } else {
        CUBE_LOG_ERROR("muticast msg_id:%u error", msg_id);
    }

    return false;
}

void set_network_info_ptree(bp::ptree& res, CubeInfo& cube_info) {
    for (const auto& network_info_item : cube_info.multi_cubeinfo_) {
        // auto kad_key = network_info_item.kad_key_.Get();
        bp::ptree res_item;
        bp::ptree kad_key;
        kad_key.put("xnetwork_id", network_info_item.kad_key_.xprefix_.xnetwork_id_);
        res_item.add_child("kad_key", kad_key);
        bp::ptree neighbors;
        for (const auto& node_detail_item : network_info_item.neighbors_) {
            bp::ptree node_detail;
            node_detail.put("nid", HexEncode(node_detail_item.nid_));
            node_detail.put("pubkey", node_detail_item.pubkey_);
            bp::ptree endpoints;

            for (const auto& endpoint_item : node_detail_item.endpoints_) {
                bp::ptree endpoint;
                endpoint.put("ip", endpoint_item.ip_);
                endpoint.put("port", endpoint_item.port_);
                endpoint.put("protocol", endpoint_item.protocol_);
                endpoint.put("address_type", endpoint_item.address_type_);
                endpoints.push_back(std::make_pair("", endpoint));
            }
            node_detail.add_child("endpoints", endpoints);
            neighbors.push_back(std::make_pair("", node_detail));
        }
        res_item.add_child("neighbors", neighbors);
        res.push_back(std::make_pair("", res_item));
    }
}

bool P2PCommand::TestAddNetwork(std::string p2p_network,
                                KadKeyPrefix kad_prefix,
                                const std::vector<NodeDetail>& seeds,
                                const std::string& args_str) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    /*
    auto msg_id = TestMsgIdIns.Id();
    for (const auto& seed : seeds) {
        std::string dest = seed.nid_;
        auto host_addr = p2p_net->global_host_->GetNid();
        if (dest == host_addr) {
            continue;
        }
        std::string msg = args_str;

        // AddNetwork for all nodes in seeds
        // attention: must use DefaultKadKeyPrefix, otherwise send will fail
        SendAdminMessage(p2p_network, DefaultKadKeyPrefix, dest, msg, TestMessageType::kTestAddNetwork, msg_id, -1);
    }
     */
    return p2p_net->AddNetwork(kad_prefix, seeds);
}

bool P2PCommand::TestAddNetwork(std::string p2p_network,
                                KadKeyPrefix kad_prefix,
                                const std::vector<NodeDetail>& seeds,
                                const SubNetworkRoutingOptions& subnet_routing_options,
                                const std::string& args_str) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    /*
    auto msg_id = TestMsgIdIns.Id();
    for (const auto& seed : seeds) {
        std::string dest = seed.nid_;
        auto host_addr = p2p_net->global_host_->GetNid();
        if (dest == host_addr) {
            continue;
        }
        std::string msg = args_str;

        // AddNetwork for all nodes in seeds
        // attention: must use DefaultKadKeyPrefix, otherwise send will fail
        SendAdminMessage(p2p_network, DefaultKadKeyPrefix, dest, msg, TestMessageType::kTestAddNetworkWithOptions,
    msg_id, -1);
    }

     */

    return p2p_net->AddNetwork(kad_prefix, seeds, subnet_routing_options);
}

bool P2PCommand::TestAddNodeList(std::string p2p_network,
                                 const std::vector<NodeDetail>& add_nodes,
                                 const std::string& args_str,
                                 KadKeyPrefix kad_prefix) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }

    std::string msg = args_str;
    auto status = BroadcastAdminMessage(p2p_network, kad_prefix, msg, TestMessageType::kTestAddNodeList);
    if (!status) {
        CUBE_LOG_WARN("Send kTestAddNodeList Failed");
        return false;
    }
    bool res = p2p_net->AddNodeList(add_nodes, kad_prefix);
    if (res) {
        UpdateStateInfo(p2p_network);
    }
    return res;
}

bool P2PCommand::TestRemoveNodeList(std::string p2p_network,
                                    const std::vector<NodeDetail>& remove_nodes,
                                    const std::string& args_str,
                                    KadKeyPrefix kad_prefix) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    std::string msg = args_str;
    auto status = BroadcastAdminMessage(p2p_network, kad_prefix, msg, TestMessageType::kTestRemoveNodeList);
    if (!status) {
        CUBE_LOG_WARN("Send kTestRemoveNodeList Failed");
        return false;
    }
    bool res = p2p_net->RemoveNodeList(remove_nodes, kad_prefix);
    if (res) {
        UpdateStateInfo(p2p_network);
    }
    return res;
}

bool P2PCommand::TestUpdateNodeList(std::string p2p_network,
                                    const std::vector<NodeDetail>& add_nodes,
                                    const std::vector<NodeDetail>& remove_nodes,
                                    const std::string& args_str,
                                    KadKeyPrefix kad_prefix) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    std::string msg = args_str;
    auto status = BroadcastAdminMessage(p2p_network, kad_prefix, msg, TestMessageType::kTestUpdateNodeList);
    if (!status) {
        CUBE_LOG_WARN("Send kTestUpdateNodeList Failed");
        return false;
    }
    bool res = p2p_net->UpdateNodeList(add_nodes, remove_nodes, kad_prefix);
    if (res) {
        UpdateStateInfo(p2p_network);
    }
    return res;
}

bool P2PCommand::TestQueryMsgResult() {
    bool all_ones = true;
    for (const auto& msg_pair : msg_result_map_) {
        for (const auto& pair : msg_pair.second) {
            if (pair.second != 1) {
                CUBE_LOG_DEBUG("nid %s status is not ok, wait.", pair.first.c_str());
                all_ones = false;
                break;
            }
        }
    }
    if (all_ones) {
        CUBE_LOG_DEBUG("all_ones status is ok");
        return true;
    } else {
        return false;
    }
}

bool P2PCommand::TestResetMsgResult(uint8_t msg_status) {
    for (auto& msg_pair : msg_result_map_) {
        for (auto& pair : msg_pair.second) {
            CUBE_LOG_DEBUG("reset status is %u", msg_status);
            pair.second = msg_status;
        }
    }
    return true;
}

bool P2PCommand::TestSendBroadcastMsgLoop(std::string p2p_network, uint8_t thread_num, std::string nodes_str) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    nlohmann::json nodes_set = nlohmann::json::parse(nodes_str);
    auto send_msg_thd = [this, p2p_network, kad_prefix, nodes_set](uint8_t thread_index) {
        SetCurrentThreadName(("cube_bd_lp_" + std::to_string(thread_index)).c_str());
        std::thread::id this_id = std::this_thread::get_id();
        std::stringstream ss;
        ss << this_id;
        std::string msg = ss.str() + "_test_msg";
        auto count = 0;
        auto status = true;
        auto msg_id = TestMsgIdIns.Id();
        while (true) {
            if (msg_result_map_.find(msg) == msg_result_map_.end()) {
                std::map<std::string, uint8_t> msg_set;
                msg_result_map_[msg] = msg_set;
                for (auto& [key, value] : nodes_set.items()) {
                    std::string nid = value["nid"].get<std::string>();
                    CUBE_LOG_DEBUG("node[%s] nid: %s", key.c_str(), nid.c_str());
                    msg_result_map_[msg][nid] = 0;
                }
            } else {
                // Check if all values are 1, if so reset to 1 and continue sending, otherwise sleep 2s and check again whether to send data
                bool all_ones = true;
                for (const auto& pair : msg_result_map_[msg]) {
                    if (pair.second != 1) {
                        CUBE_LOG_DEBUG("nid %s value is 0", pair.first.c_str());
                        all_ones = false;
                        break;
                    }
                }
                if (all_ones) {
                    count = 0;
                    for (auto& pair : msg_result_map_[msg]) {
                        pair.second = 0;
                    }
                    msg_id = TestMsgIdIns.Id();
                } else {
                    CUBE_LOG_DEBUG("sleep 2s before re-check, count: %u", count);
                    std::this_thread::sleep_for(std::chrono::seconds(2));
                    count++;
                    if (count == 30) {
                        CUBE_LOG_DEBUG("send boradcast msg id: %u", msg_id);
                        status = BroadcastAdminMessage(p2p_network,
                                                       kad_prefix,
                                                       msg,
                                                       TestMessageType::KTestSendBroadcastReq,
                                                       msg_id);
                    }
                    if (count == 60) {
                        CUBE_LOG_DEBUG("send boradcast msg id: %u", msg_id);
                        status = BroadcastAdminMessage(p2p_network,
                                                       kad_prefix,
                                                       msg,
                                                       TestMessageType::KTestSendBroadcastReq,
                                                       msg_id);
                    }
                    if (count == 250) {
                        CUBE_LOG_DEBUG("send boradcast msg id: %u", msg_id);
                        status = BroadcastAdminMessage(p2p_network,
                                                       kad_prefix,
                                                       msg,
                                                       TestMessageType::KTestSendBroadcastReq,
                                                       msg_id);
                    }
                    continue;
                }
            }
            CUBE_LOG_DEBUG("send boradcast msg id: %u", msg_id);
            status =
                BroadcastAdminMessage(p2p_network, kad_prefix, msg, TestMessageType::KTestSendBroadcastReq, msg_id);
            if (!status) {
                CUBE_LOG_WARN("Send KTestSendBroadcastReq Failed");
            } else {
                CUBE_LOG_INFO("Send KTestSendBroadcastReq SUCCESS");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
    };
    std::vector<std::thread> bench_thread_list;
    for (uint8_t i = 0; i < thread_num; ++i) {
        auto th = std::thread(send_msg_thd, i);
        bench_thread_list.push_back(std::move(th));
    }
    for (uint32_t i = 0; i < thread_num; ++i) {
        bench_thread_list[i].detach();
    }
    return true;
}

bool P2PCommand::TestRemoveNetwork(std::string p2p_network,
                                   KadKeyPrefix kad_prefix,
                                   const std::vector<NodeDetail>& seeds,
                                   const std::string& args_str) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    /*
    auto msg_id = TestMsgIdIns.Id();
    for (const auto& seed : seeds) {
        std::string dest = seed.nid_;
        auto host_addr = p2p_net->global_host_->GetNid();
        if (dest == host_addr) {
            continue;
        }
        std::string msg = args_str;

        // RemoveNetwork for all nodes in seeds
        // attention: must use DefaultKadKeyPrefix, otherwise send will fail

        SendAdminMessage(p2p_network, DefaultKadKeyPrefix, dest, msg, TestMessageType::kTestRemoveNetwork, msg_id, -1);
    }

     */
    return p2p_net->RemoveNetwork(kad_prefix);
}

bool P2PCommand::TestQueryNetworkInfoResult(std::string p2p_network, bp::ptree& res) {
    auto p2p_net = network_map_.find(p2p_network)->second.lock();
    if (!p2p_net) {
        CUBE_LOG_WARN("Don't find p2p_net!");
        return false;
    }
    CubeInfo cube_info;
    auto status = p2p_net->QueryNetworkInfo(cube_info);
    bp::ptree response_root;
    if (status) {
        response_root.put("status", "ok");
        bp::ptree p2p_network_info_array;
        set_network_info_ptree(p2p_network_info_array, cube_info);
        response_root.add_child("p2p_network_info", p2p_network_info_array);
    } else {
        response_root.put("status", "failed");
        response_root.put("p2p_network_info", "");
    }
    res.put_child("response", response_root);

    return true;
}

bool P2PCommand::RunCommand(const bp::ptree& req, bp::ptree& res) {
    try {
        CUBE_LOG_INFO("222");
        const auto& op_request_root = req.get_child_optional("request");
        if (!op_request_root) {
            CUBE_LOG_WARN("Don't find request!");
            return false;
        }
        const auto& request_root = op_request_root.get();
        auto op_cmd = request_root.get_optional<std::string>("command");
        if (!op_cmd) {
            CUBE_LOG_WARN("Don't find command!");
            return false;
        }
        CUBE_LOG_INFO("222");
        std::string cmd = op_cmd.get();
        std::transform(cmd.begin(), cmd.end(), cmd.begin(), [](unsigned char c) {
            return std::tolower(c);
        });
        std::vector<std::string> not_check_list = {"testmsgidresult", "testclearmsgresult", "testisinit"};
        bool is_need_check = false;
        auto it = std::find(not_check_list.begin(), not_check_list.end(), cmd);

        if (it == not_check_list.end()) {
            is_need_check = true;
        }
        const auto& op_args_root = request_root.get_child_optional("args");
        if (!op_args_root) {
            CUBE_LOG_WARN("Don't find args!");
            return false;
        }
        const auto& args_root = op_args_root.get();
        std::string p2p_network = "";
        std::string light_network = "";

        if (is_need_check) {
            if (args_root.count("p2p_network")) {
                p2p_network = args_root.get<std::string>("p2p_network");
            }
            if (args_root.count("light_network")) {
                light_network = args_root.get<std::string>("light_network");
            }
            if (p2p_network.empty() && light_network.empty()) {
                CUBE_LOG_WARN("p2p_network/light_network must in args");
                return false;
            }
            if (p2p_network.size() > 0) {
                if (network_map_.find(p2p_network) == network_map_.end()
                    && cmd.find("testinitialize") == std::string::npos
                    && cmd.find("testlightnetworkinitialize") == std::string::npos) {
                    CUBE_LOG_WARN("p2p_network[%s] not in network_map_", p2p_network.c_str());
                    return false;
                }
            }
            if (light_network.size() > 0) {
                if (lightnet_map_.find(light_network) == lightnet_map_.end()
                    && cmd.find("testlightnetworkinitialize") == std::string::npos) {
                    CUBE_LOG_WARN("light_network[%s] not in lightnet_map_", light_network.c_str());
                    return false;
                }
            }
        }

        if (cmd == "testsendbroadcast") {
            CUBE_LOG_INFO("cube command will run cmd:testsendbroadcast");
            auto msg = args_root.get<std::string>("msg");
            auto package_size = args_root.get<uint32_t>("package_size");
            auto send_times = args_root.get<uint32_t>("send_times");
            auto msg_id = args_root.get<uint32_t>("msg_id");
            std::atomic<uint32_t> base_mgs_id = msg_id;
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
            kad_prefix.xnetwork_id_ = xnetwork_id;
            if (msg == "") {
                // why hexencode? just for log
                msg = HexEncode(RandomString(package_size / 2));
                CUBE_LOG_DEBUG("sendbroadcast: msg_id: %u, xnetwork_id: %u, package_size: %u, msg: %s",
                               msg_id,
                               xnetwork_id,
                               package_size,
                               msg.c_str());
            } else {
                CUBE_LOG_DEBUG("sendbroadcast: msg_id: %u, xnetwork_id: %u, msg: %s", msg_id, xnetwork_id, msg.c_str());
            }

            auto status = TestSendBroadcast(p2p_network, kad_prefix, base_mgs_id, msg, send_times);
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
        } else if (cmd == "testsenddirectmessage") {
            CUBE_LOG_INFO("cube command will run cmd:testsenddirectmessage");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            auto msg = args_root.get<std::string>("msg");
            auto package_size = args_root.get<uint32_t>("package_size");
            auto msg_id = args_root.get<uint32_t>("msg_id");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            if (msg == "") {
                msg = HexEncode(RandomString(package_size / 2));
                CUBE_LOG_DEBUG("senddirectmessage: msg_id: %u, xnetwork_id: %u, package_size: %u, msg: %s",
                               msg_id,
                               xnetwork_id,
                               package_size,
                               msg.c_str());
            } else {
                CUBE_LOG_DEBUG("senddirectmessage: msg_id: %u, xnetwork_id: %u, msg: %s",
                               msg_id,
                               xnetwork_id,
                               msg.c_str());
            }
            cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
            kad_prefix.xnetwork_id_ = xnetwork_id;
            auto dest_addr = HexDecode(hex_dest_node);
            auto status = TestSendDirectMessage(p2p_network, dest_addr, kad_prefix, msg_id, msg);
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
        } else if (cmd == "testsendunicast") {
            CUBE_LOG_INFO("cube command will run cmd:testsendunicast");
            auto msg = args_root.get<std::string>("msg");
            auto package_size = args_root.get<uint32_t>("package_size");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            auto msg_id = args_root.get<uint32_t>("msg_id");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            if (msg == "") {
                msg = HexEncode(RandomString(package_size / 2));
                CUBE_LOG_DEBUG("senddirectmessage: msg_id: %u, xnetwork_id: %u, package_size: %u, msg: %s",
                               msg_id,
                               xnetwork_id,
                               package_size,
                               msg.c_str());
            } else {
                CUBE_LOG_DEBUG("senddirectmessage: msg_id: %u, xnetwork_id: %u, msg: %s",
                               msg_id,
                               xnetwork_id,
                               msg.c_str());
            }
            cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
            kad_prefix.xnetwork_id_ = xnetwork_id;
            auto dest_addr = HexDecode(hex_dest_node);
            auto status = TestSendUnicast(p2p_network, dest_addr, kad_prefix, msg_id, msg);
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
        } else if (cmd == "testsendmsgcircle") {
            CUBE_LOG_INFO("cube command will run cmd:testsendmsgcircle");
            auto msg = args_root.get<std::string>("msg");
            auto package_size = args_root.get<uint32_t>("package_size");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            auto msg_id = args_root.get<uint32_t>("msg_id");
            auto forward_num = args_root.get<uint32_t>("forward_num");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            if (msg == "") {
                msg = HexEncode(RandomString(package_size / 2));
                CUBE_LOG_DEBUG("senddirectmessage: msg_id: %u, xnetwork_id: %u, package_size: %u, msg: %s",
                               msg_id,
                               xnetwork_id,
                               package_size,
                               msg.c_str());
            } else {
                CUBE_LOG_DEBUG("senddirectmessage: msg_id: %u, xnetwork_id: %u, msg: %s",
                               msg_id,
                               xnetwork_id,
                               msg.c_str());
            }
            cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
            kad_prefix.xnetwork_id_ = xnetwork_id;
            auto dest_addr = HexDecode(hex_dest_node);
            auto status = TestSendMsgCircle(p2p_network, dest_addr, kad_prefix, msg_id, msg, 0, forward_num);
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

            /*

            auto node_info_path = std::string("../conf/node_info.conf");
            if (FileExists(node_info_path)) {
                bp::ptree node_info_root;
                bp::read_json<boost::property_tree::ptree>(node_info_path, node_info_root);
                auto nodes_root = node_info_root.get_child("add_nodes");

                for (const auto& item : nodes_root) {
                    auto node_item_root = item.second;
                    auto nid = node_item_root.get<std::string>("nid");
                    CUBE_LOG_DEBUG("senddirectmessage: nid: %s", nid);
                    TestSendMsgCircle(p2p_network, nid, kad_prefix, msg_id, msg, 0);
                }

            }

            bp::ptree response_root;
            response_root.put("status", "ok");
            response_root.put("info", "command triggered, please query result later");

            res.put_child("response", response_root);
            return true;

             */
        } else if (cmd == "testmsgidresult") {
            CUBE_LOG_INFO("cube command will run cmd:testmsgidresult");
            auto msg_id = args_root.get<uint32_t>("msg_id");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            TestMsgidResult(res, msg_id, hex_dest_node);
            return true;
        } else if (cmd == "testquerynetworkinfo") {
            CUBE_LOG_INFO("cube command will run cmd:testquerynetworkinfo");
            TestQueryNetworkInfoResult(p2p_network, res);
            return true;
        } else if (cmd == "teststopprocess") {
            CUBE_LOG_INFO("cube command will run cmd:teststopprocess");
            exit(0);
        } else if (cmd == "testclearmsgresult") {
            CUBE_LOG_INFO("cube command will run cmd:testclearmsgresult");
            TestClearMsgResult(res);
            return true;
        } else if (cmd == "testinitialize") {
            auto config_path = args_root.get<std::string>("config_path");
            uint64_t network_id = 0;
            if (args_root.get_optional<uint64_t>("network_id")) {
                network_id = args_root.get<uint64_t>("network_id");
            }

            CUBE_LOG_INFO("cube command will run cmd:testinitialize");
            auto status = TestInitialize(p2p_network, config_path, network_id);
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
        } else if (cmd == "testlightnetworkinitialize") {
            auto config_path = args_root.get<std::string>("config_path");
            uint16_t http_port = 0;
            if (args_root.get_optional<uint16_t>("http_port")) {
                http_port = args_root.get<uint16_t>("http_port");
            }
            uint16_t ws_port = 0;
            if (args_root.get_optional<uint16_t>("ws_port")) {
                ws_port = args_root.get<uint16_t>("ws_port");
            }

            CUBE_LOG_INFO("cube command will run cmd:testlightnetworkinitialize");
            auto status = TestLightNetworkInitialize(light_network, config_path, http_port, ws_port);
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
        } else if (cmd == "testlightnetworkshutdown") {
            std::string light_network_cmd = "";
            if (args_root.count("light_network")) {
                light_network_cmd = args_root.get<std::string>("light_network");
            }
            if (light_network_cmd.empty()) {
                light_network_cmd = light_network;
            }

            CUBE_LOG_INFO("cube command will run cmd:testlightnetworkshutdown");
            auto status = TestLightNetworkShutdown(light_network_cmd);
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
        } else if (cmd == "testquerymsgresult") {
            CUBE_LOG_INFO("cube command will run cmd:testquerymsgresult");
            auto status = TestQueryMsgResult();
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
        } else if (cmd == "testsendbroadcastmsgloop") {
            CUBE_LOG_INFO("cube command will run cmd:testsendbroadcastmsgloop");
            auto thread_num = args_root.get<uint8_t>("thread_num");
            auto nodes_str = args_root.get<std::string>("nodes_str");
            TestSendBroadcastMsgLoop(p2p_network, thread_num, nodes_str);
            return true;
        } else if (cmd == "testinitializewithcontent") {
            CUBE_LOG_INFO("cube command will run cmd:testinitializewithcontent");
            auto config_str = args_root.get<std::string>("config_str");
            auto node_str = args_root.get<std::string>("node_str");
            auto config_path = std::string("../conf/") + p2p_network + std::string(".conf");
            CUBE_LOG_INFO("config_path: %s", config_path.c_str());
            uint64_t network_id = 0;
            if (args_root.get_optional<uint64_t>("network_id")) {
                network_id = args_root.get<uint64_t>("network_id");
            }
            uint16_t tcp_port = 0;
            if (args_root.get_optional<uint16_t>("tcp_port")) {
                tcp_port = args_root.get<uint16_t>("tcp_port");
            }
            std::string private_key_content = "";
            if (args_root.get_optional<std::string>("private_key_content")) {
                private_key_content = args_root.get<std::string>("private_key_content");
            }
            CUBE_LOG_INFO("private_key_content: %s", private_key_content.c_str());
            std::string private_key_file = "";
            if (args_root.get_optional<std::string>("private_key_file")) {
                private_key_file = args_root.get<std::string>("private_key_file");
            }
            CUBE_LOG_INFO("private_key_file: %s", private_key_file.c_str());
            std::string key_passwd = "";
            if (args_root.get_optional<std::string>("key_passwd")) {
                key_passwd = args_root.get<std::string>("key_passwd");
            }
            CUBE_LOG_INFO("key_passwd: %s", key_passwd.c_str());
            std::string verification_info = "";
            if (args_root.get_optional<std::string>("verification_info")) {
                verification_info = args_root.get<std::string>("verification_info");
            }
            CUBE_LOG_INFO("verification_info: %s", verification_info.c_str());
            std::string nid = "";
            if (args_root.get_optional<std::string>("nid")) {
                nid = args_root.get<std::string>("nid");
            }
            CUBE_LOG_INFO("nid: %s", nid.c_str());
            WriteFileContent(config_path, config_str);
            auto status = TestInitializeWithContent(p2p_network,
                                                    config_path,
                                                    node_str,
                                                    network_id,
                                                    verification_info,
                                                    private_key_file,
                                                    private_key_content,
                                                    key_passwd,
                                                    nid,
                                                    tcp_port);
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
        } else if (cmd == "testinitializewithcontentlikechain") {
            CUBE_LOG_INFO("cube command will run cmd:testinitializewithcontentlikechain");
            auto config_str = args_root.get<std::string>("config_str");
            auto node_str = args_root.get<std::string>("node_str");
            auto is_real_consensus = args_root.get<bool>("is_real_consensus");
            auto config_path = std::string("../conf/") + p2p_network + std::string(".conf");
            uint64_t network_id = 0;
            if (args_root.get_optional<uint64_t>("network_id")) {
                network_id = args_root.get<uint64_t>("network_id");
            }
            if (is_real_consensus) {
                is_real_consensus_ = is_real_consensus;
            }
            CUBE_LOG_INFO("config_path: %s", config_path.c_str());
            WriteFileContent(config_path, config_str);
            auto status = TestInitializeWithContentLikeChain(p2p_network, config_path, node_str, network_id);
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
        } else if (cmd == "testresetmsgresult") {
            CUBE_LOG_INFO("cube command will run cmd:testresetmsgresult");
            std::map<std::string, std::map<std::string, uint8_t>> msg_result_map_tmp;
            auto msg_status = args_root.get<uint8_t>("msg_status");
            TestResetMsgResult(msg_status);
            bp::ptree response_root;
            response_root.put("status", "ok");
            response_root.put("info", "msg_result_map reset success");
            res.put_child("response", response_root);
            return true;
        } else if (cmd == "testisinit") {
            CUBE_LOG_INFO("cube command will run cmd:testisinit");
            p2p_network = args_root.get<std::string>("p2p_network");
            bp::ptree response_root;
            if (network_map_.find(p2p_network) == network_map_.end()) {
                response_root.put("status", "ok");
                response_root.put("info", 0);
            } else {
                response_root.put("status", "ok");
                response_root.put("info", 1);
            }
            res.put_child("response", response_root);
            return true;
        } else if (cmd == "testgetnodetype") {
            CUBE_LOG_INFO("cube command will run cmd:testgetnodetype");
            auto node_type = GetNodeType();
            bp::ptree response_root;
            response_root.put("status", "ok");
            response_root.put("info", node_type);
            res.put_child("response", response_root);
            return true;
        } else if (cmd == "teststartup") {
            CUBE_LOG_INFO("cube command will run cmd:teststartup");
            uint64_t is_consensus = 0;
            if (args_root.get_optional<uint64_t>("is_consensus")) {
                is_consensus = args_root.get<uint64_t>("is_consensus");
            }
            auto status = TestStartUp(p2p_network, is_consensus);
            bp::ptree response_root;
            if (!status) {
                response_root.put("status", "error");
                response_root.put("info", "run command failed, please check");
            } else {
                response_root.put("status", "ok");
                response_root.put("info", "command triggered, please query result later");
            }
            for (const auto& pair : network_map_) {
                CUBE_LOG_DEBUG("network_map key: %s", pair.first.c_str());
            }
            res.put_child("response", response_root);
            return true;
        } else if (cmd == "teststartuplikechain") {
            CUBE_LOG_INFO("cube command will run cmd:teststartuplikechain");
            auto status = TestStartUpLikeChain(p2p_network);
            bp::ptree response_root;
            if (!status) {
                response_root.put("status", "error");
                response_root.put("info", "run command failed, please check");
            } else {
                response_root.put("status", "ok");
                response_root.put("info", "command triggered, please query result later");
            }
            for (const auto& pair : network_map_) {
                CUBE_LOG_DEBUG("network_map key: %s", pair.first.c_str());
            }
            res.put_child("response", response_root);
            return true;
        } else if (cmd == "testshutdown") {
            CUBE_LOG_INFO("cube command will run cmd:testshutdown");
            auto status = TestShutdown(p2p_network);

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
        } else if (cmd == "testchecknodeexistandreachable") {
            CUBE_LOG_INFO("cube command will run cmd:testcheckcodecxistcndceachable");
            auto nid = args_root.get<std::string>("nid");
            auto status = TestCheckNodeExistAndReachable(p2p_network, nid);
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
        } else if (cmd == "testsendtransactionmsg") {
            CUBE_LOG_INFO("cube command will run cmd:testsendtransactionmsg");
            auto transactionmsg = args_root.get<std::string>("transactionmsg");
            auto status = TestSendTransactionMsg(p2p_network, transactionmsg);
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
        } else if (cmd == "teststopsendtransactionmsg") {
            CUBE_LOG_INFO("cube command will run cmd:teststopsendtransactionmsg");
            perf_send_msg_.store(false);
            bp::ptree response_root;
            response_root.put("status", "ok");
            response_root.put("info", "command triggered, please query result later");
            res.put_child("response", response_root);
            return true;
        } else if (cmd == "testsendtransactionmsgnew") {
            CUBE_LOG_INFO("cube command will run cmd:testsendtransactionmsgnew");
            auto transactionmsg = args_root.get<std::string>("transactionmsg");
            auto status = TestSendTransactionMsgNew(p2p_network, transactionmsg);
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
        } else if (cmd == "testsendtransactionmsgnewwithperf") {
            CUBE_LOG_INFO("cube command will run cmd:testsendtransactionmsgnewwithperf");
            auto transactionmsg = args_root.get<std::string>("transactionmsg");
            auto status = TestSendTransactionMsgNewWithPerf(p2p_network, transactionmsg);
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
        } else if (cmd == "teststopsendtransactionmsgnew") {
            CUBE_LOG_INFO("cube command will run cmd:teststopsendtransactionmsgnew");
            perf_send_msg_new_.store(false);
            bp::ptree response_root;
            response_root.put("status", "ok");
            response_root.put("info", "command triggered, please query result later");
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
                ]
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

            auto status = TestAddNetwork(p2p_network, kad_prefix, seeds, args_ss.str());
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

        } else if (cmd == "testaddnetworkwithoption") {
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
            CUBE_LOG_INFO("cube command will run cmd:testaddnetworkwithoption");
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
            auto status = TestAddNetwork(p2p_network, kad_prefix, seeds, subnet_routing_options, args_ss.str());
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
            auto status = TestRemoveNetwork(p2p_network, kad_prefix, seeds, args_ss.str());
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

        } else if (cmd == "testaddnodelist") {
            /*
            {
                "xnetwork_id": 1,
                "add_nodes": [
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
            CUBE_LOG_INFO("cube command will run cmd:testaddnodelist");
            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix kad_prefix;
            kad_prefix.xnetwork_id_ = xnetwork_id;
            auto nodes_root = args_root.get_child("add_nodes");
            std::vector<NodeDetail> nodes;
            for (const auto& item : nodes_root) {
                auto node_item_root = item.second;
                auto protocol_str = node_item_root.get<std::string>("protocol");
                auto ip = node_item_root.get<std::string>("ip");
                auto nid = node_item_root.get<std::string>("nid");
                auto port = node_item_root.get<uint16_t>("port");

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
                nodes.push_back(nd);
            }
            std::stringstream args_ss;
            bp::write_json<bp::ptree>(args_ss, args_root);
            auto status = TestAddNodeList(p2p_network, nodes, args_ss.str(), kad_prefix);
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
        } else if (cmd == "testremovenodelist") {
            /*
            {
                "xnetwork_id": 1,
                "remove_nodes": [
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
            CUBE_LOG_INFO("cube command will run cmd:testremovenodelist");
            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix kad_prefix;
            kad_prefix.xnetwork_id_ = xnetwork_id;
            auto nodes_root = args_root.get_child("remove_nodes");
            std::vector<NodeDetail> nodes;
            for (const auto& item : nodes_root) {
                auto node_item_root = item.second;
                auto protocol_str = node_item_root.get<std::string>("protocol");
                auto ip = node_item_root.get<std::string>("ip");
                auto nid = node_item_root.get<std::string>("nid");
                auto port = node_item_root.get<uint16_t>("port");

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
                nodes.push_back(nd);
            }
            std::stringstream args_ss;
            bp::write_json<bp::ptree>(args_ss, args_root);
            auto status = TestRemoveNodeList(p2p_network, nodes, args_ss.str(), kad_prefix);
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
        } else if (cmd == "testupdatenodelist") {
            /*
            {
                "xnetwork_id": 1,
                "add_nodes": [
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
                "remove_nodes": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303032",
                        "port": 19232
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303033",
                        "port": 19233
                    }
                ]
            }
            */
            CUBE_LOG_INFO("cube command will run cmd:testupdatenodelist");
            uint8_t xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            KadKeyPrefix kad_prefix;
            kad_prefix.xnetwork_id_ = xnetwork_id;
            auto remove_nodes_root = args_root.get_child("remove_nodes");
            std::vector<NodeDetail> remove_nodes;
            for (const auto& item : remove_nodes_root) {
                auto node_item_root = item.second;
                auto protocol_str = node_item_root.get<std::string>("protocol");
                auto ip = node_item_root.get<std::string>("ip");
                auto nid = node_item_root.get<std::string>("nid");
                auto port = node_item_root.get<uint16_t>("port");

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
                remove_nodes.push_back(nd);
            }

            auto add_nodes_root = args_root.get_child("add_nodes");
            std::vector<NodeDetail> add_nodes;
            for (const auto& item : add_nodes_root) {
                auto node_item_root = item.second;
                auto protocol_str = node_item_root.get<std::string>("protocol");
                auto ip = node_item_root.get<std::string>("ip");
                auto nid = node_item_root.get<std::string>("nid");
                auto port = node_item_root.get<uint16_t>("port");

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
                add_nodes.push_back(nd);
            }
            std::stringstream args_ss;
            bp::write_json<bp::ptree>(args_ss, args_root);
            auto status = TestUpdateNodeList(p2p_network, add_nodes, remove_nodes, args_ss.str(), kad_prefix);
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

// run by chain_executor_ thread
void P2PCommand::ExecutorAppendStableBlock(uint64_t seq,
                                           uint64_t timestamp,
                                           std::string hash,
                                           bool epoch_end,
                                           bool is_synced) {
    CUBE_LOG_INFO("block %" PRIu64 " is stable, hash %s, is epoch end %d, is_synced %d",
                  seq,
                  HexEncode(hash).c_str(),
                  epoch_end,
                  is_synced);
    // 1. Write to storage (write json)
    // 2. Update local stable variable
    // 3. Notify consensus AppendStable or Epoch change
    {
        bytes key;
        key.emplace_back(DBKeyConstant::PREFIX_STABLE_BLOCK);
        cubenet::Writeu64_be(seq, key);
        bytes value;  // timestamp
        cubenet::Writeu64_be(timestamp, value);
        local_storage::KVData kv_data{{key, value}};
        block_storage_->Set(kv_data);
    }
    {
        bytes key;
        key.emplace_back(DBKeyConstant::LATEST_STABLE);
        bytes value;  // seq|timestamp
        cubenet::Writeu64_be(seq, value);
        cubenet::Writeu64_be(timestamp, value);
        local_storage::KVData kv_data{{key, value}};
        block_storage_->Set(kv_data);
    }

    {
        std::lock_guard<std::mutex> lock(chain_data_mutex_);
        auto current_block_height = GetCurrentBlockHeight();
        while (seq > (uint64_t)current_block_height) {
            IncreaceBlockHeightAndUpdateTimeStamp(timestamp);
            ++current_block_height;
        }
    }
    if (SetLastStableSequence(seq)) {}
    // UpdateStateInfo(DEFAULT_P2P_NETWORK_NAME);

    if (epoch_end) {
        {
            Guard lock(engine_mutex_);
            base_engine_.reset();
        }
        validator_crypto_manager_.UpdateValidators();
        /*
        # {
            #   "type": "change_consensus",
            #   "data": {
            #     "xnetwork_id": 1,
            #     "add_nodes":  [
            #       {
            #         "protocol": "noise_tcp",
            #         "ip": "1.1.1.1",
            #         "port": 1000,
            #         "nid": "hexnid1"
            #       }
            #     ],
            #     "remove_nodes": [
            #       {
            #         "protocol": "noise_tcp",
            #         "ip": "1.1.1.1",
            #         "port": 1000,
            #         "nid": "hexnid2"
            #       }
            #     ]
            #   }
            # }
        */

        // virtual bool UpdateNodeList(const std::vector<NodeDetail>& add_nodes,
        //     const std::vector<NodeDetail>& remove_nodes,
        //     KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
        // auto p2p_net = network_map_.find(p2p_network)->second.lock();
        // auto p2p_net = network_map_.find(std::string(DEFAULT_P2P_NETWORK_NAME))->second.lock();
        // if (!p2p_net) {
        //     CUBE_LOG_WARN("Don't find p2p_net!");
        //     return false;
        // }
        // p2p_net->UpdateNodeList();

        if (validator_crypto_manager_.peer_pubkey_map_->count(validator_crypto_manager_.my_id_) == 0) {
            CUBE_LOG_INFO("I'm not a validator, no consensus");
        } else {
            if (!CreateMyTumblerEngineBase(validator_crypto_manager_.my_id_, seq, timestamp)) {
                CUBE_LOG_ERROR("create mytumbler engine base fail");
                abort();
            }
            Guard lock(engine_mutex_);
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            base_engine_->Start();
        }
    } else {
        std::set<consensus_spec::NodeId> new_proposers;
        if (seq % PROPOSE_INTERVAL == 0) {
            new_proposers = ValidatorCryptoManager::SampleProposers(seq,
                                                                    MAX_PROPOSER_LIMIT,
                                                                    *(validator_crypto_manager_.peer_balance_map_));
        }
        Guard lock(engine_mutex_);
        if (base_engine_) {
            if (is_synced) {
                base_engine_->UpdateSyncRawSeq(seq, timestamp, epoch_end);
            }
            base_engine_->UpdateStableSeq(seq, new_proposers);
        }
    }
}

bool P2PCommand::IsEpochEnd(uint64_t seq) {
    return seq % EPOCH_INTERVAL == 0;
}
}  // namespace cubenet