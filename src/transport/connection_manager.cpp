// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/transport/connection_manager.h"

#include <algorithm>
#include <functional>
#include <random>

#include <cppssz/ssz.h>
#include <nlohmann/json.hpp>

#include "generated/version.h"
#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/metrics/metrics.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/transport/connection_selector.h"
#include "include/cubenet/transport/node_session.h"
#include "include/cubenet/transport/transport_impl.h"
#include "include/cubenet/utils/config_parser.h"
#include "pamir/cetina/cetina.h"
#include "src/schema/cubenet.ssz.h"

enum PingAcceptType {
    None = 0,
    Accept = 1,
    Deny = 2
};

namespace cubenet {

ConnectionManager::ConnectionManager(const MessageHandlerManagerPtr& message_handler,
                                     const GlobalHostPtr& global_host,
                                     const HostNodeInfoPtr& host_node_info,
                                     const TransportPtr& transport,
                                     const CubeAdminPtr& cube_admin,
                                     const ConnectionManagerWrapperPtr& connection_manager_wrapper)
        : transport_(transport),
          message_handler_(message_handler),
          global_host_(global_host),
          host_node_info_(host_node_info),
          connection_manager_wrapper_(connection_manager_wrapper) {
    connection_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    metrics_connection_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    cube_admin_ = cube_admin;
}

bool ConnectionManager::Initialize(const CubenetOptions& cubenet_options,
                                   const std::vector<NodeDetail>& boot_seeds,
                                   RoutingOptions routing_options) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "connection manager initialize start");
    cubenet_options_ = cubenet_options;
    routing_options_ = routing_options;
    connection_options_ = cubenet_options_.connection_options_;

    // update p2p_mesh_type, because connection_options is copy from root network
    connection_options_.p2p_mesh_type_ = routing_options.p2p_mesh_type_;
    if (connection_options_.p2p_mesh_type_ == kFullMesh
        && (connection_options_.srtt_policy_ != SRttPolicy::kSRttPolicyClose)) {
        connection_options_.srtt_policy_ = SRttPolicy::kSRttPolicyClose;
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "full-mesh mode. correct srtt_policy to %u",
                            connection_options_.srtt_policy_);
    }

    heartbeat_interval_ = std::chrono::milliseconds(connection_options_.heartbeat_interval_);
    check_srtt_interval_ = std::chrono::milliseconds(10 * connection_options_.check_srtt_interval_);
    check_srtt_interval_quick_ = std::chrono::milliseconds(connection_options_.check_srtt_interval_);
    check_connect_interval_ = std::chrono::milliseconds(connection_options_.connection_check_interval_);
    check_remove_interval_ = std::chrono::milliseconds(connection_options_.connection_check_interval_);
    bootstrap_interval_ = std::chrono::milliseconds(routing_options_.bootstrap_interval_);
    find_node_interval_ = std::chrono::milliseconds(routing_options_.findnode_interval_);
    pingnode_interval_ = std::chrono::milliseconds(routing_options_.pingnode_interval_);
    neighbor_check_interval_ = std::chrono::milliseconds(routing_options_.neighbor_check_interval_);
    conn_counter_ = 0;

    max_out_degree_ = routing_options_.max_out_degree_nodes_;
    max_in_degree_ = routing_options_.max_in_degree_nodes_;
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "p2p_mesh_type:%u, max_out_degree_:%u, max_in_degree_:%u",
                        routing_options_.p2p_mesh_type_,
                        max_out_degree_,
                        max_in_degree_);

    boot_seeds_ = boot_seeds;
    if (!connection_thread_group_->Initialize("cube_conn_mgr", 1)) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "initialize failed as thread group init failed.");
        return false;
    }

    auto io_ctx = connection_thread_group_->GetIoContext();
    if (!io_ctx) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "GetIoContext failed");
        return false;
    }

    if (!metrics_connection_thread_group_->Initialize("cube_conmgrmtr", 1)) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "initialize failed as thread group init failed.");
        return false;
    }

    auto mtr_io_ctx = metrics_connection_thread_group_->GetIoContext();
    if (!mtr_io_ctx) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "GetIoContext failed");
        return false;
    }

    heartbeat_timer_.reset(new Timer(*io_ctx));
    bootstrap_timer_.reset(new Timer(*io_ctx));
    find_node_timer_.reset(new Timer(*io_ctx));
    check_conn_timer_.reset(new Timer(*io_ctx));
    check_remove_timer_.reset(new Timer(*io_ctx));
    up_and_down_timer_.reset(new Timer(*io_ctx));
    pick_good_nodes_timer_.reset(new Timer(*io_ctx));
    check_out_degree_empty_timer_.reset(new Timer(*io_ctx));
    delay_callonce_timer_.reset(new Timer(*io_ctx, std::chrono::milliseconds(3000)));
    neighbor_check_timer_.reset(new Timer(*io_ctx));

    print_timer_.reset(new Timer(*mtr_io_ctx));

    if (!LoadRuntimeBlackLists()) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "initialize failed as load runtime blacklists error");
        // return false;
    }

    UpdateNodeList(boot_seeds, {});
    // CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "delay callonce UpdateNodeList");
    // std::vector<NodeDetail> tmp_none_removenodes;
    // delay_callonce_timer_->AsyncWait(
    //     std::bind(&ConnectionManager::UpdateNodeList, shared_from_base<ConnectionManager>(), boot_seeds,
    //     tmp_none_removenodes));

    transport_->RegisterSessionDownCallback(host_node_info_->GetKadKeyPrefix(),
                                            std::bind(&ConnectionManager::OnSessionDown,
                                                      shared_from_base<ConnectionManager>(),
                                                      std::placeholders::_1,
                                                      std::placeholders::_2,
                                                      std::placeholders::_3));
    transport_->RegisterHeartbeatFailedCallback(
        host_node_info_->GetKadKeyPrefix(),
        std::bind(&ConnectionManager::OnHeartbeatFailed, shared_from_base<ConnectionManager>(), std::placeholders::_1));
    transport_->RegisterHandshakeNidMismatchCallback(host_node_info_->GetKadKeyPrefix(),
                                                     std::bind(&ConnectionManager::OnHandshakeNidmismatch,
                                                               shared_from_base<ConnectionManager>(),
                                                               std::placeholders::_1));
    transport_->RegisterAddNodeAfterConnectedCallback(host_node_info_->GetKadKeyPrefix(),
                                                      std::bind(&ConnectionManager::OnAddNodeAfterConnected,
                                                                shared_from_base<ConnectionManager>(),
                                                                std::placeholders::_1,
                                                                std::placeholders::_2,
                                                                std::placeholders::_3));

    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "connection manager init success");
    return true;
}

// get all seeds
std::vector<NodeDetail> ConnectionManager::GetAllSeeds() {
    // std::unique_lock<std::mutex> lock(boot_seeds_mutex_);
    // return boot_seeds_;

    std::vector<NodeDetail> seeds;
    std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
    for (const auto& item : app_nodes_map_) {
        seeds.push_back(item.second);
    }

    return seeds;
}

bool ConnectionManager::CheckSeeds(const NodeInfoPtr& node_info) {
    /*
    std::unique_lock<std::mutex> lock(boot_seeds_mutex_);
    for (const auto& item : boot_seeds_) {
        if (item.nid_ == node_info->GetNid()) {
            return true;
        }
    }

    return false;
    */

    std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
    for (const auto& item : app_nodes_map_) {
        if (item.second.nid_ == node_info->GetNid()) {
            return true;
        }
    }

    return false;
}

// cubenet.p2p.connection_options.heartbeat_interval: 6000
// cubenet.p2p.connection_options.heartbeat_lost_count: 3
// cubenet.p2p.connection_options.connection_check_interval: 5000
// cubenet.p2p.connection_options.srtt_policy: 0
// cubenet.p2p.routing_options.bootstrap_interval: 2000
// cubenet.p2p.routing_options.findnode_interval: 3000
// cubenet.p2p.routing_options.pingnode_interval: 5000
// cubenet.p2p.routing_options.max_in_degree_nodes: 100
// cubenet.p2p.routing_options.max_out_degree_nodes: 100
// cubenet.p2p.broadcast_options.strategy: spt
bool ConnectionManager::ModifyConfig(const std::map<std::string, std::string>& new_config_map) {
    auto ifind = new_config_map.find("cubenet.p2p.connection_options.heartbeat_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.connection_options.heartbeat_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.heartbeat_interval_ = uint_value;
        heartbeat_interval_ = std::chrono::milliseconds(connection_options_.heartbeat_interval_);

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.connection_options.heartbeat_interval:%u",
                            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.check_srtt_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.connection_options.check_srtt_interval out of "
                                 "range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.check_srtt_interval_ = uint_value;
        check_srtt_interval_ = std::chrono::milliseconds(10 * connection_options_.check_srtt_interval_);
        check_srtt_interval_quick_ = std::chrono::milliseconds(connection_options_.check_srtt_interval_);

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.connection_options.connection_check_interval:%u",
                            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.connection_check_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.connection_options.connection_check_interval out of "
                                 "range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.connection_check_interval_ = uint_value;

        check_connect_interval_ = std::chrono::milliseconds(connection_options_.connection_check_interval_);
        check_remove_interval_ = std::chrono::milliseconds(connection_options_.connection_check_interval_);

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.connection_options.connection_check_interval:%u",
                            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.findnode_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.routing_options.findnode_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.findnode_interval_ = uint_value;

        find_node_interval_ = std::chrono::milliseconds(routing_options_.findnode_interval_);

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.routing_options.findnode_interval:%u",
                            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.pingnode_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.routing_options.pingnode_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.pingnode_interval_ = uint_value;

        pingnode_interval_ = std::chrono::milliseconds(routing_options_.pingnode_interval_);

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.routing_options.pingnode_interval:%u",
                            uint_value);
    }

    if (host_node_info_->GetKadKeyPrefix() == KadKeyPrefixToString(DefaultKadKeyPrefix)) {
        ifind = new_config_map.find("cubenet.p2p.routing_options.max_in_degree_nodes");
        if (ifind != new_config_map.end()) {
            auto value = std::stoul(ifind->second);
            // Check if the converted value fits into uint32_t
            if (value > std::numeric_limits<uint32_t>::max()) {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                     "cubenet.p2p.routing_options.max_in_degree_nodes out of range for uint32_t");
                return false;
            }
            uint32_t uint_value = static_cast<uint32_t>(value);
            routing_options_.max_in_degree_nodes_ = uint_value;

            max_in_degree_ = routing_options_.max_in_degree_nodes_;

            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "modifyconfig ok, reset cubenet.p2p.routing_options.max_in_degree_nodes:%u",
                                uint_value);
        }

        ifind = new_config_map.find("cubenet.p2p.routing_options.max_out_degree_nodes");
        if (ifind != new_config_map.end()) {
            auto value = std::stoul(ifind->second);
            // Check if the converted value fits into uint32_t
            if (value > std::numeric_limits<uint32_t>::max()) {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                     "cubenet.p2p.routing_options.max_out_degree_nodes out of range for uint32_t");
                return false;
            }
            uint32_t uint_value = static_cast<uint32_t>(value);
            routing_options_.max_out_degree_nodes_ = uint_value;

            max_out_degree_ = routing_options_.max_out_degree_nodes_;

            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "modifyconfig ok, reset cubenet.p2p.routing_options.max_out_degree_nodes:%u",
                                uint_value);
        }
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.srtt_policy");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.connection_options.srtt_policy out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.srtt_policy_ = uint_value;

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.connection_options.srtt_policy:%u",
                            uint_value);

        if (connection_options_.p2p_mesh_type_ == kFullMesh
            && (connection_options_.srtt_policy_ != SRttPolicy::kSRttPolicyClose)) {
            connection_options_.srtt_policy_ = SRttPolicy::kSRttPolicyClose;
        }
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.max_client_connection_size");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.connection_options.max_client_connection_size out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.max_client_connection_size_ = uint_value;

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.connection_options.max_client_connection_size:%u",
                            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.max_server_connection_size");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.connection_options.max_server_connection_size out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.max_server_connection_size_ = uint_value;

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.connection_options.max_server_connection_size:%u",
                            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.max_connection_factor");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.connection_options.max_connection_factor out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.max_connection_factor_ = uint_value;

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.connection_options.max_connection_factor:%u",
                            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.neighbor_check_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.routing_options.neighbor_check_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.neighbor_check_interval_ = uint_value;

        neighbor_check_interval_ = std::chrono::milliseconds(routing_options_.neighbor_check_interval_);

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.routing_options.neighbor_check_interval:%u",
                            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.neighbor_check_expire_time");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "cubenet.p2p.routing_options.neighbor_check_expire_time out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.neighbor_check_expire_time_ = uint_value;

        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "modifyconfig ok, reset cubenet.p2p.routing_options.neighbor_check_expire_time:%u",
                            uint_value);
    }

    return true;
}

bool ConnectionManager::AddBlackLists(const std::set<std::string>& blacklists_set) {
    std::set<std::string> result;
    {
        std::unique_lock<std::mutex> lock(runtime_mutex_);
        std::set_union(runtime_blacklists_.begin(),
                       runtime_blacklists_.end(),
                       blacklists_set.begin(),
                       blacklists_set.end(),
                       std::inserter(result, result.end()));
        runtime_blacklists_ = result;
    }

    std::vector<NodeDetail> remove_nodes;
    for (const auto& item : result) {
        NodeDetail nd;
        nd.nid_ = item;
        remove_nodes.push_back(nd);
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "AddBlackLists nid:%s, will try to RemoveNodes",
                            HexEncode(item).c_str());
    }

    CacheRuntimeBlackLists();
    RemoveNodes(remove_nodes);
    return true;
}

bool ConnectionManager::RemoveBlackLists(const std::set<std::string>& blacklists_set) {
    {
        std::unique_lock<std::mutex> lock(runtime_mutex_);
        for (auto it = runtime_blacklists_.begin(); it != runtime_blacklists_.end();) {
            auto ifind = std::find(blacklists_set.begin(), blacklists_set.end(), *it);
            if (ifind != blacklists_set.end()) {
                it = runtime_blacklists_.erase(it);
            } else {
                ++it;
            }
        }

        for (const auto& item : blacklists_set) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "RemoveBlackLists nid:%s", HexEncode(item).c_str());
        }
    }

    CacheRuntimeBlackLists();
    return true;
}

bool ConnectionManager::StartUp() {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "network connection_manager start up...");
    if (!connection_thread_group_->Startup()) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "startup io thread group failed.");
        return false;
    }
    if (!metrics_connection_thread_group_->Startup()) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "startup io thread group failed.");
        return false;
    }

    PrintStatus();
    Bootstrap();
    FindNode();
    CheckWaitingConnect();
    CheckSRtt();
    UpAndDown();
    CheckHeartBeat();
    // CheckOutDegreeFull();
    NeighborCheck();
    return true;
}

bool ConnectionManager::ShutDown() {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "shutdown connection manager");
    if (heartbeat_timer_) {
        // maybe return befor init finished, so timer_ maybe nullptr
        heartbeat_timer_->Cancel();
    }
    if (bootstrap_timer_) {
        bootstrap_timer_->Cancel();
    }
    if (find_node_timer_) {
        find_node_timer_->Cancel();
    }
    if (up_and_down_timer_) {
        up_and_down_timer_->Cancel();
    }
    if (check_conn_timer_) {
        check_conn_timer_->Cancel();
    }
    if (check_remove_timer_) {
        check_remove_timer_->Cancel();
    }
    if (pick_good_nodes_timer_) {
        pick_good_nodes_timer_->Cancel();
    }
    if (print_timer_) {
        print_timer_->Cancel();
    }
    if (check_out_degree_empty_timer_) {
        check_out_degree_empty_timer_->Cancel();
    }
    if (delay_callonce_timer_) {
        delay_callonce_timer_->Cancel();
    }
    if (neighbor_check_timer_) {
        neighbor_check_timer_->Cancel();
    }

    if (connection_options_.p2p_mesh_type_ == P2pMeshType::kFullMesh) {
        // need destroy priority [kLEVEL1, kLEVEL2, kLEVEL3] sessions
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "connection manager is kFullMesh type, will destroy sessions of priority:1,2,3");
        std::set<NetworkPriority> priority_list = {NetworkPriority::kLEVEL1,
                                                   NetworkPriority::kLEVEL2,
                                                   NetworkPriority::kLEVEL3};

        std::map<std::string, NodeInfoPtr> all_nodes_tmp;
        {
            std::unique_lock<std::mutex> lock(all_nodes_mutex_);
            all_nodes_tmp = all_nodes_;
        }

        for (const auto& item : all_nodes_tmp) {
            auto deliver = GetDeliver(item.first);
            if (deliver) {
                deliver->RemoveSession(priority_list, true);
            }
        }
    }

    // transport_->Shutdown();
    if (connection_thread_group_) {
        connection_thread_group_->Shutdown();
    }
    if (metrics_connection_thread_group_) {
        metrics_connection_thread_group_->Shutdown();
    }

    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "shutdown connection manager success");
    return true;
}

P2pMeshType ConnectionManager::GetMeshType() const {
    return static_cast<P2pMeshType>(connection_options_.p2p_mesh_type_);
}

void ConnectionManager::Bootstrap() {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "start join timer of connection_manager:%s",
                        HexSubstr(host_node_info_->Xid()).c_str());
    Join();
}

bool ConnectionManager::UpdateHostNodeEndpoints(const std::vector<NodeDetail>& add_nodes) {
    // for better performance, append to wait_ping_nodes_map, no need find_nodes anymore

    std::set<NodeEndPoint> total_np;
    std::vector<NodeEndPoint> app_np;
    for (const auto& add_item : add_nodes) {
        if (add_item.nid_.size() != NID_SIZE) {
            continue;
        }
        auto node_info = std::make_shared<NodeInfo>();
        auto kad_key = std::make_shared<KadKey>();
        kad_key->xprefix_ = host_node_info_->KadKey()->xprefix_;
        // auto nid_bytes = mycrypto::Digester::Digest(add_item.node_id_).asBytes();
        // std::copy(nid_bytes.begin(), nid_bytes.end(), kad_key->xnode_id_.nid_);
        std::copy(add_item.nid_.begin(), add_item.nid_.end(), kad_key->nid_.nid_);
        node_info->SetXid(kad_key->Get());
        if (node_info->Xid() == host_node_info_->Xid()) {
            app_np = add_item.endpoints_;
            break;
        }
    }
    std::set<NodeEndPoint> app_np_set{app_np.begin(), app_np.end()};
    total_np = app_np_set;

    do {
        if (total_np.size() >= connection_options_.max_find_node_ip_cnt_) {
            break;
        }

        std::vector<NodeEndPoint> host_np = host_node_info_->GetNodeEndPoints();
        for (const auto& ep_item : host_np) {
            auto ip = ep_item.ip_;
            auto port = ep_item.port_;
            // auto protocol = ep_item.protocol_;
            // auto address_type = ep_item.address_type_;

            bool found_flag = false;
            for (auto& ep_item_app : app_np) {
                if ((ep_item_app.ip_ == ip)
                    && (ep_item_app.port_ == port) /* && (ep_item_app.protocol_ == protocol) && (ep_item_app.address_type_ == address_type) */) {
                    found_flag = true;
                    break;
                }
            }
            if (!found_flag) {
                // found new ip:port from app
                total_np.insert(ep_item);
                if (total_np.size() >= connection_options_.max_find_node_ip_cnt_) {
                    break;
                }
            }
        }  // end for (const auto& ep_item : host_np) {

    } while (0);

    for (const auto& ep_item : total_np) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "update public_ip:%s port:%u of host_node:%s total_ip_list_size:%zu",
                            ep_item.ip_.c_str(),
                            ep_item.port_,
                            HexEncode(host_node_info_->Xid()).c_str(),
                            total_np.size());
    }

    for (auto it = total_np.begin(); it != total_np.end();) {
        auto n = *it;
        if (n.ip_ == "0.0.0.0") {
            it = total_np.erase(it);
        } else {
            ++it;
        }
    }

    host_node_info_->UpdateNodeEndPoints({total_np.begin(), total_np.end()});
    return true;
}

bool ConnectionManager::UpdateNodeList(const std::vector<NodeDetail>& add_nodes,
                                       const std::vector<NodeDetail>& remove_nodes) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "update node list. add size:%u, remove size:%u",
                        add_nodes.size(),
                        remove_nodes.size());
    {
        std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
        for (const auto& item : add_nodes) {
            if (CheckBlacklists(item.nid_)) {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "found nid:%s in blacklists, UpdateNodeList ignore",
                                    HexEncode(item.nid_));
                continue;
            }
            if (app_nodes_map_.find(item.nid_) == app_nodes_map_.end()) {
                app_nodes_map_[item.nid_] = item;
            }
        }
        for (const auto& item : remove_nodes) {
            auto it = app_nodes_map_.find(item.nid_);
            if (it != app_nodes_map_.end()) {
                app_nodes_map_.erase(it);
            }
        }
    }
    CacheAppNodes();
    UpdateHostNodeEndpoints(add_nodes);

    if (connection_options_.p2p_mesh_type_ != P2pMeshType::kFullMesh) {
        // should not remove and disconnect nodes in remove_nodes vector, only remove nodes from seeds(app_nodes_map)
        return AddNodes(add_nodes);
    } else {
        return AddNodes(add_nodes) && RemoveNodes(remove_nodes);
    }
}

bool ConnectionManager::AddNodes(const std::vector<NodeDetail>& new_nodes) {
    if (new_nodes.size() == 0) {
        return true;
    }

    // add to all_nodes_ & waiting_connect_ndoes_
    for (const auto& n : new_nodes) {
        auto kad_key = std::make_shared<KadKey>();
        kad_key->xprefix_ = host_node_info_->KadKey()->xprefix_;
        std::copy(n.nid_.begin(), n.nid_.end(), kad_key->nid_.nid_);
        auto node_info = std::make_shared<NodeInfo>();
        node_info->SetXid(kad_key->Get());
        node_info->SetEndpoints(n.endpoints_);
        node_info->SetPubkey(n.pubkey_);
        if (CheckBlacklists(node_info)) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "found nid:%s in blacklists, AddNodes ignore",
                                HexEncode(node_info->GetNid()));
            continue;
        }

        {
            // add to all_nodes_
            std::unique_lock<std::mutex> guard(all_nodes_mutex_);
            auto tmp_ifind = all_nodes_.find(n.nid_);
            if (tmp_ifind != all_nodes_.end()) {
                MergeNodeEndpoints(tmp_ifind->second, node_info);
            } else {
                all_nodes_[n.nid_] = node_info;
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "addnode nid:%s to all_nodes",
                                    HexEncode(n.nid_));
            }
        }
        {  // add to waiting_connect_nodes_
            if (n.nid_ != global_host_->GetNid()) {
                std::lock_guard<std::mutex> guard(waiting_connect_nodes_mutex_);
                auto ifind = waiting_connect_nodes_.find(n.nid_);
                if (ifind != waiting_connect_nodes_.end()) {
                    MergeNodeEndpoints(ifind->second, node_info);
                } else {
                    waiting_connect_nodes_[n.nid_] = node_info;
                }
            }
        }
        {  // remove from waiting_remove_nodes_
            std::lock_guard<std::mutex> guard(waiting_remove_nodes_mutex_);
            waiting_remove_nodes_.erase(n.nid_);
        }
        DelFailedPingNode(n.nid_);
    }
    return true;
}

bool ConnectionManager::AddNodes(const std::vector<NodeDetail>& new_nodes, bool call_from_findnode) {
    if (!call_from_findnode) {
        // call from application layer
        return AddNodes(new_nodes);
    }

    // findnode return nodes, AddNodes or update nodes

    if (new_nodes.size() == 0) {
        return true;
    }

    uint32_t app_nodes_map_size = 0;
    {
        std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
        app_nodes_map_size = app_nodes_map_.size();
    }

    // add to all_nodes_ & waiting_connect_ndoes_
    for (const auto& n : new_nodes) {
        auto kad_key = std::make_shared<KadKey>();
        kad_key->xprefix_ = host_node_info_->KadKey()->xprefix_;
        std::copy(n.nid_.begin(), n.nid_.end(), kad_key->nid_.nid_);
        auto node_info = std::make_shared<NodeInfo>();
        node_info->SetXid(kad_key->Get());
        node_info->SetEndpoints(n.endpoints_);
        node_info->SetPubkey(n.pubkey_);
        if (CheckBlacklists(node_info)) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "found nid:%s in blacklists, AddNodes ignore",
                                HexEncode(node_info->GetNid()));
            continue;
        }

        bool add_update_status = false;
        {
            // add to all_nodes_
            std::unique_lock<std::mutex> guard(all_nodes_mutex_);
            auto tmp_ifind = all_nodes_.find(n.nid_);
            if (routing_options_.find_node_policy_ == kFindNodeLimitSize) {
                if (all_nodes_.size() >= (app_nodes_map_size + routing_options_.findnode_limit_size_)) {
                    // only update ip/port of exist nodes
                    if (tmp_ifind != all_nodes_.end()) {
                        MergeNodeEndpoints(tmp_ifind->second, node_info);
                        add_update_status = true;
                    }
                } else {
                    // add or update
                    if (tmp_ifind != all_nodes_.end()) {
                        MergeNodeEndpoints(tmp_ifind->second, node_info);
                        add_update_status = true;
                    } else {
                        all_nodes_[n.nid_] = node_info;
                        add_update_status = true;
                    }
                }
            } else if (routing_options_.find_node_policy_ == kFindNodeClose) {
                // only update ip/port of exist nodes
                if (tmp_ifind != all_nodes_.end()) {
                    MergeNodeEndpoints(tmp_ifind->second, node_info);
                    add_update_status = true;
                }
            } else { /* routing_options_.find_node_policy_ == kFindNodeNormal */
                // add or update
                if (tmp_ifind != all_nodes_.end()) {
                    MergeNodeEndpoints(tmp_ifind->second, node_info);
                    add_update_status = true;
                } else {
                    all_nodes_[n.nid_] = node_info;
                    add_update_status = true;
                }
            }
        }

        {  // add to waiting_connect_nodes_
            if ((n.nid_ != global_host_->GetNid()) && add_update_status) {
                std::lock_guard<std::mutex> guard(waiting_connect_nodes_mutex_);
                auto ifind = waiting_connect_nodes_.find(n.nid_);
                if (ifind != waiting_connect_nodes_.end()) {
                    MergeNodeEndpoints(ifind->second, node_info);
                } else {
                    waiting_connect_nodes_[n.nid_] = node_info;
                }
            }
        }
        {  // remove from waiting_remove_nodes_
            std::lock_guard<std::mutex> guard(waiting_remove_nodes_mutex_);
            if (add_update_status) {
                waiting_remove_nodes_.erase(n.nid_);
            }
        }

        if (add_update_status) {
            DelFailedPingNode(n.nid_);
        }
    }

    return true;
}

bool ConnectionManager::RemoveNodes(const std::vector<NodeDetail>& nodes) {
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "will remove nodes size:%zu", nodes.size());
    if (nodes.size() == 0) {
        return true;
    }
    std::vector<NodeInfoPtr> waiting_remove_nodes;
    for (auto n : nodes) {
        NodeInfoPtr node_info = GetNodeInfoByNid(n.nid_);
        if (nullptr == node_info) {
            continue;
        }
        waiting_remove_nodes.push_back(node_info);
        {
            std::unique_lock<std::mutex> guard(all_nodes_mutex_);
            all_nodes_.erase(n.nid_);
        }
        {
            std::lock_guard<std::mutex> guard(waiting_connect_nodes_mutex_);
            waiting_connect_nodes_.erase(n.nid_);
        }

        if (mem_stat_) {
            mem_stat_->RemoveNeighbor(node_info->GetNid());
        }
        remove_node_callback_(node_info);
        {
            std::lock_guard<std::mutex> lock(working_connections_mutex_);
            auto it = working_connections_.find(n.nid_);
            if (it != working_connections_.end()) {
                working_connections_.erase(it);
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "remove deliver:%s from working_connections_ ok",
                                    HexEncode(n.nid_));
            }
        }
        PushWorkingMetrics();
        DelFailedPingNode(n.nid_);

    }  // end for (auto n : nodes)...

    std::set<NetworkPriority> priority_list;
    if (connection_options_.p2p_mesh_type_ == P2pMeshType::kFullMesh) {
        // disconnect 1/2/3
        priority_list.insert(NetworkPriority::kLEVEL1);
        priority_list.insert(NetworkPriority::kLEVEL2);
        priority_list.insert(NetworkPriority::kLEVEL3);
    } else {
        priority_list.insert(NetworkPriority::kLEVEL0);
    }

    // disconnect nodes now
    for (auto& node_info : waiting_remove_nodes) {
        DisconnectNode(node_info, priority_list);
    }

    return true;
}

bool ConnectionManager::RemoveNodeFromNetwork(const NodeInfoPtr& node_info) {
    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                        "will try to RemoveNodeFromNetwork, nid:%s",
                        HexEncode(node_info->Xid()).c_str());

    {
        std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
        auto it = app_nodes_map_.find(node_info->GetNid());
        if ((it != app_nodes_map_.end())) {
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "RemoveNodeFromNetwork abort, nid:%s from application layer,",
                                HexEncode(node_info->Xid()));
            return false;
        }
    }

    {
        std::unique_lock<std::mutex> lock(black_list_nodes_map_mutex_);
        BlackNodeInfo black_info;
        black_info.node_info_ = node_info;
        black_list_nodes_map_[node_info->GetNid()] = black_info;
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "add to black_list_nodes_map nid:%s, map size:%zu",
                            HexEncode(node_info->Xid()).c_str(),
                            black_list_nodes_map_.size());
        {
            // metrics
            auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_BLACK_LIST_NODES_NUM, black_list_nodes_map_.size(), label);
        }
    }

    {
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        auto it = all_nodes_.find(node_info->GetNid());
        if (it != all_nodes_.end()) {
            all_nodes_.erase(it);
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "RemoveNode from all_nodes_ ok, nid:%s",
                                HexEncode(node_info->Xid()).c_str());
        }
    }

    {
        std::unique_lock<std::mutex> lock(waiting_connect_nodes_mutex_);
        auto it = waiting_connect_nodes_.find(node_info->GetNid());
        if (it != waiting_connect_nodes_.end()) {
            waiting_connect_nodes_.erase(it);
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "RemoveNode from waiting_connect_nodes_ ok, nid:%s",
                                HexEncode(node_info->Xid()).c_str());
        }
    }

    {
        std::unique_lock<std::mutex> lock(waiting_remove_nodes_mutex_);
        auto it = waiting_remove_nodes_.find(node_info->GetNid());
        if (it != waiting_remove_nodes_.end()) {
            waiting_remove_nodes_.erase(it);
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "RemoveNode from waiting_remove_nodes_ ok, nid:%s",
                                HexEncode(node_info->Xid()).c_str());
        }
    }

    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                        "RemoveNodeFromNetwork ok, nid:%s",
                        HexEncode(node_info->Xid()).c_str());
    return true;
}

DeliverPtr ConnectionManager::GetDeliver(const std::string& nid) {
    return transport_->GetDeliver(nid);
}

bool ConnectionManager::CheckSRtt() {
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "ttt --- CheckSRtt begin ---");
    do {
        // get new from all_connections_
        auto new_node_list = GetBestConnections();
        if (new_node_list.empty()) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "GetBestConnections is empty");
            break;
        }
        auto working_out_node_list = GetWorkingOutNodes();
        // compare with working_connections_
        std::vector<NodeInfoPtr> will_up;
        std::vector<NodeInfoPtr> will_down;
        if (false
            == ConnectionSelector::GetDiffOutNodes(connection_options_.srtt_policy_,
                                                   max_out_degree_,
                                                   working_out_node_list,
                                                   new_node_list,
                                                   will_up,
                                                   will_down)) {
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "get diff nodes failed");
            break;
        }

        for (auto it = will_up.begin(); it != will_up.end();) {
            auto node_info = *it;
            if (!VerifyNetworkAccess(node_info)) {
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "verify network access failed of nid:%s, "
                                    "will remove from will_up(pingnode)",
                                    HexEncode(node_info->GetNid()).c_str());
                it = will_up.erase(it);
            } else {
                ++it;
            }
        }

        {
            std::lock_guard<std::mutex> lock(waiting_up_and_down_nodes_mutex_);
            waiting_down_nodes_.clear();
            waiting_up_nodes_.clear();
            for (auto& n : will_down) {
                waiting_down_nodes_.emplace_back(n->GetNid());
            }
            for (auto& n : will_up) {
                waiting_up_nodes_.emplace_back(n->GetNid());
            }
        }
    } while (0);
    if (IsWorkingEmpty() || !IsOutFull()) {
        pick_good_nodes_timer_->ExpiresAfter(check_srtt_interval_quick_);
    } else {
        pick_good_nodes_timer_->ExpiresAfter(check_srtt_interval_);
    }
    pick_good_nodes_timer_->AsyncWait(std::bind(&ConnectionManager::CheckSRtt, shared_from_base<ConnectionManager>()));
    return true;
}

bool ConnectionManager::CheckHeartBeat() {
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "ttt --- checkHeartbeat");
    auto duration = std::chrono::system_clock::now().time_since_epoch();
    uint64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();

    {
        std::vector<std::shared_ptr<NodeSession>> unhealth_vec;
        for (const auto& c : transport_->GetAllDelivers()) {
            auto node_info = GetNodeInfoByNid(c.first);  // attention: has lock
            if (nullptr == node_info) {
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "get NodeInfo of nid:%s failed.",
                                    HexEncode(c.first).c_str());
                continue;
            }
            // update srtt use last value
            node_info->rtt_ = c.second->GetRtt();
            auto new_srtt = GetSRttByRtt(node_info->srtt_, node_info->rtt_);
            if (std::fabs(new_srtt - node_info->srtt_) >= 10.0) {
                node_info->sync_srtt_ = true;
            } else {
                node_info->sync_srtt_ = false;
            }
            node_info->srtt_ = new_srtt;
            // set to DEFAULT_MAX_RTT
            // this value will be changed by heartbeat rsp.
            // if no rsp. this big value will be used.
            c.second->ResetRttToMax();
            // begin new epoch heartbeat
            for (const auto& s : c.second->GetAllSession()) {
                auto node_session = std::dynamic_pointer_cast<NodeSession>(s);

                types::TransportHeartBeatReq req;
                req.send_time = ms;
                size_t pack_size =
                    ssz::SSZObjectView<types::TransportHeartBeatReq>::PackedSize(req,
                                                                                 node_session->GetLowerSpecversion());
                std::vector<uint8_t> req_data(pack_size);
                ssz::SSZObjectView<types::TransportHeartBeatReq> view{ssz::Buffer{req_data.data(), req_data.size()}};
                view.Pack(req, node_session->GetLowerSpecversion());

                auto req_data_ptr = std::make_shared<bytes>(req_data.begin(), req_data.end());
                node_session->WriteMessage(req_data_ptr, MessageType::kTransportHeartBeatReq);
                // CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "send heartbeat to
                // node:%s", HexSubstr(c.first).c_str());
                // check hb timeout
                if (!node_session->HeartBeatHealth()) {
                    unhealth_vec.emplace_back(node_session);
                }

#ifdef CUBE_ENABLE_UT_MODE
                static uint32_t count = 0;
                // std::cerr << "UT mode: begin for " << __func__ << std::endl;
                if (nullptr != getenv("cube_ut_force_heartbeat_timeout")) {
                    if (count >= 1) {
                        if (unhealth_vec.size() != 1) {
                            unhealth_vec.emplace_back(node_session);
                        }
                    }
                }
                ++count;
#endif
            }
        }
        for (const auto& ns : unhealth_vec) {
            if (!ns) {
                // should not happen
                continue;
            }
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "heartbeat timeout for session_id %s node:%s",
                                ns->GetSessionId().value_.hex().substr(0, 8).c_str(),
                                ns->GetHexShortNid().c_str());
            auto dv = ns->GetDeliver();
            if (dv) {
                // heartbeat failed
                boost::system::error_code error = make_error_code(boost::system::errc::timed_out);
                dv->OnError(ns, error);
                {
                    std::map<std::string, std::string> label_map;
                    label_map["netid"] = HexEncode(host_node_info_->GetKadKeyPrefix());
                    // label_map["target"] = ns->GetChannel()->GetRemoteAddr().address().to_string() +
                    // std::to_string(ns->GetChannel()->GetRemoteAddr().port());
                    label_map["target"] = HexEncode(ns->GetChannel()->GetNodeId());
                    label_map["priority"] = ns->GetPriority();
                    CETINA_COUNTER_INC_WITH_LABELS(K_CUBENET_HEARTBEAT_TIMEOUT_NUM, label_map);
                }
            } else {
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "GetDeliver of nid:%s failed. heartbeat timeout onerror failed",
                                    ns->GetHexShortNid().c_str());
            }
        }
        {  // metrics
            std::vector<NodeInfoPtr> tmp;
            for (const auto& c : transport_->GetAllDelivers()) {
                auto node_info = GetNodeInfoByNid(c.first);  // has lock
                if (nullptr != node_info) {
                    tmp.emplace_back(node_info);
                }
            }

            float all_sum = 0;
            float all_cnt = 0;
            float out_sum = 0;
            float out_cnt = 0;
            for (const auto& n : tmp) {
                all_sum += n->GetSRtt();
                ++all_cnt;

                InOutDegree degree;
                if (!GetDegreeByDeliverSession(n->GetNid(), degree)) {
                    continue;
                }

                if (degree == InOutDegree::kOutDegree) {
                    out_sum += n->GetSRtt();
                    ++out_cnt;
                }
            }

            auto avg_srtt_out = out_sum / out_cnt;
            auto avg_srtt_inout = all_sum / all_cnt;
            CETINA_GAUGE_SET(K_CUBENET_NODE_AVG_SRTT_OUT, avg_srtt_out);
            CETINA_GAUGE_SET(K_CUBENET_NODE_AVG_SRTT_INOUT, avg_srtt_inout);
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "my avg_srtt_out %f, avg_srtt_inout %f",
                                avg_srtt_out,
                                avg_srtt_inout);
        }
    }
    heartbeat_timer_->ExpiresAfter(heartbeat_interval_);
    heartbeat_timer_->AsyncWait(std::bind(&ConnectionManager::CheckHeartBeat, shared_from_base<ConnectionManager>()));
    return true;
}

bool ConnectionManager::CheckWaitingConnect() {
    ++conn_counter_;
    std::set<NetworkPriority> priority_list;
    if (connection_options_.p2p_mesh_type_ == P2pMeshType::kFullMesh) {
        uint32_t tmp_priority = uint32_t(NetworkPriority::kLEVEL0);
        while (tmp_priority <= uint32_t(connection_options_.max_priority_)) {
            priority_list.insert(NetworkPriority(tmp_priority));
            ++tmp_priority;
        }
    } else {
        priority_list = {NetworkPriority::kLEVEL0};
    }
    auto host_nid = global_host_->GetNid();
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "CheckWaitingConnect priority_list size:%u counter:%u",
                        priority_list.size(),
                        conn_counter_);

    uint32_t waiting_connect_nodes_size = 0;
    std::vector<NodeInfoPtr> connected_node;

    std::vector<NodeInfoPtr> waiting_connect_nodes_vec;
    {
        std::lock_guard<std::mutex> lock(waiting_connect_nodes_mutex_);
        for (const auto& n : waiting_connect_nodes_) {
            waiting_connect_nodes_vec.push_back(n.second);
        }
    }

    /*
    std::random_device rd;
    std::mt19937 g(rd());
    std::shuffle(waiting_connect_nodes_vec.begin(), waiting_connect_nodes_vec.end(), g);
    */

    waiting_connect_nodes_size = waiting_connect_nodes_.size();
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "ttt --- check waiting connect size:%u ---",
                        waiting_connect_nodes_size);

    auto max_connect_retry_count = connection_options_.max_connect_retry_count_;
    for (const auto& n : waiting_connect_nodes_vec) {
        // Check if all session has been connected, because remove cannot take affect right now, for debug
        auto deliver_tmp = GetDeliver(n->GetNid());
        if (!deliver_tmp) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "msg4001 nid:%s has no deliver object",
                                HexEncode(n->GetNid()));
        } else {
            auto priority_list_tmp = priority_list;
            auto priority_list_not_exist = deliver_tmp->CheckFullSession(priority_list_tmp);
            if (priority_list_not_exist.size() > 0) {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "msg4002 nid:%s not full, need connect",
                                    HexEncode(n->GetNid()));
            } else {
                CUBE_LOG_INFO_TABLE(
                    HexSubstr(host_node_info_->Xid()),
                    "msg4003 get exist deliver. nid:%s has connected all session for all priority under all protocol",
                    HexSubstr(n->GetNid()).c_str());
                connected_node.emplace_back(n);
                continue;
            }
        }
        if (CheckBlacklists(n)) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "found nid:%s in blacklists, check waiting connect ignore",
                                HexEncode(n->GetNid()));
            continue;
        }

        auto priority_list_tmp = priority_list;
        if (!VerifyNetworkAccess(n)) {
            CUBE_LOG_WARN_TABLE(
                HexSubstr(host_node_info_->Xid()),
                "ttt --- check waiting connect verify network access failed of nid:%s, only enable priority = kLEVEL0",
                HexSubstr(n->GetNid()));
            priority_list_tmp = {NetworkPriority::kLEVEL0};
        }

        if (n->connect_count_.load() >= max_connect_retry_count) {
            CUBE_LOG_WARN_TABLE(
                HexSubstr(host_node_info_->Xid()),
                "ttt --- check waiting connect try to removenodefromnetwork, nid:%s connect_count:%u ---",
                HexSubstr(n->GetNid()),
                n->connect_count_.load());
            // need remove this node
            bool deleted = RemoveNodeFromNetwork(n);
            if (deleted) {
                continue;
            }
        }
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "check waiting connect node:%s connect_count:%u",
                             HexSubstr(n->Xid()),
                             n->connect_count_.load());
        auto deliver = GetDeliver(n->GetNid());
        if (!deliver) {
            ++n->connect_count_;
            deliver = Transport::CreateDeliverInstance(transport_);
            deliver->Connect(n, priority_list_tmp);
        } else {
            auto priority_list_not_exist = deliver->CheckFullSession(priority_list_tmp);
            if (priority_list_not_exist.size() > 0) {
                n->connect_count_.store(0);
                // not all priority session connected
                deliver->Connect(n, priority_list_not_exist);
            } else {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "get exist deliver. nid:%s has connected all session for all priority "
                                    "under all protocol",
                                    HexSubstr(n->GetNid()).c_str());
                connected_node.emplace_back(n);
                n->connect_count_.store(0);
            }
        }
    }  // end for (const auto& n : waiting_connect_nodes_)

    {
        std::unique_lock<std::mutex> lock(waiting_connect_nodes_mutex_);
        for (auto& n : connected_node) {
            n->connect_count_.store(0);
            waiting_connect_nodes_.erase(n->GetNid());
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "erase node from waiting_connect_nodes_. nid:%s",
                                HexSubstr(n->GetNid()).c_str());
        }
    }

    // especially for fullmesh network
    std::map<std::string, NodeInfoPtr> all_nodes_tmp;
    if ((waiting_connect_nodes_size == 0) && (connection_options_.p2p_mesh_type_ == P2pMeshType::kFullMesh)) {
        {
            std::unique_lock<std::mutex> lock(all_nodes_mutex_);
            all_nodes_tmp = all_nodes_;
        }

        for (const auto& it : all_nodes_tmp) {
            auto n = it.second;
            if (CheckBlacklists(n)) {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "found nid:%s in blacklists, check waiting connect ignore",
                                    HexEncode(n->GetNid()));
                continue;
            }
            auto priority_list_tmp = priority_list;
            if (!VerifyNetworkAccess(n)) {
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "ttt --- check waiting connect nid:%s VerifyNetworkAccess return false, only "
                                    "enable priority = kLEVEL0",
                                    HexSubstr(n->GetNid()));
                priority_list_tmp = {NetworkPriority::kLEVEL0};
            }
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "fullmesh network timer connect to all nodes, nid:%s",
                                HexEncode(it.first));
            auto deliver = GetDeliver(it.first);
            if (!deliver) {
                deliver = Transport::CreateDeliverInstance(transport_);
                deliver->Connect(n, priority_list_tmp);
            } else {
                auto priority_list_not_exist = deliver->CheckFullSession(priority_list_tmp);
                if (priority_list_not_exist.size() > 0) {
                    // not all priority session connected
                    deliver->Connect(n, priority_list_not_exist);
                }
            }
        }
    }

    // random 1 - 5 s
    auto random_time = (RandomUint32() % 5 + 1) * 1000;
    check_conn_timer_->ExpiresAfter(check_connect_interval_ + std::chrono::milliseconds(random_time));
    check_conn_timer_->AsyncWait(
        std::bind(&ConnectionManager::CheckWaitingConnect, shared_from_base<ConnectionManager>()));
    return true;
}

std::vector<NodeInfoPtr> ConnectionManager::GetBestConnections() {
    std::vector<NodeInfoPtr> best;
    std::map<std::string, DeliverPtr> tmp;  // nid
    std::vector<NodeInfoPtr> out;
    {
        auto transport_deliver_map = transport_->GetAllDelivers();
        auto except_ping = GetFailedPingNodes();
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "transport->GetAllDelivers().size()=%u, FailedPingNode size:%u",
                             transport_deliver_map.size(),
                             except_ping.size());
        for (const auto& o : transport_deliver_map) {
            // except failed ping node
            auto it = std::find(except_ping.begin(), except_ping.end(), o.first);
            if (it == except_ping.end()) {
                tmp[o.first] = o.second;
            }
        }
    }
    {
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        for (const auto& n : tmp) {
            auto it = all_nodes_.find(n.first);
            if (it != all_nodes_.end()) {
                InOutDegree degree;
                if (!GetDegreeByDeliverSession(it->second->GetNid(), degree)) {
                    continue;
                }

                if (degree == kOutDegree) {
                    out.emplace_back(it->second);
                }
            }
        }
    }
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "out.size() = %u", out.size());
    if (out.size() != 0) {
        if (connection_options_.srtt_policy_ == SRttPolicy::kSRttPolicyCluster) {
            best = ConnectionSelector::GetBestOutNodesV2(out, max_out_degree_);
        } else if (connection_options_.srtt_policy_ == SRttPolicy::kSRttPolicyOrder) {
            best = ConnectionSelector::GetBestOutNodesV1(out, max_out_degree_);
        } else {
            best = ConnectionSelector::GetBestOutNodesV0(out);
        }
    }
    return best;
}

std::vector<NodeInfoPtr> ConnectionManager::GetWorkingOutNodes() {
    std::vector<NodeInfoPtr> out;
    uint16_t in_num = 0;
    uint16_t out_num = 0;
    {
        std::unique_lock<std::mutex> lock(working_connections_mutex_);
        for (const auto& c : working_connections_) {
            InOutDegree degree = kInvalidDegree;
            if (!GetDegreeByDeliverSession(c.first, degree)) {
                // usually not happen
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                     "I %s working connection nid:%s get degree failed",
                                     HexSubstr(global_host_->GetNid()).c_str(),
                                     HexSubstr(c.first));
            }

            if (degree == kOutDegree) {
                ++out_num;
                out.emplace_back(c.second);
            } else if (degree == kInDegree) {
                ++in_num;
            }
        }
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "I %s working connection total:%u, out:%u, in:%u",
                            HexSubstr(global_host_->GetNid()).c_str(),
                            working_connections_.size(),
                            out_num,
                            in_num);
    }
    return out;
}

// calculate smooth rtt
// DEFAULT_SRTT_FACTOR -> 0.7
float ConnectionManager::GetSRttByRtt(float srtt, float rtt) {
    return ConnectionSelector::GenNewSRtt(srtt, rtt);
}

bool ConnectionManager::IsOutFull() {
    uint32_t cnt = 0;
    {
        std::unique_lock<std::mutex> lock(working_connections_mutex_);
        for (const auto& c : working_connections_) {
            InOutDegree degree = kInvalidDegree;
            if (!GetDegreeByDeliverSession(c.first, degree)) {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "nid:%s get degree failed", HexSubstr(c.first));
                continue;
            }

            if (degree == kOutDegree) {
                ++cnt;
            }
        }
    }

    if (cnt >= max_out_degree_) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "now reach max out degree. %u >= %u",
                            cnt,
                            max_out_degree_);
        return true;
    }
    return false;
}

// not use now
/*
bool ConnectionManager::IsInFull() {
    uint32_t cnt = 0;
    {
        std::unique_lock<std::mutex> lock(working_connections_mutex_);
        for (const auto& c : working_connections_) {
            if (c.second->Degree() == kInDegree) {
                ++cnt;
            }
        }
    }
    if (cnt >= max_in_degree_) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "now reach max in degree. %u > %u",
cnt, max_in_degree_); return true;
    }
    return false;
}
*/

bool ConnectionManager::IsWorkingEmpty() {
    std::unique_lock<std::mutex> lock(working_connections_mutex_);
    return working_connections_.empty();
}

bool ConnectionManager::IsInWorkingConnection(const std::string& nid) {
    std::unique_lock<std::mutex> lock(working_connections_mutex_);
    return working_connections_.find(nid) != working_connections_.end();
}

NodeInfoPtr ConnectionManager::QueryNeighborNode(const std::string& nid) const {
    std::unique_lock<std::mutex> lock(working_connections_mutex_);
    auto ifind = working_connections_.find(nid);
    if (ifind != working_connections_.end()) {
        return ifind->second;
    }
    return nullptr;
}

void ConnectionManager::OnHandshakeNidmismatch(const std::string& nid) {
    std::unique_lock<std::mutex> guard(all_nodes_mutex_);
    auto tmp_ifind = all_nodes_.find(nid);
    if (tmp_ifind == all_nodes_.end()) {
        // do nothing
        return;
    }
    auto node_info = tmp_ifind->second;
    auto old_np_vec = node_info->GetEndpoints();
    std::set<NodeEndPoint> old_np_set{old_np_vec.begin(), old_np_vec.end()};
    if (old_np_set.size() >= 2) {
        for (auto it = old_np_set.begin(); it != old_np_set.end();) {
            if ((*it).ip_.find("127.") == 0) {
                CUBE_LOG_INFO("OnHandshakeNidmismatch remove %s:%u of nid:%s", (*it).ip_, (*it).port_, HexSubstr(nid));
                it = old_np_set.erase(it);
            } else {
                ++it;
            }
        }
    }
    node_info->SetEndpoints({old_np_set.begin(), old_np_set.end()});

    return;
}

bool ConnectionManager::MergeNodeEndpoints(const NodeInfoPtr& node_info_exist, const NodeInfoPtr& node_info_new) {
    std::vector<NodeEndPoint> final_np_vec = node_info_exist->GetEndpoints();
    std::set<NodeEndPoint> final_np_set{final_np_vec.begin(), final_np_vec.end()};
    if (final_np_set.size() >= connection_options_.max_find_node_ip_cnt_) {
        // just ignore
        // CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "ignore merge endpoint of node:%s
        // total_ip_list_size:%zu",
        //                    HexEncode(node_info_exist->Xid()).c_str(), node_info_exist->GetEndpoints().size());
        return true;
    }

    for (const auto& ep_item1 : node_info_new->GetEndpoints()) {
        auto ip = ep_item1.ip_;
        auto port = ep_item1.port_;
        // auto protocol = ep_item1.protocol_;
        // auto address_type = ep_item1.address_type_;
        bool found_flag = false;

        for (const auto& ep_item : final_np_vec) {
            if ((ep_item.ip_ == ip)
                && (ep_item.port_
                    == port) /* && (ep_item.protocol_ == protocol) && (ep_item.address_type_ == address_type) */) {
                found_flag = true;
                break;
            }
        }
        if (!found_flag) {
            final_np_set.insert(ep_item1);
            if (final_np_set.size() >= connection_options_.max_find_node_ip_cnt_) {
                break;
            }
        }
    }

    for (auto it = final_np_set.begin(); it != final_np_set.end();) {
        auto n = *it;
        if (n.ip_ == "0.0.0.0") {
            it = final_np_set.erase(it);
        } else {
            ++it;
        }
    }

    node_info_exist->SetEndpoints({final_np_set.begin(), final_np_set.end()});
    node_info_new->SetEndpoints({final_np_set.begin(), final_np_set.end()});
    // CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "merge endpoint of node:%s total_ip_list_size:%zu",
    //                    HexEncode(node_info_exist->Xid()).c_str(), node_info_exist->GetEndpoints().size());
    return true;
}

bool ConnectionManager::AddWorkingNode(NodeInfoPtr node_info) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "I %s add connection to working_connections_. node nid:%s",
                        HexSubstr(global_host_->GetNid()).c_str(),
                        node_info->GetHexShortNid().c_str());

    InOutDegree node_degree = kInvalidDegree;
    if (!GetDegreeByDeliverSession(node_info->GetNid(), node_degree)) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "nid:%s get degree failed",
                             HexSubstr(node_info->GetNid()));
        return false;
    }

    bool is_seed_flag = false;
    if (connection_options_.prefer_keep_connect_seeds_) {
        is_seed_flag = CheckSeeds(node_info);
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            " prefer_keep_connect_seeds is true, node:%s is_seed_flag:%u",
                            node_info->GetHexShortNid().c_str(),
                            is_seed_flag);
    }
    bool added = false;
    uint16_t in_num = 0;
    uint16_t out_num = 0;
    {
        std::lock_guard<std::mutex> lock(working_connections_mutex_);
        do {
            auto tmp_ifind = working_connections_.find(node_info->GetNid());
            if (tmp_ifind != working_connections_.end()) {
                // already in(usually not happen, except recv multi-ping), merge endpoints
                MergeNodeEndpoints(tmp_ifind->second, node_info);
                return true;
            }
            if (is_seed_flag) {
                // if node is seed, add directlly
                break;
            }

            if (connection_options_.p2p_mesh_type_ != kFullMesh) {
                if (working_connections_.size() >= (max_in_degree_ + max_out_degree_)) {
                    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                        "in+out degree has full %zu. can not add node:%s to working_connctions_",
                                        working_connections_.size(),
                                        node_info->GetHexShortNid().c_str());
                    return false;
                }

                for (auto& w : working_connections_) {
                    InOutDegree degree = kInvalidDegree;
                    if (!GetDegreeByDeliverSession(w.first, degree)) {
                        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                             "nid:%s get degree failed",
                                             HexSubstr(w.first));
                        continue;
                    }

                    if (degree == kOutDegree) {
                        ++out_num;
                    } else if (degree == kInDegree) {
                        ++in_num;
                    }
                }

                if (node_degree == kOutDegree) {
                    if (out_num >= max_out_degree_) {
                        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                            "out degree has full %u. can not add node:%s to working_connctions_",
                                            max_out_degree_,
                                            node_info->GetHexShortNid().c_str());
                        return false;
                    }
                } else if (node_degree == kInDegree) {
                    if (in_num >= max_in_degree_) {
                        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                            "in degree has full %u. can not add node:%s to working_connctions_",
                                            max_in_degree_,
                                            node_info->GetHexShortNid().c_str());
                        return false;
                    }
                } else {
                    CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                         "invalid degree type of node:%s",
                                         node_info->GetHexShortNid().c_str());
                    return false;
                }
            }  // end if (connection_options_.p2p_mesh_type_ != kFullMesh) {

        } while (0);
        // add working
        working_connections_[node_info->GetNid()] = node_info;
        node_info->ping_cnt_.store(0);
        added = true;
        // dump
        std::string dump_str;
        for (const auto& w : working_connections_) {
            dump_str += HexSubstr(w.first);
            dump_str += ",";
        }
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "+cur working connections:%s", dump_str.c_str());
    }  // end lock

    {
        if (added) {
            std::lock_guard<std::mutex> lock(waiting_connect_nodes_mutex_);
            waiting_connect_nodes_.erase(node_info->GetNid());
            CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "while add to working list, erase from waiting_connect_nodes_. nid:%s",
                                 node_info->GetHexShortNid().c_str());
        }
    }

    add_node_callback_(node_info);
    if (mem_stat_) {
        mem_stat_->AddNeighbor(node_info->GetNid());
    }
    PushWorkingMetrics();

    return true;
}

void ConnectionManager::PushWorkingMetrics() {
    uint32_t neighbor_size = 0;
    uint16_t in_num = 0;
    uint16_t out_num = 0;
    {
        std::lock_guard<std::mutex> lock(working_connections_mutex_);
        neighbor_size = working_connections_.size();
        for (auto& w : working_connections_) {
            InOutDegree degree = kInvalidDegree;
            if (!GetDegreeByDeliverSession(w.first, degree)) {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "nid:%s get degree failed", HexSubstr(w.first));
                continue;
            }

            if (degree == kOutDegree) {
                ++out_num;
            } else if (degree == kInDegree) {
                ++in_num;
            }
        }
    }  // end lock

    {
        auto label = std::make_pair("kadkey_prefix", HexEncode(host_node_info_->GetKadKeyPrefix()));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_NODE_CONNECTION_NUM, neighbor_size, label);  // connection count
        CETINA_HISTOGRAM_OBSERVE(K_CUBENET_CONNECTION_DEGREE,
                                 neighbor_size,
                                 1,
                                 1,
                                 K_MAX_CONNECTION_DEGREE);  // connect degree histogram

        std::map<std::string, std::string> in_labels;
        in_labels.insert({"kadkey_prefix", HexEncode(host_node_info_->GetKadKeyPrefix())});
        in_labels.insert({"inout", "in"});
        CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_NODE_CONNECTION_INOUT_DEGREE_NUM, in_num, in_labels);  // in connection count

        std::map<std::string, std::string> out_labels;
        out_labels.insert({"kadkey_prefix", HexEncode(host_node_info_->GetKadKeyPrefix())});
        out_labels.insert({"inout", "out"});
        CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_NODE_CONNECTION_INOUT_DEGREE_NUM, out_num, out_labels);  // out connection count
    }
}

std::vector<std::string> ConnectionManager::GetFailedPingNodes() {
    std::lock_guard<std::mutex> lk(waiting_up_and_down_nodes_mutex_);
    return failed_ping_nodes_;
}

void ConnectionManager::AddFailedPingNode(const std::string& nid) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "add failed ping node %s", HexSubstr(nid).c_str());
    std::lock_guard<std::mutex> lk(waiting_up_and_down_nodes_mutex_);
    auto it = std::find(failed_ping_nodes_.begin(), failed_ping_nodes_.end(), nid);
    if (it == failed_ping_nodes_.end()) {
        failed_ping_nodes_.emplace_back(nid);
    }
}

void ConnectionManager::DelFailedPingNode(const std::string& nid) {
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "del failed ping node %s", HexSubstr(nid).c_str());
    std::lock_guard<std::mutex> lk(waiting_up_and_down_nodes_mutex_);
    auto it = std::find(failed_ping_nodes_.begin(), failed_ping_nodes_.end(), nid);
    if (it != failed_ping_nodes_.end()) {
        failed_ping_nodes_.erase(it);
    }
}

void ConnectionManager::ClearFailedPingNode() {
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "clear failed ping node list");
    std::lock_guard<std::mutex> lk(waiting_up_and_down_nodes_mutex_);
    failed_ping_nodes_.clear();
}

void ConnectionManager::AddConnectedNode(NodeInfoPtr node_info) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "add connection to all_nodes_. node nid:%s",
                        node_info->GetHexShortNid().c_str());
    {
        std::lock_guard<std::mutex> lock(all_node_info_mutex_);
        auto ifind = all_nodes_.find(node_info->GetNid());
        if (ifind != all_nodes_.end()) {
            MergeNodeEndpoints(ifind->second, node_info);
        } else {
            all_nodes_[node_info->GetNid()] = node_info;
        }
    }
}

NodeInfoPtr ConnectionManager::GetNodeInfoByNid(const std::string& nid) const {
    std::unique_lock<std::mutex> lock(all_nodes_mutex_);
    auto it = all_nodes_.find(nid);
    if (it != all_nodes_.end()) {
        return it->second;
    } else {
        return nullptr;
    }
}

bool ConnectionManager::DisconnectNode(const NodeInfoPtr& node_info, const std::set<NetworkPriority>& priority_list) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "DisconnectNode nid:%s priority_list_size:%zu",
                        HexEncode(node_info->GetNid()).c_str(),
                        priority_list.size());

    auto nid = node_info->GetNid();
    // auto node_info = GetNodeInfoByNid(nid);
    auto deliver = transport_->GetDeliver(nid);
    if (!deliver) {
        // not found deliver, ignore, just return ture
        return true;
    }

    deliver->RemoveSession(priority_list, true);

    if (node_info != nullptr) {
        if (mem_stat_) {
            mem_stat_->RemoveNeighbor(node_info->GetNid());
        }
        remove_node_callback_(node_info);
    }

    {
        std::lock_guard<std::mutex> lock(working_connections_mutex_);
        auto it = working_connections_.find(nid);
        if (it != working_connections_.end()) {
            working_connections_.erase(it);
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "remove nid:%s from working_connections_ ok",
                                HexSubstr(nid).c_str());
        }
    }
    PushWorkingMetrics();
    DelFailedPingNode(nid);

    return true;
}

bool ConnectionManager::GetDegreeByDeliverSession(const std::string& nid, InOutDegree& degree_type) {
    auto deliver = transport_->GetDeliver(nid);
    if (!deliver) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "GetDeliver failed. dest_node:%s",
                            HexSubstr(nid).c_str());
        return false;
    }

    // get kLevel0 default
    auto session = deliver->GetSession();
    if (!session) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "GetSession failed. dest_node:%s",
                            HexSubstr(nid).c_str());
        return false;
    }

    degree_type = session->Degree();
    return true;
}

std::vector<NodeEndPoint> ConnectionManager::GetNodeEndPoints() const {
    return host_node_info_->GetNodeEndPoints();
}

void ConnectionManager::Join() {
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                         "ttt --- node %s start do Join. joined_ %u ----->>>",
                         HexSubstr(host_node_info_->Xid()).c_str(),
                         joined_);
    do {
        if (nullptr == transport_) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "transport_ is nullptr. do not join");
            return;
        }
        if (joined_.load()) {
            break;
        }
        std::vector<NodeInfoPtr> boot_node_info;
        {  // check invalid node
            CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "boot_seeds_ size:%zu", boot_seeds_.size());
            std::unique_lock<std::mutex> lock(boot_seeds_mutex_);
            for (const auto& bs : boot_seeds_) {
                if (boot_node_info.size() >= BOOT_MAX_NODES) {
                    break;
                }

                if (bs.nid_.size() != NID_SIZE) {
                    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                        "boot seed nid size %u not match %u",
                                        bs.nid_.size(),
                                        NID_SIZE);
                    continue;
                }
                auto node_info = std::make_shared<NodeInfo>();
                auto kad_key = std::make_shared<KadKey>();
                kad_key->xprefix_ = host_node_info_->KadKey()->xprefix_;
                std::copy(bs.nid_.begin(), bs.nid_.end(), kad_key->nid_.nid_);
                node_info->SetXid(kad_key->Get());
                if (node_info->Xid() == host_node_info_->Xid()) {
                    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                        "xid match. it`s myself. globl_host xid:%s",
                                        HexEncode(host_node_info_->Xid()).c_str());
                    continue;
                }
                if (bs.endpoints_.empty()) {
                    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "boot seed endpoints is empty");
                    continue;
                }
                node_info->SetEndpoints(bs.endpoints_);
                node_info->SetPubkey(bs.pubkey_);

                boot_node_info.push_back(node_info);
            }
        }
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "boot_node_info size %zu", boot_node_info.size());
        for (const auto& node_info : boot_node_info) {
            if (CheckBlacklists(node_info)) {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "found nid:%s in blacklists, stop bootstrap to this node",
                                    HexEncode(node_info->GetNid()));
                continue;
            }

            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "Bootstrap to %s",
                                node_info->ToPrintString().c_str());
            // try to async connect
            auto deliver = transport_->GetDeliver(node_info->GetNid());
            if (nullptr == deliver) {
                deliver = Transport::CreateDeliverInstance(transport_);
                deliver->Connect(node_info);
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "wait deliver connect. nid:%s",
                                    node_info->GetHexShortNid().c_str());
                continue;
            }

            auto session = deliver->GetSession();
            if (nullptr == session) {
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "deliver has no session");
                continue;
            }
            SendBootstrapJoinMessage(session, node_info);
        }

    } while (0);

    bootstrap_timer_->ExpiresAfter(bootstrap_interval_);
    bootstrap_timer_->AsyncWait(std::bind(&ConnectionManager::Join, shared_from_base<ConnectionManager>()));
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                         "node %s finish do Join -----<<<",
                         HexSubstr(global_host_->GetNid()).c_str());
}

void ConnectionManager::HandleBootstrapJoinRequest(const std::shared_ptr<DeliverSession>& session,
                                                   const std::shared_ptr<types::TransportMessage>& message) {
    CUBE_LOG_INFO("handle boostrap join request");
    if (message->msg_type != MessageType::kBootstrapJoinReq) {
        CUBE_LOG_WARN("HandleBootstrapJoinRequest failed of invalid msg type %u", message->msg_type);
        return;
    }
    if (message->kadkey_prefix.Acquire<std::string>() != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_WARN("HandleBootstrapJoinRequest failed, kadkey_prefix:%s not match host kadkey_prefix:%s",
                      HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                      HexEncode(host_node_info_->GetKadKeyPrefix()).c_str());
        return;
    }

    types::BootstrapRequestMessage boot_req;

    auto error = ssz::SSZObjectView<types::BootstrapRequestMessage>(
                     ssz::Buffer{const_cast<uint8_t*>(
                                     reinterpret_cast<const uint8_t*>(message->msg.Acquire<std::string>().data())),
                                 message->msg.Acquire<std::string>().size()})
                     .Unpack(boot_req, session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("HandleBootstrapJoinRequest failed, BootstrapRequestMessage ParseFromString failed");
        return;
    }

    auto& node = boot_req.node;
    auto node_info = std::make_shared<NodeInfo>();
    auto degree = session->Degree();
    node_info->SetXid(node.xid.Acquire<std::string>());
    node_info->SetVersion(node.version.Acquire<std::string>());
    node_info->SetNodeConnectionState(NodeConnectionState::Connected);

    // Extract pubkey for dual-confirmation mechanism
    // Only extract pubkey if sender supports spec_version >= 1
    uint32_t sender_spec_version = session->GetLowerSpecversion();
    if (sender_spec_version >= 1 && node.pubkey.Size() > 0) {
        auto pubkey = node.pubkey.Acquire<std::string>();
        if (!pubkey.empty()) {
            node_info->SetPubkey(pubkey);
            CUBE_LOG_DEBUG("HandleBootstrapJoinRequest: received pubkey from node:%s",
                          HexSubstr(node_info->Xid()).c_str());
        }
    }

    UpdateNodeEndpoint(node_info, node, session);

    if (CheckBlacklists(node_info)) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "found nid:%s in blacklists, HandleBootstrapJoinRequest failed and ignore",
                            HexEncode(node_info->GetNid()));
        return;
    }

    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                         "HandleBootstrapJoinRequest host:%s from:%s degree:%u",
                         HexSubstr(host_node_info_->Xid()).c_str(),
                         HexSubstr(node_info->Xid()).c_str(),
                         degree);

    // recv bootstrap join req, so session must be connected already
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "HandleBootstrapJoinRequest will AddConnectedNode %s of neighbor_table:%s",
                        node_info->ToPrintString().c_str(),
                        HexSubstr(host_node_info_->Xid()).c_str());
    joined_.store(true);

    // send host node info back to new asker
    types::BootstrapResponseMessage boot_res;
    auto boot_res_node = boot_res.node.get();
    boot_res_node->xid = host_node_info_->Xid();
    boot_res_node->version = GetCubeVersionFull();

    // Include pubkey for dual-confirmation mechanism
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_);
    if (transport_impl) {
        auto keypair = transport_impl->GetKeypair();
        if (keypair.type_ != mycrypto::KeyType::UNKNOWN) {
            bytes pubkey_bytes;
            if (keypair.GetPublicKey(pubkey_bytes).ok() && !pubkey_bytes.empty()) {
                boot_res_node->pubkey = pubkey_bytes;
            }
        }
    }

    for (const auto& item : GetNodeEndPoints()) {
        types::NodeEndPoint ep;
        ep.ip = item.ip_;
        ep.port = item.port_;
        ep.protocol = item.protocol_;
        ep.address_type = item.address_type_;
        auto ep_ptr = std::make_shared<types::NodeEndPoint>(std::move(ep));
        boot_res_node->endpoints.PushBack(ep_ptr);
    }

    size_t pack_size =
        ssz::SSZObjectView<types::BootstrapResponseMessage>::PackedSize(boot_res, session->GetLowerSpecversion());
    std::vector<uint8_t> boot_res_buf(pack_size);
    ssz::SSZObjectView<types::BootstrapResponseMessage> view{ssz::Buffer{boot_res_buf.data(), boot_res_buf.size()}};
    auto err = view.Pack(boot_res, session->GetLowerSpecversion());
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_WARN("BootstrapResponseMessage SerializeToString failed");
        return;
    }
    std::string msg(boot_res_buf.begin(), boot_res_buf.end());

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kBootstrapJoinRes;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->dest_node = node_info->Xid();

    auto connection_manager_wrapper_ptr =
        std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
    if (connection_manager_wrapper_ptr != nullptr) {
        bool status = connection_manager_wrapper_ptr->SendTransportMessage(session, transport_msg);
        CUBE_LOG_INFO("SendBootstrapJoinResponseMessage status:%u to node:%s",
                      status,
                      HexSubstr(node.xid.Acquire<std::string>()).c_str());
        // add to all_connections_
        AddConnectedNode(node_info);
        {
            std::unique_lock<std::mutex> lock(black_list_nodes_map_mutex_);
            auto ifind = black_list_nodes_map_.find(node_info->GetNid());
            if (ifind != black_list_nodes_map_.end()) {
                black_list_nodes_map_.erase(ifind);
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "remove from black_list_nodes_map nid:%s, map size:%zu",
                                    HexEncode(node_info->GetNid()),
                                    black_list_nodes_map_.size());
                {
                    // metrics
                    auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
                    CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_BLACK_LIST_NODES_NUM,
                                                black_list_nodes_map_.size(),
                                                label);
                }
            }
        }
    } else {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
    }
}

void ConnectionManager::HandleBootstrapJoinResponse(const std::shared_ptr<DeliverSession>& session,
                                                    const std::shared_ptr<types::TransportMessage>& message) {
    CUBE_LOG_INFO("recv bootstrap rsp");
    if (message->msg_type != MessageType::kBootstrapJoinRes) {
        CUBE_LOG_WARN("HandleBootstrapJoinResponse failed of invalid msg type %u", message->msg_type);
        return;
    }
    if (message->kadkey_prefix != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_WARN("HandleBootstrapJoinResponse failed, kadkey_prefix:%s not match host kadkey_prefix:%s",
                      HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                      HexEncode(host_node_info_->GetKadKeyPrefix()).c_str());
        return;
    }

    types::BootstrapResponseMessage boot_res;
    auto error = ssz::SSZObjectView<types::BootstrapResponseMessage>(
                     ssz::Buffer{const_cast<uint8_t*>(
                                     reinterpret_cast<const uint8_t*>(message->msg.Acquire<std::string>().data())),
                                 message->msg.Acquire<std::string>().size()})
                     .Unpack(boot_res, session->GetLowerSpecversion());

    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("HandleBootstrapJoinResponse failed, BootstrapResponseMessage ParseFromString failed");
        return;
    }

    auto node = boot_res.node;
    auto node_info = std::make_shared<NodeInfo>();
    auto degree = session->Degree();
    node_info->SetVersion(node->version.Acquire<std::string>());
    node_info->SetXid(node->xid.Acquire<std::string>());
    node_info->SetNodeConnectionState(NodeConnectionState::Connected);

    // Extract pubkey for dual-confirmation mechanism
    if (node->pubkey.Size() > 0) {
        auto pubkey = node->pubkey.Acquire<std::string>();
        if (!pubkey.empty()) {
            node_info->SetPubkey(pubkey);
            CUBE_LOG_DEBUG("HandleBootstrapJoinResponse: received pubkey from node:%s",
                          HexSubstr(node_info->Xid()).c_str());
        }
    }

    auto c = session->GetChannel();
    UpdateNodeEndpoint(node_info, *node, session);

    if (CheckBlacklists(node_info)) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "found nid:%s in blacklists, HandleBootstrapJoinRequest failed and ignore",
                            HexEncode(node_info->GetNid()));
        return;
    }

    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                         "HandleBootstrapJoinResponse host:%s from:%s degree:%u",
                         HexSubstr(host_node_info_->Xid()).c_str(),
                         HexSubstr(node_info->Xid()).c_str(),
                         degree);
    joined_.store(true);
    // add to all_connections
    AddConnectedNode(node_info);
    {
        SendFindNodeMessage(node_info);
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandleBootstrapJoinResponse Bootstrap non-success of neighbor_table:%s, bootstrap not "
                            "ok "
                            "from %s, because table full, next find nodes",
                            HexSubstr(host_node_info_->Xid()).c_str(),
                            node_info->ToPrintString().c_str());
    }
}

bool ConnectionManager::SendBootstrapJoinMessage(std::shared_ptr<DeliverSession> session,
                                                 const NodeInfoPtr& node_info) {
    if (joined_.load()) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "abort sendbootstrapjoinmessage, already joined :%s",
                            HexSubstr(host_node_info_->Xid()).c_str());
        return false;
    }

    types::BootstrapRequestMessage boot_req;
    types::NodeDetail nd;
    nd.xid = host_node_info_->Xid();
    nd.version = GetCubeVersionFull();

    // Include pubkey for dual-confirmation mechanism
    // Only include pubkey if target node supports spec_version >= 1
    uint32_t target_spec_version = session->GetLowerSpecversion();
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_);
    if (target_spec_version >= 1 && transport_impl) {
        auto keypair = transport_impl->GetKeypair();
        if (keypair.type_ != mycrypto::KeyType::UNKNOWN) {
            bytes pubkey_bytes;
            if (keypair.GetPublicKey(pubkey_bytes).ok() && !pubkey_bytes.empty()) {
                nd.pubkey = pubkey_bytes;
            }
        }
    }

    ssz::List<std::shared_ptr<types::NodeEndPoint>> boot_req_node_endpoint;

    for (const auto& item : GetNodeEndPoints()) {
        std::shared_ptr<types::NodeEndPoint> ep = std::make_shared<types::NodeEndPoint>();
        ep->ip = item.ip_;
        ep->port = item.port_;
        // attention: do not use protocol from transport_impl, because it maybe different from node_info
        ep->protocol = item.protocol_;
        // ep->protocol = node_info->GetEndpoints()[0].protocol_;
        ep->address_type = item.address_type_;
        auto ept = std::make_shared<types::NodeEndPoint>(std::move(*(ep.get())));
        boot_req_node_endpoint.PushBack(ept);
    }
    nd.endpoints = boot_req_node_endpoint;
    boot_req.node = std::move(nd);
    size_t pack_size =
        ssz::SSZObjectView<types::BootstrapRequestMessage>::PackedSize(boot_req, session->GetLowerSpecversion());
    std::vector<uint8_t> buf(pack_size);
    ssz::SSZObjectView<types::BootstrapRequestMessage> view{ssz::Buffer{buf.data(), buf.size()}};
    auto error = view.Pack(boot_req, session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("BootstrapRequestMessage SerializeToString failed");
        return false;
    }

    std::string msg(buf.begin(), buf.end());

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kBootstrapJoinReq;
    transport_msg->msg = msg;
    transport_msg->msg_id = TransportMsgIdIns.Id();
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->dest_node = node_info->Xid();

    bool status = false;
    auto connection_manager_wrapper_ptr =
        std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
    if (connection_manager_wrapper_ptr != nullptr) {
        status = connection_manager_wrapper_ptr->SendTransportMessage(session, transport_msg);
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "SendBootstrapJoinMessage status:%u to %s",
                            status,
                            node_info->ToPrintString().c_str());
    } else {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
    }
    return status;
}

void ConnectionManager::FindNode() {
    uint32_t all_nodes_size = 0;
    {
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        all_nodes_size = all_nodes_.size();
    }

    do {
        static uint64_t counter = 0;
        uint32_t node_size = 0;
        // to get all nodes in network as soon as possiable
        if (counter <= 200) {
            if (static_cast<uint32_t>(counter % 5) == 0) {
                node_size = std::max(static_cast<uint32_t>(all_nodes_size * 1.2), FIND_NODES_STEP_SIZE);
            } else {
                node_size = FIND_NODES_STEP_SIZE;
            }
        } else {
            if (static_cast<uint32_t>(counter % 200) == 0) {
                node_size = std::max(static_cast<uint32_t>(all_nodes_size * 1.2), FIND_NODES_STEP_SIZE);
            } else {
                node_size = FIND_NODES_STEP_SIZE;
            }
        }

        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "ttt --- findnode target_size:%u", node_size);
        auto node_info = PickRandomConnectedNode();
        if (nullptr != node_info) {
            SendFindNodeMessage(node_info, node_size);
        }
        // for better performance
        ++counter;
    } while (0);

    find_node_timer_->ExpiresAfter(find_node_interval_);
    find_node_timer_->AsyncWait(std::bind(&ConnectionManager::FindNode, shared_from_base<ConnectionManager>()));
}

bool ConnectionManager::SendFindNodeMessage(const NodeInfoPtr& node_info) {
    return SendFindNodeMessage(node_info, FIND_NODES_STEP_SIZE);
}

bool ConnectionManager::SendFindNodeMessage(const NodeInfoPtr& node_info, uint32_t node_size) {
    if (routing_options_.find_node_policy_ == kFindNodeClose) {
        /*
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                             "stop findnode forever, findnode_policy:close");
        // do not find ndoe
        return false;
        */

        // attention, for kFindNodeClose, set ndoe_size = 0, meaning: not find new node, only update
        // ip/port of exist nodes; and still send findnode request
        node_size = 0;
    }

    uint32_t all_nodes_size = 0;
    uint32_t app_nodes_map_size = 0;
    {
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        all_nodes_size = all_nodes_.size();
    }
    {
        std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
        app_nodes_map_size = app_nodes_map_.size();
    }
    if (routing_options_.find_node_policy_ == kFindNodeLimitSize) {
        if (all_nodes_size >= (app_nodes_map_size + routing_options_.findnode_limit_size_)) {
            /*
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "stop findnode temporarily, findnode_policy:limitsize, all_nodes_size:%u >=
            (app_nodes_map_size:%u + findnode_limit_size:%u)", all_nodes_size, app_nodes_map_size,
            routing_options_.findnode_limit_size_); return false;
            */

            // attention, for kFindNodeLimitSize and all_nodes_size >= (app_nodes_map_size +
            // routing_options_.findnode_limit_size_, set ndoe_size = 0, meaning: not find new node,
            // only update ip/port of exist nodes;
            // and still send find node requests
            node_size = 0;
        }
    }

    CUBE_LOG_DEBUG("send find node msg %s -> %s",
                   HexSubstr(host_node_info_->GetNid()).c_str(),
                   node_info->GetHexShortNid().c_str());

    auto connection_manager_wrapper_ptr =
        std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
    if (connection_manager_wrapper_ptr == nullptr) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
        return false;
    }

    types::FindNodeRequestMessage find_node_req;
    find_node_req.node_size = node_size;

    std::function<void()> init_bloom_filter = [this]() -> void {
        // add bloom filter
        BloomParameters parameters;
        // How many elements roughly do we expect to insert?
        parameters.projected_element_count_ = NEIGHBOR_TABLE_BLOOM_FILTER_ELEMENT_NUM;
        // Maximum tolerable false positive probability? (0,1)
        // count: 50, error:0.01, functions:6.64, size:50Byte
        parameters.false_positive_probability_ = NEIGHBOR_TABLE_BLOOM_FILTER_FALSE_POSITIVE_RATE;
        if (parameters.projected_element_count_ >= 100) {
            // count:100, error:0.2, functions:2.3, size: 40Byte
            parameters.false_positive_probability_ = 0.1;
        }
        // Simple randomizer (optional)
        parameters.random_seed_ = RandomUint64();
        if (!parameters) {
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "invalid set of bloom filter parameters, SendFindNodeMessage failed");
            return;
        }
        parameters.compute_optimal_parameters();

        // Instantiate Bloom Filter
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "SendFindNodeMessage call once find_nodes_bloom_filter");
        find_nodes_bloom_filter_.reset(new BloomFilter(parameters));
    };
    // for better performance, using call_once to create BloomFilter, because BloomFilter contains
    // large bit array
    static std::once_flag once;
    std::call_once(once, init_bloom_filter);
    {
        // lock find_nodes_bloom_filter is necessary
        std::unique_lock<std::mutex> lock(find_nodes_bloom_filter_mutex_);
        if (nullptr == find_nodes_bloom_filter_) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "findnodes failed, invalid find_nodes_bloom_filter");
            init_bloom_filter();
            if (nullptr == find_nodes_bloom_filter_) {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                     "re-do init_bloom_filter. findnodes failed, invalid find_nodes_bloom_filter");
                return false;
            }
        }
        // using old bloom_filter, but clear first
        find_nodes_bloom_filter_->clear();
        // Insert into Bloom Filter
        // filter all wait_ping nodes and connected nodes in bloom filter
        // find_nodes_bloom_filter_->insert(host_node_info_->KadKey()->Get());
        {
            std::unique_lock<std::mutex> lock(all_nodes_mutex_);
            for (const auto& item : all_nodes_) {
                auto kad_key = std::make_shared<KadKey>();
                kad_key->xprefix_ = host_node_info_->KadKey()->xprefix_;
                std::copy(item.first.begin(), item.first.end(), kad_key->nid_.nid_);
                find_nodes_bloom_filter_->insert(kad_key->Get());
            }
            CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "bloom filter add node size:%lu",
                                 find_nodes_bloom_filter_->element_count());
        }
        auto mut_bloomfilter = find_node_req.bloom_filter.get();
        find_nodes_bloom_filter_->PackToProtoBloomFilter(mut_bloomfilter);
    }  // end lock find_noddes_bloom_filter

    uint32_t spec_version = connection_manager_wrapper_ptr->GetLowerSpecversionFromNodeInfo(node_info);
    size_t pack_size = ssz::SSZObjectView<types::FindNodeRequestMessage>::PackedSize(find_node_req, spec_version);

    std::string msg(pack_size, '\0');
    ssz::SSZObjectView<types::FindNodeRequestMessage> view{
        ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};
    auto err = view.Pack(find_node_req, spec_version);
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_WARN("SendFindNodeMessage SerializeToString failed");
        return false;
    }

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kFindNodeReq;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->dest_node = node_info->Xid();

    bool status = false;
    if (connection_manager_wrapper_ptr != nullptr) {
        status = connection_manager_wrapper_ptr->SendTransportMessage(transport_msg, node_info);
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "SendFindNodeMessage status:%u dest_node:%s",
                             status,
                             HexSubstr(node_info->Xid()).c_str());
    } else {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
    }
    return status;
}

void ConnectionManager::HandleFindNodeRequest(const std::shared_ptr<DeliverSession>& session,
                                              const std::shared_ptr<types::TransportMessage>& message) {
    if (message->msg_type != MessageType::kFindNodeReq) {
        CUBE_LOG_WARN("HandleFindNodeRequest failed of invalid msg type %u", message->msg_type);
        return;
    }
    if (message->kadkey_prefix.Acquire<std::string>() != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_WARN("HandleFindNodeRequest failed, kadkey_prefix:%s not match host kadkey_prefix:%s",
                      HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                      HexEncode(host_node_info_->GetKadKeyPrefix()).c_str());
        return;
    }

    types::FindNodeRequestMessage find_req;
    auto error = ssz::SSZObjectView<types::FindNodeRequestMessage>(
                     ssz::Buffer{const_cast<uint8_t*>(
                                     reinterpret_cast<const uint8_t*>(message->msg.Acquire<std::string>().data())),
                                 message->msg.Acquire<std::string>().size()})
                     .Unpack(find_req, session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("HandleFindNodeRequest failed, FindNodeRequestMessage ParseFromString failed");
        return;
    }

    // Instantiate Bloom Filter
    auto filter = std::make_shared<BloomFilter>();
    filter->UnpackFromProtoBloomFilter(*find_req.bloom_filter);

    CUBE_LOG_DEBUG("FindNodeResponse bloom filter already has %u nodes", filter->element_count());

    auto node_size = find_req.node_size;
    // attention: if node_size == 0, only return pick_nodes_for_update_endpoint
    // filter nodes in bloom filter
    auto pick_nodes = PickRandomNodes(node_size, filter);
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "FindNodeResponse pick %u random nodes after filter by bloom filter",
                        pick_nodes.size());
    auto pick_nodes_for_update_endpoint =
        PickRandomNodesInBloomFilter(routing_options_.update_endpoint_node_size_, filter);
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "FindNodeResponse pick %zu random nodes in filter by bloom filter",
                        pick_nodes_for_update_endpoint.size());

    for (const auto& item : pick_nodes_for_update_endpoint) {
        auto ifind = std::find_if(pick_nodes.begin(), pick_nodes.end(), [item](const NodeInfoPtr& ptr) {
            return ptr && (ptr->GetNid() == item->GetNid());
        });
        if (ifind != pick_nodes.end()) {
            continue;
        }
        pick_nodes.push_back(item);
    }
    if (pick_nodes.empty()) {
        return;
    }

    // send host node info back to new asker
    types::FindNodeResponseMessage find_res;

    for (const auto& item : pick_nodes) {
        types::NodeDetail find_res_node;
        find_res_node.xid = item->Xid();
        if (item->GetEndpoints().size() == 0) {
            // maybe just connected, endpoints not updated yet
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "FindNodeResponse ignore pick node:%s, empty endpoints",
                                HexSubstr(item->Xid()));
            continue;
        }

        // Include pubkey for dual-confirmation mechanism
        auto pubkey = item->GetPubkey();
        if (!pubkey.empty()) {
            find_res_node.pubkey = pubkey;
        }

        for (const auto& np : item->GetEndpoints()) {
            types::NodeEndPoint ep;
            ep.ip = np.ip_;
            ep.port = np.port_;
            ep.protocol = np.protocol_;
            ep.address_type = np.address_type_;
            find_res_node.endpoints.PushBack(std::make_shared<types::NodeEndPoint>(std::move(ep)));
        }
        find_res.nodes.PushBack(std::make_shared<types::NodeDetail>(std::move(find_res_node)));
    }

    size_t pack_size =
        ssz::SSZObjectView<types::FindNodeResponseMessage>::PackedSize(find_res, session->GetLowerSpecversion());
    std::vector<uint8_t> find_res_buf(pack_size);
    ssz::SSZObjectView<types::FindNodeResponseMessage> view{ssz::Buffer{find_res_buf.data(), find_res_buf.size()}};
    auto err = view.Pack(find_res, session->GetLowerSpecversion());
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_WARN("FindNodeResponseMessage SerializeToString failed");
        return;
    }
    std::string msg(find_res_buf.begin(), find_res_buf.end());

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kFindNodeRes;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    // set req src_node as res-dest node
    transport_msg->dest_node = message->src_node.Acquire<std::string>();

    auto connection_manager_wrapper_ptr =
        std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
    if (connection_manager_wrapper_ptr != nullptr) {
        bool status = connection_manager_wrapper_ptr->SendTransportMessage(session, transport_msg);
        CUBE_LOG_INFO("SendFindNodeResponseMessage status:%u to node:%s",
                      status,
                      HexSubstr(message->src_node.Acquire<std::string>()).c_str());
    } else {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
    }
}

void ConnectionManager::HandleFindNodeResponse(const std::shared_ptr<DeliverSession>& session,
                                               const std::shared_ptr<types::TransportMessage>& message) {
    if (message->msg_type != MessageType::kFindNodeRes) {
        CUBE_LOG_WARN("HandleFindNodeResponse failed of invalid msg type %u", message->msg_type);
        return;
    }
    if (message->kadkey_prefix != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_WARN("HandleFindNodeResponse failed, kadkey_prefix:%s not match host kadkey_prefix:%s",
                      HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                      HexEncode(host_node_info_->GetKadKeyPrefix()).c_str());
        return;
    }

    types::FindNodeResponseMessage find_res;
    auto error = ssz::SSZObjectView<types::FindNodeResponseMessage>(
                     ssz::Buffer{const_cast<uint8_t*>(
                                     reinterpret_cast<const uint8_t*>(message->msg.Acquire<std::string>().data())),
                                 message->msg.Acquire<std::string>().size()})
                     .Unpack(find_res, session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("HandleFindNodeResponse failed, FindNodeResponseMessage ParseFromString failed");
        return;
    }

    CUBE_LOG_DEBUG("HandleFindNodeResponse ok, get %u nodes back", find_res.nodes.Size());

    /*
    uint32_t all_nodes_size = 0;
    uint32_t app_nodes_map_size = 0;
    {
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        all_nodes_size = all_nodes_.size();

    }
    {
        std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
        app_nodes_map_size = app_nodes_map_.size();
    }
    */

    auto now = std::chrono::steady_clock::now();
    std::chrono::milliseconds expire_time{std::chrono::milliseconds(connection_options_.black_list_expire_time_)};
    std::vector<NodeDetail> tmp;
    for (size_t i = 0; i < find_res.nodes.Size(); ++i) {
        /*
        if (routing_options_.find_node_policy_ == kFindNodeLimitSize) {
            if ((all_nodes_size + tmp.size()) >= (app_nodes_map_size + routing_options_.findnode_limit_size_)) {
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                     "HandleFindNodeResponse ignore some findnodes temporarily,
        findnode_policy:limitsize, "
                                     "(all_nodes_size:%u + now_add_size:%u) >= (app_nodes_map_size:%u +
        findnode_limit_size:%u)", all_nodes_size, (uint32_t)tmp.size(), app_nodes_map_size,
        routing_options_.findnode_limit_size_); break;
            }
        }
        */

        auto node = find_res.nodes[i];
        NodeDetail node_detail;
        auto kad_key_ptr = std::make_shared<KadKey>();
        if (!kad_key_ptr->FromString(node->xid.Acquire<std::string>())) {
            continue;
        }
        node_detail.nid_ = kad_key_ptr->GetNid();

        {
            std::unique_lock<std::mutex> lock(black_list_nodes_map_mutex_);
            auto ifind = black_list_nodes_map_.find(kad_key_ptr->GetNid());
            if (ifind != black_list_nodes_map_.end()) {
                auto diff_active = std::chrono::duration_cast<std::chrono::milliseconds>(now - ifind->second.add_time_);
                if (diff_active < expire_time) {
                    continue;
                } else {
                    black_list_nodes_map_.erase(ifind);
                    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                        "remove from black_list_nodes_map nid:%s, map size:%zu",
                                        HexEncode(kad_key_ptr->GetNid()),
                                        black_list_nodes_map_.size());
                }
            }
            {
                // metrics
                auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
                CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_BLACK_LIST_NODES_NUM, black_list_nodes_map_.size(), label);
            }
        }

        for (size_t j = 0; j < node->endpoints.Size(); ++j) {
            auto& np = node->endpoints[j];
            NodeEndPoint endpoint{np->ip.Acquire<std::string>(), (uint16_t)np->port, np->protocol, np->address_type};
            node_detail.endpoints_.push_back(endpoint);
        }

        // Extract pubkey for dual-confirmation mechanism
        if (node->pubkey.Size() > 0) {
            node_detail.pubkey_ = node->pubkey.Acquire<std::string>();
        }

        if (node_detail.endpoints_.size() > 0) {
            tmp.emplace_back(node_detail);
        }

    }  // end for (size_t i = 0; i < find_res.nodes.Size(); ++i) {

    AddNodes(tmp, true);
}

NodeInfoPtr ConnectionManager::PickRandomConnectedNode() {
    auto all_connections = transport_->GetAllDelivers();
    if (all_connections.empty()) {
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "pick no random node");
        return nullptr;
    }
    uint16_t cnt = 20;
    while (cnt-- > 0) {
        auto it = all_connections.begin();
        auto random_index = RandomUint32() % all_connections.size();
        std::advance(it, random_index);
        std::string nid = it->first;
        {
            std::unique_lock<std::mutex> lock(all_nodes_mutex_);
            auto it = all_nodes_.find(nid);
            if (it != all_nodes_.end()) {
                return it->second;
            } else {
                CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "pick no random node");
                if (all_nodes_.size() == 0) {
                    break;
                } else {
                    continue;
                }
            }
        }
    }
    return nullptr;
}

std::vector<NodeInfoPtr> ConnectionManager::PickRandomNodes(uint32_t node_size) {
    std::vector<NodeInfoPtr> pick_nodes;
    do {
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        if (all_nodes_.empty()) {
            return pick_nodes;
        }
        if (node_size == 0) {
            return pick_nodes;
        }

        if (node_size >= all_nodes_.size()) {
            for (const auto& item : all_nodes_) {
                pick_nodes.push_back(item.second);
            }
            return pick_nodes;
        }

        auto begin = all_nodes_.begin();
        auto it = all_nodes_.begin();

        std::set<uint32_t> pick_index_set;
        while (true) {
            auto random_index = RandomUint32() % all_nodes_.size();
            auto old_size = pick_index_set.size();
            pick_index_set.insert(random_index);
            auto new_size = pick_index_set.size();

            if (new_size == old_size) {
                // reduplicative nodes in set
                continue;
            }
            it = begin;
            std::advance(it, random_index);
            pick_nodes.push_back(it->second);
            if (pick_nodes.size() >= node_size) {
                break;
            }
            if (new_size >= all_nodes_.size()) {
                break;
            }
        }  // end while (true)
    } while (0);

    auto now = std::chrono::steady_clock::now();
    std::chrono::milliseconds expire_time{std::chrono::milliseconds(connection_options_.black_list_expire_time_)};
    for (auto it = pick_nodes.begin(); it != pick_nodes.end();) {
        auto node_info = *it;
        std::unique_lock<std::mutex> lock(black_list_nodes_map_mutex_);
        auto ifind = black_list_nodes_map_.find(node_info->GetNid());
        if (ifind != black_list_nodes_map_.end()) {
            auto diff_active = std::chrono::duration_cast<std::chrono::milliseconds>(now - ifind->second.add_time_);
            if (diff_active > expire_time) {
                ++it;
                black_list_nodes_map_.erase(ifind);
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "remove from black_list_nodes_map nid:%s, map size:%zu",
                                    HexEncode(node_info->GetNid()),
                                    black_list_nodes_map_.size());
            } else {
                it = pick_nodes.erase(it);
            }
        } else {
            ++it;
        }

        {
            // metrics
            auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_BLACK_LIST_NODES_NUM, black_list_nodes_map_.size(), label);
        }
    }

    return pick_nodes;
}

std::vector<NodeInfoPtr> ConnectionManager::PickRandomNodesInBloomFilter(uint32_t update_endpoint_node_size,
                                                                         const std::shared_ptr<BloomFilter>& filter) {
    std::vector<NodeInfoPtr> pick_nodes;
    if (update_endpoint_node_size == 0) {
        return pick_nodes;
    }

    uint32_t all_nodes_size = 0;
    do {
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        all_nodes_size = all_nodes_.size();
        if (all_nodes_.empty()) {
            return pick_nodes;
        }
        if (update_endpoint_node_size >= all_nodes_.size()) {
            CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "bloomfilter contain elements size:%lu",
                                 filter->element_count());
            for (const auto& item : all_nodes_) {
                if (filter->contains(item.second->Xid())) {
                    pick_nodes.push_back(item.second);
                }
            }
            break;
        }
        auto begin = all_nodes_.begin();
        auto it = all_nodes_.begin();

        std::set<uint32_t> pick_index_set;
        while (true) {
            auto random_index = RandomUint32() % all_nodes_.size();
            auto old_size = pick_index_set.size();
            pick_index_set.insert(random_index);
            auto new_size = pick_index_set.size();

            if (new_size == old_size) {
                // reduplicative nodes in set
                continue;
            }
            it = begin;
            std::advance(it, random_index);
            CUBE_LOG_DEBUG("bloomfilter contain elements size:%lu", filter->element_count());
            if (filter->contains(it->second->Xid())) {
                pick_nodes.push_back(it->second);
            }
            if (pick_nodes.size() >= update_endpoint_node_size) {
                break;
            }
            if (new_size >= all_nodes_.size()) {
                break;
            }
        }  // end while (true)
    } while (0);

    /*
    static uint32_t bloom_filter_possible_size =
        static_cast<uint32_t>(NEIGHBOR_TABLE_BLOOM_FILTER_ELEMENT_NUM *
                              (1 - NEIGHBOR_TABLE_BLOOM_FILTER_FALSE_POSITIVE_RATE));
    if (filter->element_count() > bloom_filter_possible_size && pick_nodes.empty()) {
    */
    if (pick_nodes.empty()) {
        // if pick_nodes empty after filter, then still get random 1/20 ndoes
        auto nsize = std::max(static_cast<uint32_t>(20), static_cast<uint32_t>(all_nodes_size / 20));
        return PickRandomNodes(nsize);
    }

    auto now = std::chrono::steady_clock::now();
    std::chrono::milliseconds expire_time{std::chrono::milliseconds(connection_options_.black_list_expire_time_)};
    for (auto it = pick_nodes.begin(); it != pick_nodes.end();) {
        auto node_info = *it;
        std::unique_lock<std::mutex> lock(black_list_nodes_map_mutex_);
        auto ifind = black_list_nodes_map_.find(node_info->GetNid());
        if (ifind != black_list_nodes_map_.end()) {
            auto diff_active = std::chrono::duration_cast<std::chrono::milliseconds>(now - ifind->second.add_time_);
            if (diff_active > expire_time) {
                ++it;
            } else {
                it = pick_nodes.erase(it);
            }
        } else {
            ++it;
        }

        {
            // metrics
            auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_BLACK_LIST_NODES_NUM, black_list_nodes_map_.size(), label);
        }
    }

    return pick_nodes;
}

std::vector<NodeInfoPtr> ConnectionManager::PickRandomNodes(uint32_t node_size,
                                                            const std::shared_ptr<BloomFilter>& filter) {
    std::vector<NodeInfoPtr> pick_nodes;
    if (node_size == 0) {
        return pick_nodes;
    }

    uint32_t all_nodes_size = 0;
    do {
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        all_nodes_size = all_nodes_.size();
        if (all_nodes_.empty()) {
            return pick_nodes;
        }
        if (node_size >= all_nodes_.size()) {
            CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "bloomfilter contain elements size:%lu",
                                 filter->element_count());
            for (const auto& item : all_nodes_) {
                if (!filter->contains(item.second->Xid())) {
                    pick_nodes.push_back(item.second);
                }
            }
            break;
        }
        auto begin = all_nodes_.begin();
        auto it = all_nodes_.begin();

        std::set<uint32_t> pick_index_set;
        while (true) {
            auto random_index = RandomUint32() % all_nodes_.size();
            auto old_size = pick_index_set.size();
            pick_index_set.insert(random_index);
            auto new_size = pick_index_set.size();

            if (new_size == old_size) {
                // reduplicative nodes in set
                continue;
            }
            it = begin;
            std::advance(it, random_index);
            CUBE_LOG_DEBUG("bloomfilter contain elements size:%lu", filter->element_count());
            if (!filter->contains(it->second->Xid())) {
                pick_nodes.push_back(it->second);
            }
            if (pick_nodes.size() >= node_size) {
                break;
            }
            if (new_size >= all_nodes_.size()) {
                break;
            }
        }  // end while (true)
    } while (0);

    /*
    static uint32_t bloom_filter_possible_size =
        static_cast<uint32_t>(NEIGHBOR_TABLE_BLOOM_FILTER_ELEMENT_NUM *
                              (1 - NEIGHBOR_TABLE_BLOOM_FILTER_FALSE_POSITIVE_RATE));
    if (filter->element_count() > bloom_filter_possible_size && pick_nodes.empty()) {
    */
    if (pick_nodes.empty()) {
        // if pick_nodes empty after filter, then still get random 1/20 ndoes
        auto nsize = std::max(static_cast<uint32_t>(20), static_cast<uint32_t>(all_nodes_size / 20));
        return PickRandomNodes(nsize);
    }

    auto now = std::chrono::steady_clock::now();
    std::chrono::milliseconds expire_time{std::chrono::milliseconds(connection_options_.black_list_expire_time_)};
    for (auto it = pick_nodes.begin(); it != pick_nodes.end();) {
        auto node_info = *it;
        std::unique_lock<std::mutex> lock(black_list_nodes_map_mutex_);
        auto ifind = black_list_nodes_map_.find(node_info->GetNid());
        if (ifind != black_list_nodes_map_.end()) {
            auto diff_active = std::chrono::duration_cast<std::chrono::milliseconds>(now - ifind->second.add_time_);
            if (diff_active > expire_time) {
                ++it;
            } else {
                it = pick_nodes.erase(it);
            }
        } else {
            ++it;
        }

        {
            // metrics
            auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_BLACK_LIST_NODES_NUM, black_list_nodes_map_.size(), label);
        }
    }

    return pick_nodes;
}

void ConnectionManager::UpAndDown() {
    try {
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "ttt --- UpAndDown ---. mesh type %u",
                             connection_options_.p2p_mesh_type_);
        do {
            if (connection_options_.p2p_mesh_type_ != kFullMesh) {
                if (IsOutFull() && connection_options_.srtt_policy_ == SRttPolicy::kSRttPolicyClose) {
                    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "Stop UpAndDown, beyond max_out_degree");
                    break;
                }
            }
            std::vector<std::string> all_ping_nodes;
            std::vector<std::string> all_remove_working;
            {
                std::unique_lock<std::mutex> lock(waiting_up_and_down_nodes_mutex_);
                for (const auto& n : waiting_up_nodes_) {
                    all_ping_nodes.emplace_back(n);
                }
                all_remove_working = waiting_down_nodes_;
                waiting_up_nodes_.clear();
                waiting_down_nodes_.clear();
            }
            if (!all_ping_nodes.empty()) {
                PingNode(all_ping_nodes);
            }
            if (!all_remove_working.empty()) {
                // note: avoid remove all node from working !!!
                RemoveFromWorking(all_remove_working);
            }
            // update srtt in route table
            if ((connection_options_.p2p_mesh_type_ != kFullMesh)
                && (connection_options_.srtt_policy_ != kSRttPolicyClose)) {
                if (all_ping_nodes.empty() && all_remove_working.empty()) {
                    std::vector<NodeInfoPtr> nodes;
                    {
                        std::lock_guard<std::mutex> lk(working_connections_mutex_);
                        for (const auto& c : working_connections_) {
                            if (c.second->sync_srtt_) {
                                nodes.emplace_back(c.second);
                            }
                            c.second->sync_srtt_ = false;
                        }
                    }
                    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                        "will notify cubemliatable node new srtt. node size:%u",
                                        nodes.size());
                    update_srtt_callback_(nodes);
                }
            }
        } while (0);

    } catch (const std::exception& e) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "timer failed, UpAndDown catch exception:%s", e.what());
    }

    up_and_down_timer_->ExpiresAfter(pingnode_interval_);
    up_and_down_timer_->AsyncWait(std::bind(&ConnectionManager::UpAndDown, shared_from_base<ConnectionManager>()));
}

void ConnectionManager::PingNode(const std::vector<std::string>& ping_nodes) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "ping node size: %u", ping_nodes.size());
    do {
        if (connection_options_.p2p_mesh_type_ != kFullMesh) {
            if (IsOutFull() && connection_options_.srtt_policy_ == SRttPolicy::kSRttPolicyClose) {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "Stop UpAndDown, beyond max_out_degree");
                break;
            }
        }
        std::vector<NodeInfoPtr> all_ping_nodes;
        for (const auto& n : ping_nodes) {
            auto node_info = GetNodeInfoByNid(n);
            if (!node_info) {
                continue;
            }
            if (!IsInWorkingConnection(n)) {
                all_ping_nodes.emplace_back(node_info);
            }
        }
        types::PingNodeMessage ping_req;
        auto ping_req_node = ping_req.node.get();
        ping_req_node->xid = host_node_info_->Xid();
        ping_req_node->version = GetCubeVersionFull();

        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        ping_req.timestamp = timestamp;

        // Get keypair for signing endpoints and include pubkey
        auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_);
        mycrypto::Keypair keypair;
        if (transport_impl) {
            keypair = transport_impl->GetKeypair();
        }

        // Get connection_manager_wrapper for spec_version lookup
        auto connection_manager_wrapper_ptr =
            std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());

        // Check if any target node supports spec_version >= 1 (dual-confirmation)
        bool need_signature = false;
        if (connection_manager_wrapper_ptr) {
            for (const auto& node_info : all_ping_nodes) {
                uint32_t spec_version = connection_manager_wrapper_ptr->GetLowerSpecversionFromNodeInfo(node_info);
                if (spec_version >= 1) {
                    need_signature = true;
                    break;
                }
            }
        }

        // Include public key in ping message (dual-confirmation mechanism)
        // Only include if at least one target node supports spec_version >= 1
        if (need_signature && transport_impl && keypair.type_ != mycrypto::KeyType::UNKNOWN) {
            bytes pubkey_bytes;
            if (keypair.GetPublicKey(pubkey_bytes).ok() && !pubkey_bytes.empty()) {
                ping_req_node->pubkey = pubkey_bytes;
            }
        }

        for (const auto& item : GetNodeEndPoints()) {
            types::NodeEndPoint ep;
            ep.ip = item.ip_;
            ep.port = item.port_;
            ep.protocol = item.protocol_;
            ep.address_type = item.address_type_;

            // Sign the endpoint for dual-confirmation mechanism
            // Only sign if at least one target node supports spec_version >= 1
            if (need_signature && transport_impl && keypair.type_ != mycrypto::KeyType::UNKNOWN) {
                bytes signature;
                if (SignEndpoint(keypair, item.ip_, item.port_, item.protocol_, item.address_type_, timestamp, signature)) {
                    ep.signature = signature;
                    CUBE_LOG_DEBUG("PingNode: successfully signed endpoint, ip=%s, port=%u, sig_len=%zu",
                                   item.ip_.c_str(), item.port_, signature.size());
                } else {
                    CUBE_LOG_WARN("PingNode: failed to sign endpoint, ip=%s, port=%u, keypair_type=%d",
                                  item.ip_.c_str(), item.port_, static_cast<int>(keypair.type_));
                }
            } else {
                CUBE_LOG_DEBUG("PingNode: skipping endpoint signature, need_signature=%d, keypair_type=%d",
                              need_signature, static_cast<int>(keypair.type_));
            }

            ping_req_node->endpoints.PushBack(std::make_shared<types::NodeEndPoint>(std::move(ep)));
        }

        auto transport_msg = std::make_shared<types::TransportMessage>();
        transport_msg->msg_type = MessageType::kPingNode;
        transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
        transport_msg->src_node = host_node_info_->Xid();

        for (const auto& node_info : all_ping_nodes) {
            auto ping_cnt = node_info->ping_cnt_.load();
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "will try to PingNode:%s, ping_cnt:%u",
                                HexSubstr(node_info->Xid()).c_str(),
                                ping_cnt);
            if (ping_cnt >= routing_options_.pingnode_wait_max_cnt_) {
                // when ping routing_options_.pingnode_begin_wait_ times, then will wait
                // routing_options_.pingnode_wait_max_cnt_
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "ignore PingNode:%s, ping_cnt:%u >= pingnode_wait_max_cnt:%u, will set ping_cnt:0",
                                    node_info->GetHexShortNid().c_str(),
                                    ping_cnt,
                                    routing_options_.pingnode_wait_max_cnt_);
                node_info->ping_cnt_.store(0);
            } else if (ping_cnt >= routing_options_.pingnode_begin_wait_) {
                // why not remove from wait_ping_nodes_map_? because find_nodes will get back
                // continuous
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "ignore PingNode:%s, ping_cnt:%u >= pingnode_begin_wait_:%u, will set ping_cnt++",
                                    node_info->GetHexShortNid().c_str(),
                                    ping_cnt,
                                    routing_options_.pingnode_begin_wait_);
                node_info->ping_cnt_.store(ping_cnt + 1);
                continue;
            }

            // try to async connect
            auto deliver = transport_->GetDeliver(node_info->GetNid());
            if (nullptr == deliver) {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "deliver not exist. node:%s",
                                    node_info->GetHexShortNid().c_str());
                node_info->ping_cnt_.store(ping_cnt + 1);
                continue;
            }
            auto session = deliver->GetSession();
            if (!session) {
                // wait timer to connect first. should not come here
                node_info->ping_cnt_.store(ping_cnt + 1);
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                     "stop PingNode:%s, session invalid, need connect first",
                                     node_info->GetHexShortNid().c_str());
                continue;
            }
            if (session->Degree() == kInDegree) {
                // wait remote to sendping
                node_info->ping_cnt_.store(ping_cnt + 1);
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "stop PingNode:%s, session in_degree",
                                    node_info->GetHexShortNid().c_str());
                continue;
            }

            size_t pack_size =
                ssz::SSZObjectView<types::PingNodeMessage>::PackedSize(ping_req, session->GetLowerSpecversion());
            std::vector<uint8_t> buf(pack_size);
            ssz::SSZObjectView<types::PingNodeMessage> view{ssz::Buffer{buf.data(), buf.size()}};
            view.Pack(ping_req, session->GetLowerSpecversion());
            std::string msg(buf.begin(), buf.end());
            transport_msg->msg = msg;

            // this is kOutdegree or kInDegree but time expired, send ping
            transport_msg->dest_node = node_info->Xid();
            CUBE_LOG_INFO("try to PingNode:%s", HexSubstr(node_info->Xid()).c_str());
            auto connection_manager_wrapper_ptr =
                std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
            if (connection_manager_wrapper_ptr != nullptr) {
                bool status = connection_manager_wrapper_ptr->SendTransportMessage(session, transport_msg);
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "SendPingNodeMessage status:%u dest_node:%s",
                                    status,
                                    HexSubstr(node_info->Xid()).c_str());
            } else {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
            }

            node_info->ping_cnt_.store(ping_cnt + 1);
        }  // end for (const auto& ...)
    } while (0);
}

void ConnectionManager::NeighborCheck() {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "neighborcheck timer");

    std::vector<NodeInfoPtr> neighbor_check_nodes;

    do {
        {
            std::lock_guard<std::mutex> lock(working_connections_mutex_);
            if (working_connections_.size() == 0) {
                CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                                     "neighborcheck ignore, empty working_connections");
                break;
            }
            for (const auto& item : working_connections_) {
                neighbor_check_nodes.push_back(item.second);
            }
        }
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "neighborcheck begin, neighbor_check_nodes size:%zu",
                            neighbor_check_nodes.size());

        types::NeighborCheckReqMessage neighbor_check_req;
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        neighbor_check_req.timestamp = timestamp;

        auto transport_msg = std::make_shared<types::TransportMessage>();
        transport_msg->msg_type = MessageType::kNeighborCheckReq;
        transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
        transport_msg->src_node = host_node_info_->Xid();

        for (const auto& node_info : neighbor_check_nodes) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "will try to NeighborCheck:%s",
                                HexSubstr(node_info->Xid()).c_str());
            auto deliver = transport_->GetDeliver(node_info->GetNid());
            if (!deliver) {
                // usually not happen
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "NeighborCheck:%s failed, deliver invalid",
                                    HexSubstr(node_info->Xid()).c_str());
                continue;
            }
            auto session = deliver->GetSession();
            if (!session) {
                // usually not happen
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "NeighborCheck:%s failed, session invalid",
                                    HexSubstr(node_info->Xid()).c_str());
                continue;
            }

            size_t pack_size =
                ssz::SSZObjectView<types::NeighborCheckReqMessage>::PackedSize(neighbor_check_req,
                                                                               session->GetLowerSpecversion());
            std::vector<uint8_t> buf(pack_size);
            ssz::SSZObjectView<types::NeighborCheckReqMessage> view{ssz::Buffer{buf.data(), buf.size()}};
            view.Pack(neighbor_check_req, session->GetLowerSpecversion());
            std::string msg(buf.begin(), buf.end());
            transport_msg->msg = msg;
            // set msg_id 0 will use new msg_id
            transport_msg->msg_id = 0;

            transport_msg->dest_node = node_info->Xid();
            auto connection_manager_wrapper_ptr =
                std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
            if (connection_manager_wrapper_ptr != nullptr) {
                bool status = connection_manager_wrapper_ptr->SendTransportMessage(session, transport_msg);
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "send NeighborCheckReq status:%u dest_node:%s",
                                    status,
                                    HexSubstr(node_info->Xid()).c_str());
            } else {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
            }

        }  // end for (const auto& ...)
    } while (0);

    neighbor_check_timer_->ExpiresAfter(neighbor_check_interval_);
    neighbor_check_timer_->AsyncWait(
        std::bind(&ConnectionManager::NeighborCheck, shared_from_base<ConnectionManager>()));
}

void ConnectionManager::RemoveFromWorking(const std::vector<std::string>& all_remove_working) {
    if (!connection_options_.enable_dropnode) {
        // reset session to notify node to removenode
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "remove from working . node size:%zu",
                            all_remove_working.size());
        std::map<std::string, NodeInfoPtr> tmp;
        for (const auto& n : all_remove_working) {
            DelFailedPingNode(n);
            auto node_info = GetNodeInfoByNid(n);
            if (node_info != nullptr) {
                tmp[n] = node_info;
            }
        }
        for (auto& n : tmp) {
            // notify remote to remove node anyway
            std::set<NetworkPriority> priority_list{NetworkPriority::kLEVEL0};
            DisconnectNode(n.second, priority_list);
        }

        // dump working_connections
        std::string dump_str;
        for (const auto& w : working_connections_) {
            dump_str += HexSubstr(w.first);
            dump_str += ",";
        }
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "-cur working connections:%s", dump_str.c_str());
    } else {
        // without sessiondown, using dropnode message to notify node to removenode
        RemoveFromWorkingWithoutSessionDown(all_remove_working);
    }
}

void ConnectionManager::RemoveFromWorkingWithoutSessionDown(const std::vector<std::string>& all_remove_working) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "remove from working . node size:%zu",
                        all_remove_working.size());
    std::map<std::string, NodeInfoPtr> tmp;
    for (const auto& n : all_remove_working) {
        DelFailedPingNode(n);
        auto node_info = GetNodeInfoByNid(n);
        if (node_info != nullptr) {
            tmp[n] = node_info;
        }
    }

    types::DropNodeMessage dropnode_req;
    auto dropnode_req_node = dropnode_req.node.get();
    dropnode_req_node->xid = host_node_info_->Xid();
    dropnode_req_node->version = GetCubeVersionFull();
    for (const auto& item : GetNodeEndPoints()) {
        types::NodeEndPoint ep;
        ep.ip = item.ip_;
        ep.port = item.port_;
        ep.protocol = item.protocol_;
        ep.address_type = item.address_type_;
        dropnode_req_node->endpoints.PushBack(std::make_shared<types::NodeEndPoint>(std::move(ep)));
    }

    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    dropnode_req.timestamp = timestamp;
    size_t pack_size = ssz::SSZObjectView<types::DropNodeMessage>::PackedSize(dropnode_req, 0);
    std::vector<uint8_t> buf(pack_size);
    ssz::SSZObjectView<types::DropNodeMessage> view{ssz::Buffer{buf.data(), buf.size()}};
    view.Pack(dropnode_req, 0);
    std::string msg(buf.begin(), buf.end());

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kDropNode;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();

    for (auto& n : tmp) {
        // send dropnode message
        auto& node_info = n.second;

        auto deliver = transport_->GetDeliver(node_info->GetNid());
        if (nullptr == deliver) {
            continue;
        }

        auto session = deliver->GetSession();
        if (!session) {
            continue;
        }

        transport_msg->dest_node = node_info->Xid();
        CUBE_LOG_INFO_TABLE(HexSubstr(node_info->Xid()), "try to DropNode:%s", HexSubstr(node_info->Xid()).c_str());

        auto connection_manager_wrapper_ptr =
            std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
        if (connection_manager_wrapper_ptr != nullptr) {
            bool status = connection_manager_wrapper_ptr->SendTransportMessage(session, transport_msg);
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "send dropnode message status:%u dest_node:%s",
                                status,
                                HexSubstr(node_info->Xid()).c_str());
        } else {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "connection_manager_wrapper_ptr is nullptr, DropNode failed");
        }
    }

    {
        std::lock_guard<std::mutex> lock(working_connections_mutex_);
        for (auto& n : tmp) {
            working_connections_.erase(n.first);
            if (mem_stat_) {
                mem_stat_->RemoveNeighbor(n.second->GetNid());
            }
            remove_node_callback_(n.second);
        }
    }
    PushWorkingMetrics();

    // dump working_connections
    std::string dump_str;
    for (const auto& w : working_connections_) {
        dump_str += HexSubstr(w.first);
        dump_str += ",";
    }
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "-cur working connections:%s", dump_str.c_str());
}

void ConnectionManager::OnAddNodeAfterConnected(uint32_t lower_spec_version,
                                                const std::string& nid,
                                                const std::string& pubkey) {
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_onaddnodeafterconnected_return")) {
        std::cerr << "UT mode: return from  OnAddNodeAfterConnected for " << __func__ << std::endl;
        return;
    }
#endif

    if (GetNodeInfoByNid(nid)) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "already found nid:%s in all_nodes, OnAddNodeAfterConnected ignore",
                            HexEncode(nid).c_str());
        return;
    }

    auto node_info = std::make_shared<NodeInfo>();
    auto kad_key = std::make_shared<KadKey>();
    kad_key->xprefix_ = host_node_info_->KadKey()->xprefix_;
    std::copy(nid.begin(), nid.end(), kad_key->nid_.nid_);
    node_info->SetXid(kad_key->Get());
    node_info->SetPubkey(pubkey);

    node_info->SetNodeConnectionState(NodeConnectionState::Connected);
    node_info->lower_specversion_ = lower_spec_version;
    // node_info->SetVersion(node->version.Acquire<std::string>());

    // for now, endpoints is empty of this node
    // node_info->SetEndpoints(n.endpoints_);
    // UpdateNodeEndpoint(node_info, *node, session);

    if (CheckBlacklists(node_info)) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "found nid:%s in blacklists, OnAddNodeAfterConnected failed",
                            HexEncode(node_info->GetNid()).c_str());
        return;
    }

    if (!VerifyNetworkAccess(node_info)) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "verify network access failed of nid:%s, OnAddNodeAfterConnected failed",
                            HexEncode(node_info->GetNid()).c_str());
        return;
    }

    AddConnectedNode(node_info);
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "OnAddNodeAfterConnected ok of nid:%s",
                        HexEncode(node_info->GetNid()).c_str());
    return;
}

void ConnectionManager::HandlePingNode(const std::shared_ptr<DeliverSession>& session,
                                       const std::shared_ptr<types::TransportMessage>& message) {
    CUBE_LOG_INFO("handle ping req");
    if (message->msg_type != MessageType::kPingNode) {
        CUBE_LOG_ERROR("HandlePingNode failed of invalid msg type %u", message->msg_type);
        return;
    }
    if (message->kadkey_prefix.Acquire<std::string>() != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_ERROR("HandlePingNode failed, kadkey_prefix:%s not match host kadkey_prefix:%s",
                       HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                       HexEncode(host_node_info_->GetKadKeyPrefix()).c_str());
        return;
    }
    types::PingNodeMessage ping_req;
    auto error =
        ssz::SSZObjectView<types::PingNodeMessage>(ssz::Buffer{const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(
                                                                   message->msg.Acquire<std::string>().data())),
                                                               message->msg.Acquire<std::string>().size()})
            .Unpack(ping_req, session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("HandlePingNode failed, PingNodeMessage ParseFromString failed");
        return;
    }

    auto node = ping_req.node;
    auto node_info = GetNodeInfoByNid(GetNidFromXid(node->xid.Acquire<std::string>()));
    if (nullptr == node_info) {
        node_info = std::make_shared<NodeInfo>();
    }
    auto degree = session->Degree();
    node_info->SetXid(node->xid.Acquire<std::string>());
    node_info->SetVersion(node->version.Acquire<std::string>());
    node_info->SetNodeConnectionState(NodeConnectionState::Connected);
    node_info->lower_specversion_ = session->GetLowerSpecversion();

    // Extract and store pubkey from ping message (dual-confirmation mechanism)
    if (node->pubkey.Size() > 0) {
        auto pubkey = node->pubkey.Acquire<std::string>();
        if (!pubkey.empty()) {
            node_info->SetPubkey(pubkey);
            CUBE_LOG_DEBUG("HandlePingNode: received pubkey from node:%s",
                          HexSubstr(node_info->Xid()).c_str());
        }
    }

    UpdateNodeEndpoint(node_info, *node, session);
    CUBE_LOG_INFO("HandlePingNode host:%s from:%s degree:%u",
                  HexSubstr(host_node_info_->Xid()).c_str(),
                  HexSubstr(node_info->Xid()).c_str(),
                  degree);

    if (CheckBlacklists(node_info)) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "found nid:%s in blacklists, HandlePingNode failed",
                            HexEncode(node_info->GetNid()));
        return;
    }

    if (!VerifyNetworkAccess(node_info)) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "verify network access failed of nid:%s, HandlePingNode failed",
                            HexEncode(node_info->GetNid()));
        return;
    }

    AddConnectedNode(node_info);
    {
        std::unique_lock<std::mutex> lock(black_list_nodes_map_mutex_);
        auto ifind = black_list_nodes_map_.find(node_info->GetNid());
        if (ifind != black_list_nodes_map_.end()) {
            black_list_nodes_map_.erase(ifind);
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "remove from black_list_nodes_map nid:%s, map size:%zu",
                                HexEncode(node_info->GetNid()),
                                black_list_nodes_map_.size());
        }
        {
            // metrics
            auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_BLACK_LIST_NODES_NUM, black_list_nodes_map_.size(), label);
        }
    }

    // recv ping req, so session must be connected already
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "HandlePingNode will AddNode %s of neighbor_table:%s",
                        HexSubstr(node_info->Xid()).c_str(),
                        HexSubstr(host_node_info_->Xid()).c_str());

    DelFailedPingNode(node_info->GetNid());
    PingAcceptType accept = PingAcceptType::None;
    if (!AddWorkingNode(node_info)) {
        // maybe map is full, send pong back with 'not accept'
        CUBE_LOG_WARN("add node to working_connections failed. nid:%s", node_info->GetHexShortNid().c_str());
        accept = PingAcceptType::Deny;
    } else {
        accept = PingAcceptType::Accept;
    }

    // send host node info back to new asker
    types::PongNodeMessage pong_res;
    pong_res.accept = accept;
    auto pong_res_node = pong_res.node.get();
    pong_res_node->xid = host_node_info_->Xid();
    pong_res_node->version = GetCubeVersionFull();

    // Get keypair for signing endpoints and include pubkey
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_);
    mycrypto::Keypair keypair;
    if (transport_impl) {
        keypair = transport_impl->GetKeypair();
    }

    // Only include pubkey and sign endpoints if sender supports spec_version >= 1
    uint32_t sender_spec_version = session->GetLowerSpecversion();
    if (sender_spec_version >= 1 && transport_impl && keypair.type_ != mycrypto::KeyType::UNKNOWN) {
        // Include public key in pong response (dual-confirmation mechanism)
        bytes pubkey_bytes;
        if (keypair.GetPublicKey(pubkey_bytes).ok() && !pubkey_bytes.empty()) {
            pong_res_node->pubkey = pubkey_bytes;
        }
    }

    // Get timestamp from ping request for signature verification
    uint64_t ping_timestamp = ping_req.timestamp;
    pong_res.timestamp = ping_timestamp;

    for (const auto& item : GetNodeEndPoints()) {
        types::NodeEndPoint ep;
        // will not use this ip:port, because this ip maybe local_ip or 0.0.0.0, port maybe
        // local_port
        ep.ip = item.ip_;
        ep.port = item.port_;
        ep.protocol = item.protocol_;
        ep.address_type = item.address_type_;

        // Sign the endpoint for dual-confirmation mechanism
        // Only sign if sender supports spec_version >= 1
        if (sender_spec_version >= 1 && transport_impl && keypair.type_ != mycrypto::KeyType::UNKNOWN) {
            bytes signature;
            if (SignEndpoint(keypair, item.ip_, item.port_, item.protocol_, item.address_type_, ping_timestamp, signature)) {
                ep.signature = signature;
                CUBE_LOG_DEBUG("HandlePingNode: successfully signed endpoint for pong, ip=%s, port=%u, sig_len=%zu",
                               item.ip_.c_str(), item.port_, signature.size());
            } else {
                CUBE_LOG_WARN("HandlePingNode: failed to sign endpoint for pong, ip=%s, port=%u, keypair_type=%d",
                              item.ip_.c_str(), item.port_, static_cast<int>(keypair.type_));
            }
        } else {
            CUBE_LOG_DEBUG("HandlePingNode: skipping endpoint signature for pong, sender_spec_version=%u, keypair_type=%d",
                          sender_spec_version, static_cast<int>(keypair.type_));
        }

        pong_res_node->endpoints.PushBack(std::make_shared<types::NodeEndPoint>(std::move(ep)));
    }

    size_t pack_size = ssz::SSZObjectView<types::PongNodeMessage>::PackedSize(pong_res, session->GetLowerSpecversion());
    std::vector<uint8_t> pong_res_buf(pack_size);
    ssz::SSZObjectView<types::PongNodeMessage> view{ssz::Buffer{pong_res_buf.data(), pong_res_buf.size()}};
    auto err = view.Pack(pong_res, session->GetLowerSpecversion());
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("PongNodeMessage SerializeToString failed");
        return;
    }
    std::string msg(pong_res_buf.begin(), pong_res_buf.end());

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kPongNode;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->dest_node = node_info->Xid();

    auto connection_manager_wrapper_ptr =
        std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
    if (connection_manager_wrapper_ptr != nullptr) {
        bool status = connection_manager_wrapper_ptr->SendTransportMessage(session, transport_msg);
        CUBE_LOG_INFO("SendPongNodeMessage status:%u to node:%s",
                      status,
                      HexSubstr(node->xid.Acquire<std::string>()).c_str());
    } else {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
    }
}

void ConnectionManager::HandlePongNode(const std::shared_ptr<DeliverSession>& session,
                                       const std::shared_ptr<types::TransportMessage>& message) {
    CUBE_LOG_INFO("handle pong message, session_id:%s node_id:%s",
                  session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                  session->GetNodeId().c_str());
    if (message->msg_type != MessageType::kPongNode) {
        CUBE_LOG_WARN("HandlePongNode failed of invalid msg type %u", message->msg_type);
        return;
    }
    if (message->kadkey_prefix != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_WARN("HandlePongNode failed, kadkey_prefix:%s not match host kadkey_prefix:%s",
                      HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                      HexEncode(host_node_info_->GetKadKeyPrefix()).c_str());
        return;
    }
    types::PongNodeMessage pong_res;

    auto error =
        ssz::SSZObjectView<types::PongNodeMessage>(ssz::Buffer{const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(
                                                                   message->msg.Acquire<std::string>().data())),
                                                               message->msg.Acquire<std::string>().size()})
            .Unpack(pong_res, session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("HandlePongNode failed, PongNodeMessage ParseFromString failed");
        return;
    }

    auto node = pong_res.node;
    auto node_info = GetNodeInfoByNid(GetNidFromXid(node->xid.Acquire<std::string>()));
    if (nullptr == node_info) {
        CUBE_LOG_WARN("while handle pong msg. node_info not found. nid %s",
                      GetNidFromXid(node->xid.Acquire<std::string>()).c_str());
        return;
    }
    if (pong_res.accept == PingAcceptType::Deny) {
        CUBE_LOG_WARN("HandlePongNode failed. peer in degree is full");
        // AddFailedPingNode(GetNidFromXid(node->xid.Acquire<std::string>()));
        return;
    } else if (pong_res.accept == PingAcceptType::None) {
        CUBE_LOG_WARN("Compatibility: The peer is old ver < v4.0. So accept it.");
    }
    DelFailedPingNode(GetNidFromXid(node->xid.Acquire<std::string>()));
    auto degree = session->Degree();
    node_info->SetVersion(node->version.Acquire<std::string>());
    node_info->SetNodeConnectionState(NodeConnectionState::Connected);
    node_info->lower_specversion_ = session->GetLowerSpecversion();

    // Extract and store pubkey from pong message (dual-confirmation mechanism)
    // Only extract pubkey if sender supports spec_version >= 1
    uint32_t sender_spec_version = session->GetLowerSpecversion();
    if (sender_spec_version >= 1 && node->pubkey.Size() > 0) {
        auto pubkey = node->pubkey.Acquire<std::string>();
        if (!pubkey.empty()) {
            node_info->SetPubkey(pubkey);
            CUBE_LOG_DEBUG("HandlePongNode: received pubkey from node:%s",
                          HexSubstr(node_info->Xid()).c_str());
        }
    }

    // Verify endpoint signatures (dual-confirmation mechanism)
    // Only verify if sender supports spec_version >= 1
    uint64_t pong_timestamp = pong_res.timestamp;
    std::string peer_pubkey = node_info->GetPubkey();
    bool sig_verify_enabled = sender_spec_version >= 1 && !peer_pubkey.empty() && pong_timestamp > 0;
    uint32_t sig_verified_count = 0;
    uint32_t sig_failed_count = 0;
    uint32_t sig_skipped_count = 0;

    CUBE_LOG_DEBUG("HandlePongNode: endpoint signature verification status, enabled=%d, sender_spec_version=%u, pubkey_len=%zu, timestamp=%llu, node=%s",
                   sig_verify_enabled, sender_spec_version, peer_pubkey.size(), pong_timestamp, HexSubstr(node_info->Xid()).c_str());

    if (sig_verify_enabled) {
        for (size_t i = 0; i < node->endpoints.Size(); ++i) {
            auto& ep = node->endpoints[i];
            if (ep->signature.Size() > 0) {
                auto ep_sig = ep->signature.Acquire();
                // Verify endpoint signature
                bytes signature(ep_sig.begin(), ep_sig.end());
                if (!VerifyEndpointSignature(peer_pubkey,
                                            ep->ip.Acquire<std::string>(),
                                            ep->port,
                                            ep->protocol,
                                            ep->address_type,
                                            pong_timestamp,
                                            signature)) {
                    CUBE_LOG_WARN("HandlePongNode: endpoint signature verification FAILED! ip=%s port=%u protocol=%u, node=%s, pubkey_len=%zu, sig_len=%zu",
                                  ep->ip.Acquire<std::string>().c_str(), ep->port, ep->protocol,
                                  HexSubstr(node->xid.Acquire<std::string>()).c_str(),
                                  peer_pubkey.size(), signature.size());
                    // Skip this endpoint if signature verification fails
                    ++sig_failed_count;
                    continue;
                }
                ++sig_verified_count;
                CUBE_LOG_DEBUG("HandlePongNode: endpoint signature verified OK, ip=%s port=%u, node=%s",
                              ep->ip.Acquire<std::string>().c_str(), ep->port,
                              HexSubstr(node->xid.Acquire<std::string>()).c_str());
            } else {
                ++sig_skipped_count;
            }
        }
        CUBE_LOG_INFO("HandlePongNode: endpoint signature verification summary, verified=%u failed=%u skipped=%u total=%u, node=%s",
                      sig_verified_count, sig_failed_count, sig_skipped_count, node->endpoints.Size(),
                      HexSubstr(node->xid.Acquire<std::string>()).c_str());
    } else {
        if (peer_pubkey.empty()) {
            CUBE_LOG_DEBUG("HandlePongNode: endpoint signature verification SKIPPED - peer pubkey is empty, node=%s",
                          HexSubstr(node->xid.Acquire<std::string>()).c_str());
        }
        if (pong_timestamp == 0) {
            CUBE_LOG_DEBUG("HandlePongNode: endpoint signature verification SKIPPED - pong timestamp is zero, node=%s",
                          HexSubstr(node->xid.Acquire<std::string>()).c_str());
        }
    }

    UpdateNodeEndpoint(node_info, *node, session);
    CUBE_LOG_INFO("HandlePongNode host:%s from:%s score:%f degree:%u",
                  HexSubstr(host_node_info_->Xid()).c_str(),
                  HexSubstr(node_info->Xid()).c_str(),
                  node_info->score_,
                  degree);

    // recv pong res, so session must be connected already
    if (!AddWorkingNode(node_info)) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "add node to working_connections failed. nid:%s",
                            node_info->GetHexShortNid().c_str());
        // notify remote to remove node anyway
        std::set<NetworkPriority> priority_list{NetworkPriority::kLEVEL0};
        DisconnectNode(node_info, priority_list);
    }
}

void ConnectionManager::HandleDropNode(const std::shared_ptr<DeliverSession>& session,
                                       const std::shared_ptr<types::TransportMessage>& message) {
    CUBE_LOG_INFO("handle dropnode req");
    if (message->msg_type != MessageType::kDropNode) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandleDropNode failed of invalid msg type %u",
                            message->msg_type);
        return;
    }
    if (message->kadkey_prefix.Acquire<std::string>() != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandleDropNode failed, kadkey_prefix:%s not match host kadkey_prefix:%s",
                            HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                            HexEncode(host_node_info_->GetKadKeyPrefix()).c_str());
        return;
    }
    types::DropNodeMessage dropnode_req;
    auto error =
        ssz::SSZObjectView<types::DropNodeMessage>(ssz::Buffer{const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(
                                                                   message->msg.Acquire<std::string>().data())),
                                                               message->msg.Acquire<std::string>().size()})
            .Unpack(dropnode_req, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "HandleDropNode failed, ParseFromString failed");
        return;
    }

    auto node = dropnode_req.node;
    auto node_info = GetNodeInfoByNid(GetNidFromXid(node->xid.Acquire<std::string>()));
    if (nullptr == node_info) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandleDropNode ok, not found node %s, no need dropnode",
                            HexSubstr(node_info->Xid()));
        return;
    }
    auto session_nid = session->GetNodeId();
    if (node_info->GetNid() != session_nid) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "HandleDropNode ok, session nid %s not match node "
                             "%s, not allowed to dropnode",
                             HexSubstr(session_nid).c_str(),
                             HexSubstr(node_info->Xid()).c_str());
        return;
    }
    node_info->ping_cnt_.store(0);

    {
        std::lock_guard<std::mutex> lock(working_connections_mutex_);
        auto it = working_connections_.find(node_info->GetNid());
        if (it != working_connections_.end()) {
            working_connections_.erase(it);
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "HandleDropNode ok, remove node %s from working_connection",
                                HexSubstr(node_info->Xid()));
        }
    }
    PushWorkingMetrics();
    if (mem_stat_) {
        mem_stat_->RemoveNeighbor(node_info->GetNid());
    }
    remove_node_callback_(node_info);

    return;
}

void ConnectionManager::HandleNeighborCheckRequest(const std::shared_ptr<DeliverSession>& session,
                                                   const std::shared_ptr<types::TransportMessage>& message) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "handle neighborcheck req");
    if (message->msg_type != MessageType::kNeighborCheckReq) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "HandleNeighborCheckRequest failed of invalid msg type %u",
                             message->msg_type);
        return;
    }
    if (message->kadkey_prefix.Acquire<std::string>() != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "HandleNeighborCheckRequest failed, kadkey_prefix:%s not match host kadkey_prefix",
                             HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str());
        return;
    }
    types::NeighborCheckReqMessage neighbor_check_req;
    auto error = ssz::SSZObjectView<types::NeighborCheckReqMessage>(
                     ssz::Buffer{const_cast<uint8_t*>(
                                     reinterpret_cast<const uint8_t*>(message->msg.Acquire<std::string>().data())),
                                 message->msg.Acquire<std::string>().size()})
                     .Unpack(neighbor_check_req, session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "HandleNeighborCheckRequest failed, NeighborCheckRequest ParseFromString failed");
        return;
    }

    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t now_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();

    uint64_t neighbor_check_expire_time = static_cast<uint64_t>(routing_options_.neighbor_check_expire_time_);
    auto timestamp = neighbor_check_req.timestamp;
    if ((timestamp > now_timestamp) || (now_timestamp - timestamp > neighbor_check_expire_time)) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "HandleNeighborCheckRequest failed, invalid timestamp:%llu, now_timestamp:%llu",
                             timestamp,
                             now_timestamp);
        return;
    }
    std::string src_node = message->src_node.Acquire<std::string>();
    if (IsInWorkingConnection(GetNidFromXid(src_node))) {
        // src_node is neighbor, so do not return response
        return;
    }

    uint32_t neighbor_flag = 0;
    CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                         "HandleNeighborCheckRequest warning, not found node:%s in neighbors",
                         HexSubstr(src_node).c_str());

    // send host node info back to new asker
    types::NeighborCheckResMessage neighbor_check_res;
    neighbor_check_res.neighbor_flag = neighbor_flag;
    neighbor_check_res.timestamp = now_timestamp;

    size_t pack_size = ssz::SSZObjectView<types::NeighborCheckResMessage>::PackedSize(neighbor_check_res,
                                                                                      session->GetLowerSpecversion());
    std::vector<uint8_t> res_buf(pack_size);
    ssz::SSZObjectView<types::NeighborCheckResMessage> view{ssz::Buffer{res_buf.data(), res_buf.size()}};
    auto err = view.Pack(neighbor_check_res, session->GetLowerSpecversion());
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "HandleNeighborCheckRequest SerializeToString failed");
        return;
    }
    std::string msg(res_buf.begin(), res_buf.end());

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kNeighborCheckRes;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->dest_node = src_node;

    auto connection_manager_wrapper_ptr =
        std::dynamic_pointer_cast<ConnectionManagerWrapper>(connection_manager_wrapper_.lock());
    if (connection_manager_wrapper_ptr != nullptr) {
        bool status = connection_manager_wrapper_ptr->SendTransportMessage(session, transport_msg);
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "send neighbor check response status:%u to node:%s",
                            status,
                            HexSubstr(src_node).c_str());
    } else {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "connection_manager_wrapper_ptr is nullptr");
    }
}

void ConnectionManager::HandleNeighborCheckResponse(const std::shared_ptr<DeliverSession>& session,
                                                    const std::shared_ptr<types::TransportMessage>& message) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "handle neighborcheck res");
    if (message->msg_type != MessageType::kNeighborCheckRes) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandlePongNode failed of invalid msg type %u",
                            message->msg_type);
        return;
    }
    if (message->kadkey_prefix != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandleNeighborCheckResponse failed, kadkey_prefix:%s not match host kadkey_prefix",
                            HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str());
        return;
    }
    types::NeighborCheckResMessage neighbor_check_res;

    auto error = ssz::SSZObjectView<types::NeighborCheckResMessage>(
                     ssz::Buffer{const_cast<uint8_t*>(
                                     reinterpret_cast<const uint8_t*>(message->msg.Acquire<std::string>().data())),
                                 message->msg.Acquire<std::string>().size()})
                     .Unpack(neighbor_check_res, session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandleNeighborCheckResponse failed, NeighborCheckResponse ParseFromString failed");
        return;
    }

    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t now_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();

    uint64_t neighbor_check_expire_time = static_cast<uint64_t>(routing_options_.neighbor_check_expire_time_);
    auto timestamp = neighbor_check_res.timestamp;
    if ((timestamp > now_timestamp) || (now_timestamp - timestamp > neighbor_check_expire_time)) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "HandleNeighborCheckResponse failed, invalid timestamp:%llu, now_timestamp:%llu",
                             timestamp,
                             now_timestamp);
        return;
    }

    std::string src_node = message->src_node.Acquire<std::string>();
    uint32_t neighbor_flag = neighbor_check_res.neighbor_flag;
    if (neighbor_flag != 0) {
        // is neighbor
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "HandleNeighborCheckResponse ok, node:%s neighbor_flag:%u",
                             HexSubstr(src_node).c_str(),
                             neighbor_flag);
        return;
    }

    auto node_info = GetNodeInfoByNid(GetNidFromXid(src_node));
    if (!IsInWorkingConnection(GetNidFromXid(src_node)) || !node_info) {
        // not neighbor, and not found
        CUBE_LOG_DEBUG_TABLE(
            HexSubstr(host_node_info_->Xid()),
            "HandleNeighborCheckResponse ok, node:%s neighbor_flag:%u, not found in neighbors, so do nothing",
            HexSubstr(src_node).c_str(),
            neighbor_flag);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(working_connections_mutex_);
        auto it = working_connections_.find(node_info->GetNid());
        if (it != working_connections_.end()) {
            working_connections_.erase(it);
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "HandleNeighborCheckResponse ok, remove node %s from working_connection",
                                HexSubstr(node_info->Xid()).c_str());
        }
    }
    PushWorkingMetrics();
    if (mem_stat_) {
        mem_stat_->RemoveNeighbor(node_info->GetNid());
    }
    remove_node_callback_(node_info);

    std::vector<std::string> ping_nodes_vec;
    ping_nodes_vec.push_back(node_info->GetNid());
    PingNode(ping_nodes_vec);
}

void ConnectionManager::CacheAppNodes() {
    if (host_node_info_->GetKadKeyPrefix() == KadKeyPrefixToString(DefaultKadKeyPrefix)) {
        // for now cacheappnodes only cachenodes for debug, there is no other use
        // return;
    }

    boost::property_tree::ptree root;
    {
        std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
        boost::property_tree::ptree give_nodes_root;
        for (const auto& item : app_nodes_map_) {
            auto& nid = item.second.nid_;
            auto& endpoints = item.second.endpoints_;
            auto& pubkey = item.second.pubkey_;
            boost::property_tree::ptree node_root;

            boost::property_tree::ptree endpoints_root;
            for (const auto& ep : endpoints) {
                boost::property_tree::ptree ep_item_root;

                uint32_t protocol = ep.protocol_;
                if (protocol == NetworkType::kTCP) {
                    ep_item_root.put("protocol", "tcp");
                } else if (protocol == NetworkType::kTLS) {
                    ep_item_root.put("protocol", "ssl");
                } else if (protocol == NetworkType::kKCP) {
                    ep_item_root.put("protocol", "kcp");
                } else if (protocol == NetworkType::kNOISETCP) {
                    ep_item_root.put("protocol", "noise_tcp");
                } else {
                    CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                                         "cache neighbors failed, invalid protocol:%u",
                                         protocol);
                    continue;
                }

                ep_item_root.put("ip", ep.ip_);
                ep_item_root.put("port", ep.port_);

                endpoints_root.push_back(std::make_pair("", ep_item_root));
            }  // end for (const auto& ep ...)

            node_root.put("nid", HexEncode(nid));
            node_root.put_child("endpoints", endpoints_root);
            node_root.put("pubkey", HexEncode(pubkey));
            if (!endpoints.empty()) {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "cache give node:%s ip:%s port:%u protocol:%u pubkey:%s",
                                    HexEncode(nid).c_str(),
                                    endpoints[0].ip_.c_str(),
                                    endpoints[0].port_,
                                    endpoints[0].protocol_,
                                    HexEncode(pubkey).c_str());
            } else {
                CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "cache give node:%s pubkey:%s",
                                    HexEncode(nid).c_str(),
                                    HexEncode(pubkey).c_str());
            }

            give_nodes_root.push_back(std::make_pair("", node_root));
        }  // end for (const auto& item :...)

        root.put_child("givenodes", give_nodes_root);
    }  // end lock
    try {
        std::string tmp_file = CACHE_NODES_FILEPATH + ".tmp";
        boost::property_tree::write_json<boost::property_tree::ptree>(tmp_file, root);
        std::rename(tmp_file.c_str(), CACHE_NODES_FILEPATH.c_str());
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "cache neighbors ok");
    } catch (const std::exception& e) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "cache neighbors write_json exception, error:%s",
                            e.what());
    }
}

void ConnectionManager::CacheRuntimeBlackLists() {
    if (host_node_info_->GetKadKeyPrefix() != KadKeyPrefixToString(DefaultKadKeyPrefix)) {
        // only enable for root network
        return;
    }

    std::string config_path = CUBE_RUNTIME_FILEPATH;
    bfs::path cfg_path = config_path;
    if (!cfg_path.is_absolute()) {
        config_path = GetCurrentWorkingDir() + config_path;
    }

    boost::property_tree::ptree runtime_root;
    {
        std::unique_lock<std::mutex> lock(runtime_mutex_);
        bp::ptree blacklists_list_root;
        for (const auto& nid : runtime_blacklists_) {
            blacklists_list_root.push_back(bp::ptree::value_type("", HexEncode(nid)));
        }
        runtime_root.put_child("blacklists", blacklists_list_root);
    }  // end lock

    try {
        std::string tmp_file = config_path + ".tmp";
        boost::property_tree::write_json<boost::property_tree::ptree>(tmp_file, runtime_root);
        std::rename(tmp_file.c_str(), config_path.c_str());
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "cache runtime blacklists ok");
    } catch (const std::exception& e) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "cache runtime blacklists write_json exception, error:%s",
                            e.what());
    }
}

bool ConnectionManager::LoadRuntimeBlackLists() {
    try {
        bp::ptree runtime_root;
        std::string config_path = CUBE_RUNTIME_FILEPATH;
        bfs::path cfg_path = config_path;
        if (!cfg_path.is_absolute()) {
            config_path = GetCurrentWorkingDir() + config_path;
        }
        if (!boost::filesystem::exists(config_path)) {
            return true;
        }

        bp::read_json<boost::property_tree::ptree>(config_path, runtime_root);

        std::set<std::string> blacklists_set;
        auto op_blacklists_root = runtime_root.get_child_optional("blacklists");
        if (op_blacklists_root) {
            auto blacklists_root = op_blacklists_root.get();
            for (const auto& item : blacklists_root) {
                // array elements are ptree nodes, key is empty (""), value is string
                std::string hex_nid = item.second.get_value<std::string>();
                auto nid = HexDecode(hex_nid);
                if (nid.empty()) {
                    continue;
                }
                blacklists_set.insert(nid);
            }
        }

        {
            std::unique_lock<std::mutex> lock(runtime_mutex_);
            runtime_blacklists_ = blacklists_set;
        }

    } catch (std::exception& e) {
        CUBE_LOG_ERROR("parse %s failed, exception:%s", CUBE_RUNTIME_FILEPATH.c_str(), e.what());
        return false;
    }

    return true;
}

bp::ptree ConnectionManager::TraverseNetworkInfo() {
    bp::ptree info_root;
    {
        bp::ptree all_nodes_tree;
        std::unique_lock<std::mutex> lock(all_nodes_mutex_);
        for (const auto& it : all_nodes_) {
            auto node = it.second;
            bp::ptree n;
            std::string nid = node->GetHexNid();
            bp::ptree endpoints_array;
            auto endpoints = node->GetEndpoints();
            for (const auto& ep : endpoints) {
                bp::ptree ep_node;
                ep_node.put("ip", ep.ip_);
                ep_node.put("port", ep.port_);
                endpoints_array.push_back(std::make_pair("", ep_node));
            }
            all_nodes_tree.add_child(nid, endpoints_array);
        }
        info_root.put_child("all_nodes", all_nodes_tree);
    }

    {
        bp::ptree waiting_connect_nodes_tree;

        std::set<NetworkPriority> full_priority_list;
        if (connection_options_.p2p_mesh_type_ == P2pMeshType::kFullMesh) {
            uint32_t tmp_priority = uint32_t(NetworkPriority::kLEVEL0);
            while (tmp_priority <= uint32_t(connection_options_.max_priority_)) {
                full_priority_list.insert(NetworkPriority(tmp_priority));
                ++tmp_priority;
            }
        } else {
            full_priority_list = {NetworkPriority::kLEVEL0};
        }

        std::unique_lock<std::mutex> lock(waiting_connect_nodes_mutex_);
        for (const auto& it : waiting_connect_nodes_) {
            auto node = it.second;
            bp::ptree n;
            std::string nid = node->GetHexNid();

            std::set<NetworkPriority> priority_list_not_exist;
            auto deliver = transport_->GetDeliver(it.first);
            if (!deliver) {
                priority_list_not_exist = full_priority_list;
            } else {
                priority_list_not_exist = deliver->CheckFullSession(full_priority_list);
            }
            std::string priority_list_info;
            std::string priority_str("");
            for (auto& p : priority_list_not_exist) {
                priority_str += std::to_string(p);
                priority_str += std::string(",");
            }
            n.put(nid, priority_str);
            waiting_connect_nodes_tree.push_back(std::make_pair("", n));
        }
        info_root.put_child("waiting_connect_nodes", waiting_connect_nodes_tree);
    }

    {
        bp::ptree remove_nodes_tree;
        std::unique_lock<std::mutex> lock(waiting_remove_nodes_mutex_);
        for (const auto& it : waiting_remove_nodes_) {
            auto node = it.second;
            bp::ptree n;
            n.put("", node->GetHexNid());
            remove_nodes_tree.push_back(std::make_pair("", n));
        }
        info_root.put_child("remove_nodes", remove_nodes_tree);
    }

    {
        bp::ptree working_connection_tree;
        std::unique_lock<std::mutex> lock(working_connections_mutex_);
        for (const auto& it : working_connections_) {
            auto node = it.second;
            bp::ptree n;
            n.put("", node->GetHexNid());
            working_connection_tree.push_back(std::make_pair("", n));
        }
        info_root.put_child("working_connections", working_connection_tree);
    }

    {
        bp::ptree failed_ping_nodes_tree;
        bp::ptree waiting_up_nodes_tree;
        bp::ptree waiting_down_nodes_tree;
        std::unique_lock<std::mutex> lock(waiting_up_and_down_nodes_mutex_);
        for (const auto& nid : failed_ping_nodes_) {
            bp::ptree n;
            n.put("", HexEncode(nid));
            failed_ping_nodes_tree.push_back(std::make_pair("", n));
        }
        info_root.put_child("failed_ping_nodes", failed_ping_nodes_tree);

        for (const auto& nid : waiting_up_nodes_) {
            bp::ptree n;
            n.put("", HexEncode(nid));
            waiting_up_nodes_tree.push_back(std::make_pair("", n));
        }
        info_root.put_child("waiting_up_nodes", waiting_up_nodes_tree);

        for (const auto& nid : waiting_down_nodes_) {
            bp::ptree n;
            n.put("", HexEncode(nid));
            waiting_down_nodes_tree.push_back(std::make_pair("", n));
        }
        info_root.put_child("waiting_down_nodes", waiting_down_nodes_tree);
    }

    {
        bp::ptree app_nodes_tree;
        std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
        for (const auto& it : app_nodes_map_) {
            auto node = it.second;
            bp::ptree n;
            n.put("", HexEncode(node.nid_));
            app_nodes_tree.push_back(std::make_pair("", n));
        }
        info_root.put_child("app_nodes", app_nodes_tree);
    }

    return info_root;
}

void ConnectionManager::PrintStatusAppNodesMap() {
    uint32_t cubenet_conn_app_nodes = 0;
    {
        std::lock_guard<std::mutex> lk(app_nodes_map_mutex_);
        std::string info;
        for (const auto& n : app_nodes_map_) {
            info += HexSubstr(n.first);
            info += ",";
        }
        cubenet_conn_app_nodes = app_nodes_map_.size();
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "x--- app_nodes_map_ (size:%zu) :%s",
                            app_nodes_map_.size(),
                            info.c_str());
    }

    {
        // metrics
        auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_APP_NODES_NUM, cubenet_conn_app_nodes, label);
    }
}

void ConnectionManager::PrintStatusAllNodes() {
    uint32_t cubenet_conn_all_nodes = 0;
    {
        std::unique_lock<std::mutex> lk(all_nodes_mutex_);
        std::string info;
        for (const auto& n : all_nodes_) {
            // info += HexSubstr(n.first);
            info += n.second->ToPrintStringShort();
            info += ",";
        }
        cubenet_conn_all_nodes = all_nodes_.size();
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "x--- all_nodes_ (size:%zu) :%s",
                            all_nodes_.size(),
                            info.c_str());
    }

    {
        // metrics
        auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_ALL_NODES_NUM, cubenet_conn_all_nodes, label);
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_PROCESS_IS_ALIVE, label);
    }
}

void ConnectionManager::PrintStatusWaitingConnectNodes() {
    uint32_t cubenet_conn_waiting_conn = 0;

    std::set<NetworkPriority> full_priority_list;
    if (connection_options_.p2p_mesh_type_ == P2pMeshType::kFullMesh) {
        uint32_t tmp_priority = uint32_t(NetworkPriority::kLEVEL0);
        while (tmp_priority <= uint32_t(connection_options_.max_priority_)) {
            full_priority_list.insert(NetworkPriority(tmp_priority));
            ++tmp_priority;
        }
    } else {
        full_priority_list = {NetworkPriority::kLEVEL0};
    }

    std::unordered_map<std::string, NodeInfoPtr> waiting_connect_nodes_tmp;

    {
        std::lock_guard<std::mutex> lk(waiting_connect_nodes_mutex_);
        waiting_connect_nodes_tmp = waiting_connect_nodes_;
    }

    std::string info;
    for (const auto& n : waiting_connect_nodes_tmp) {
        std::set<NetworkPriority> priority_list_not_exist;
        auto deliver = transport_->GetDeliver(n.first);
        if (!deliver) {
            priority_list_not_exist = full_priority_list;
        } else {
            priority_list_not_exist = deliver->CheckFullSession(full_priority_list);
        }
        // such as (1,3,)
        std::string priority_str("(");
        for (auto& p : priority_list_not_exist) {
            priority_str += std::to_string(p);
            priority_str += std::string(",");
        }
        priority_str += std::string(")");

        info += HexSubstr(n.first);
        info += priority_str;
        info += ",";
    }
    cubenet_conn_waiting_conn = waiting_connect_nodes_.size();
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "x--- waiting_connect_nodes_ (size:%u) :%s",
                        waiting_connect_nodes_.size(),
                        info.c_str());

    {
        // metrics
        auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_WAIT_CONN_NUM, cubenet_conn_waiting_conn, label);
    }
}

void ConnectionManager::PrintStatusWaitingRemoveNodes() {
    uint32_t cubenet_conn_waiting_remove = 0;
    {
        std::lock_guard<std::mutex> lk(waiting_remove_nodes_mutex_);
        std::string info;
        for (const auto& n : waiting_remove_nodes_) {
            info += HexSubstr(n.first);
            info += ",";
        }
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "x--- waiting_remove_nodes_ (size:%u) :%s",
                            waiting_remove_nodes_.size(),
                            info.c_str());
        cubenet_conn_waiting_remove = waiting_remove_nodes_.size();
    }

    {
        // metrics
        auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_WAIT_REMOVE_NUM, cubenet_conn_waiting_remove, label);
    }
}

void ConnectionManager::PrintStatusAllConnections() {
    uint32_t cubenet_conn_deliver = 0;
    std::atomic<uint32_t> session_size_priority0{0};
    std::atomic<uint32_t> session_size_priority1{0};
    std::atomic<uint32_t> session_size_priority2{0};
    std::atomic<uint32_t> session_size_priority3{0};

    auto all_delivers = transport_->GetAllDelivers();
    cubenet_conn_deliver = all_delivers.size();
    uint32_t in_degree_cnt = 0;
    uint32_t out_degree_cnt = 0;
    std::string info;
    VersionInfo local_vinfo;
    for (auto& n : all_delivers) {
        VersionInfo remote_vinfo;
        bool vinfo_flag = false;
        auto all_ss = n.second->GetAllSession();
        for (auto& session : all_ss) {
            if (!vinfo_flag) {
                session->GetLocalRemoteVersionInfo(local_vinfo, remote_vinfo);
                if (!remote_vinfo.app_version_.empty()) {
                    vinfo_flag = true;
                }
            }
            if (session->GetPriority() == NetworkPriority::kLEVEL0) {
                ++session_size_priority0;
            } else if (session->GetPriority() == NetworkPriority::kLEVEL1) {
                ++session_size_priority1;
            } else if (session->GetPriority() == NetworkPriority::kLEVEL2) {
                ++session_size_priority2;
            } else if (session->GetPriority() == NetworkPriority::kLEVEL3) {
                ++session_size_priority3;
            } else {
                // do nothing
            }
        }  // end for (auto& session : all_ss) {

        info += HexSubstr(n.first);
        info += "(";
        auto node_info = GetNodeInfoByNid(n.first);
        if (node_info) {
            InOutDegree degree;
            if (!GetDegreeByDeliverSession(n.first, degree)) {
                continue;
            }

            if (degree == kInDegree) {
                info += "in";
                ++in_degree_cnt;
            } else if (degree == kOutDegree) {
                info += "out";
                ++out_degree_cnt;
            } else {
                info += "invalid";
            }
        } else {
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "node:%s not in all_nodes_",
                                HexSubstr(n.first).c_str());
        }
        info += ")";
        std::string print_vinfo = std::string("(") + remote_vinfo.app_version_ + std::string(")");
        info += print_vinfo;
        info += ",";
    }  // end for (auto& n : all_delivers) {

    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "x--- deliver_map size:%zu local_app_version:%s in_degree:%u out_degree:%u "
                        "session_size_priority0:%u session_size_priority1:%u "
                        "session_size_priority2:%u session_size_priority3:%u :%s",
                        all_delivers.size(),
                        local_vinfo.app_version_.c_str(),
                        in_degree_cnt,
                        out_degree_cnt,
                        session_size_priority0.load(std::memory_order_relaxed),
                        session_size_priority1.load(std::memory_order_relaxed),
                        session_size_priority2.load(std::memory_order_relaxed),
                        session_size_priority3.load(std::memory_order_relaxed),
                        info.c_str());

    {
        // metrics
        auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_DELIVER_NUM, cubenet_conn_deliver, label);

        auto label0 = std::make_pair("priority", std::to_string(NetworkPriority::kLEVEL0));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_SESSION_WITH_PRIORITY_USING,
                                    session_size_priority0.load(std::memory_order_relaxed),
                                    label0);
        auto label1 = std::make_pair("priority", std::to_string(NetworkPriority::kLEVEL1));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_SESSION_WITH_PRIORITY_USING,
                                    session_size_priority1.load(std::memory_order_relaxed),
                                    label1);
        auto label2 = std::make_pair("priority", std::to_string(NetworkPriority::kLEVEL2));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_SESSION_WITH_PRIORITY_USING,
                                    session_size_priority2.load(std::memory_order_relaxed),
                                    label2);
        auto label3 = std::make_pair("priority", std::to_string(NetworkPriority::kLEVEL3));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_SESSION_WITH_PRIORITY_USING,
                                    session_size_priority3.load(std::memory_order_relaxed),
                                    label3);
    }
}

void ConnectionManager::PrintStatusWaitingUpDownNodes() {
    uint32_t cubenet_conn_waiting_up = 0;
    uint32_t cubenet_conn_waiting_down = 0;
    uint32_t cubenet_conn_failed_ping = 0;
    {
        std::lock_guard<std::mutex> lk(waiting_up_and_down_nodes_mutex_);
        std::string info1;
        for (const auto& n : waiting_up_nodes_) {
            info1 += HexSubstr(n);
            info1 += ",";
        }
        cubenet_conn_waiting_up = waiting_up_nodes_.size();
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "x--- waiting_up_nodes_ size:%zu :%s",
                            waiting_up_nodes_.size(),
                            info1.c_str());

        std::string info2;
        for (const auto& n : waiting_down_nodes_) {
            info2 += HexSubstr(n);
            info2 += ",";
        }
        cubenet_conn_waiting_down = waiting_down_nodes_.size();
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "x--- waiting_down_nodes_ size:%u :%s",
                            waiting_down_nodes_.size(),
                            info2.c_str());

        std::string info3;
        for (const auto& n : failed_ping_nodes_) {
            info3 += HexSubstr(n);
            info3 += ",";
        }
        cubenet_conn_failed_ping = failed_ping_nodes_.size();
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "x--- failed_ping_nodes_ size:%u :%s",
                            failed_ping_nodes_.size(),
                            info3.c_str());
    }

    {
        // metrics
        auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_WAIT_UP_NUM, cubenet_conn_waiting_up, label);
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_WAIT_DOWN_NUM, cubenet_conn_waiting_down, label);
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_FAILED_PING_NUM, cubenet_conn_failed_ping, label);
    }
}

void ConnectionManager::PrintStatusWorkingConnections() {
    uint32_t cubenet_conn_working_conn = 0;
    std::map<std::string, NodeInfoPtr> working_connections_tmp;
    {
        std::lock_guard<std::mutex> lk(working_connections_mutex_);
        working_connections_tmp = working_connections_;
    }

    std::string info_in("[");
    std::string info_out("[");
    uint32_t in_num = 0;
    uint32_t out_num = 0;
    for (const auto& n : working_connections_tmp) {
        InOutDegree degree = kInvalidDegree;
        if (!GetDegreeByDeliverSession(n.first, degree)) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "nid:%s get degree failed", HexSubstr(n.first));
            continue;
        }

        auto version_full = n.second->GetVersionFull();
        if (degree == kOutDegree) {
            info_out += HexSubstr(n.first);
            info_out += "(";
            info_out += std::to_string(n.second->GetSRtt());

            if (!version_full.version_.empty()) {
                info_out += ";";
                info_out += version_full.version_;
            }
            if (!version_full.commit_hash_.empty()) {
                info_out += ";";
                info_out += version_full.commit_hash_;
            }

            info_out += "),";
            ++out_num;
        } else if (degree == kInDegree) {
            info_in += HexSubstr(n.first);
            info_in += "(";
            info_in += std::to_string(n.second->GetSRtt());

            if (!version_full.version_.empty()) {
                info_in += ";";
                info_in += version_full.version_;
            }
            if (!version_full.commit_hash_.empty()) {
                info_in += ";";
                info_in += version_full.commit_hash_;
            }

            info_in += "),";
            ++in_num;
        }
    }
    info_in += "]";
    info_out += "]";

    auto local_version_full_str = GetCubeVersionFull();
    CubeVersionFull local_version_full = CubeVersionFull::Parse(local_version_full_str);

    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "x--- (working_connections_ size)neighbor size:%u, "
                        "cube_version:%s, commit_hash:%s, in_degree:%u, "
                        "out_degree:%u, out-degrees:%s, in-degrees:%s",
                        working_connections_.size(),
                        local_version_full.version_,
                        local_version_full.commit_hash_,
                        in_num,
                        out_num,
                        info_out.c_str(),
                        info_in.c_str());
    cubenet_conn_working_conn = working_connections_.size();

    {
        // metrics
        auto label = std::make_pair("netid", HexEncode(host_node_info_->GetKadKeyPrefix()));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_CONN_WORKING_CONN_NUM, cubenet_conn_working_conn, label);
    }
}

void ConnectionManager::PrintMemoryStat() {
    if (!mem_stat_) {
        return;
    }

    CUBE_LOG_DEBUG(
        "[memory_limit] total_memory:%llu total_write_memory:%llu total_read_memory:%llu max_mem_limit:%llu "
        "min_one_channel_mem_limit:%llu min_one_channel_mem_limit_step_percentage:%llu max_write_mem_limit:%llu "
        "max_read_mem_limit:%llu read_mem_limit_percentage:%llu",
        mem_stat_->GetTotalMemory(),
        mem_stat_->GetTotalWriteMemory(),
        mem_stat_->GetTotalReadMemory(),
        mem_stat_->max_mem_limit_,
        mem_stat_->min_one_channel_mem_limit_,
        mem_stat_->min_one_channel_mem_limit_step_percentage_,
        mem_stat_->max_write_mem_limit_,
        mem_stat_->max_read_mem_limit_,
        mem_stat_->read_mem_limit_percentage_);
}

void ConnectionManager::PrintBlackLists() {
    std::unique_lock<std::mutex> lock(runtime_mutex_);
    for (const auto& item : connection_options_.blacklists_) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "blacklists nid:%s", HexEncode(item).c_str());
    }
    for (const auto& item : runtime_blacklists_) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "blacklists nid:%s", HexEncode(item).c_str());
    }
    return;
}

void ConnectionManager::PrintStatus() {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "x=== dump status of xid:%s === >>>",
                        HexSubstr(host_node_info_->Xid()).c_str());

    PrintStatusAppNodesMap();
    PrintStatusAllNodes();
    PrintStatusWaitingConnectNodes();
    PrintStatusWaitingRemoveNodes();
    PrintStatusAllConnections();
    PrintStatusWaitingUpDownNodes();
    PrintStatusWorkingConnections();
    PrintMemoryStat();
    PrintBlackLists();

    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "x=== status === <<<");

    // send data to admin
    auto myep = host_node_info_->GetNodeEndPoints()[0];
    std::string my_addr = myep.ip_.append(":").append(std::to_string(myep.port_));
    {  // NGAllConnection
        uint32_t total_conn = 0;
        uint32_t out_conn = 0;
        uint32_t in_conn = 0;
        auto all_connections = transport_->GetAllDelivers();
        for (auto& n : all_connections) {
            auto node_info = GetNodeInfoByNid(n.first);
            if (!node_info) {
                continue;
            }

            InOutDegree degree = kInvalidDegree;
            if (!GetDegreeByDeliverSession(n.first, degree)) {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "nid:%s get degree failed", HexSubstr(n.first));
                continue;
            }

            ++total_conn;
            if (degree == kInDegree) {
                ++in_conn;
            } else if (degree == kOutDegree) {
                ++out_conn;
                std::string ngid(HexSubstr(host_node_info_->GetNid()));
                ngid.append(HexSubstr(n.first));
                NGEdge ngedge(ngid,
                              HexSubstr(host_node_info_->GetNid()),
                              HexSubstr(n.first),
                              node_info->rtt_,
                              node_info->srtt_);
                if (cube_admin_) {
                    cube_admin_->AddNGEdge(NGType::NGAllConnection, ngedge);
                }
            }
        }  // end for
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "test --- total_conn:%u, in_conn:%u, out_conn:%u",
                             total_conn,
                             in_conn,
                             out_conn);
        NGNode ngnode(HexEncode(host_node_info_->GetNid()), my_addr, out_conn, in_conn);
        if (cube_admin_) {
            cube_admin_->AddNGNode(NGType::NGAllConnection, ngnode);
        }
    }
    {  // NGSelected
        std::lock_guard<std::mutex> lk(working_connections_mutex_);
        uint32_t in_degree = 0;
        uint32_t out_degree = 0;
        for (const auto& n : working_connections_) {
            InOutDegree degree = kInvalidDegree;
            if (!GetDegreeByDeliverSession(n.first, degree)) {
                CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "nid:%s get degree failed", HexSubstr(n.first));
                continue;
            }

            if (degree == kOutDegree) {
                ++out_degree;
                std::string ngid(HexSubstr(host_node_info_->GetNid()));
                ngid.append(HexSubstr(n.first));
                NGEdge ngedge(ngid,
                              HexSubstr(host_node_info_->GetNid()),
                              HexSubstr(n.first),
                              n.second->rtt_,
                              n.second->srtt_);
                if (cube_admin_) {
                    cube_admin_->AddNGEdge(NGType::NGSelected, ngedge);
                }
            } else if (degree == kInDegree) {
                ++in_degree;
            }
        }
        NGNode ngnode(HexEncode(host_node_info_->GetNid()), my_addr, out_degree, in_degree);
        if (cube_admin_) {
            cube_admin_->AddNGNode(NGType::NGSelected, ngnode);
        }
    }

    print_timer_->ExpiresAfter(print_interval_);
    print_timer_->AsyncWait(std::bind(&ConnectionManager::PrintStatus, shared_from_base<ConnectionManager>()));
}

void ConnectionManager::CheckOutDegreeFull() {
    // for now, just  comment out, not use now
    /*
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "ttt --- CHeckOutDegreeFull");
    do {
        if (connection_options_.p2p_mesh_type_ == kFullMesh) {
            break;
        }
        if (IsOutFull()) {
            break;
        }
        {
            std::lock_guard<std::mutex> lk(waiting_connect_nodes_mutex_);
            if (waiting_connect_nodes_.size() > 0) {
                break;
            }
        }
        std::vector<std::string> conn_out;  // out not use for now
        std::vector<std::string> conn_in;
        std::vector<std::shared_ptr<Session>> conn_in_ss;
        auto all_connections = transport_->GetAllDelivers();
        auto now = std::chrono::system_clock::now();
        for (const auto& d : all_connections) {
            auto node_info = GetNodeInfoByNid(d.first);
            if (node_info == nullptr) {
                continue;
            }
            auto session = d.second->GetSession();
            if (!session || (node_info->degree_ == kInDegree
                && (std::chrono::duration_cast<std::chrono::seconds>(
                    now - session->create_time_)) > std::chrono::seconds(10))) {
                // not in working_connections_ should be chose
                if (!IsInWorkingConnection(d.first)) {
                    conn_in.emplace_back(d.first);
                    conn_in_ss.emplace_back(session);
                }
            } else if (node_info->degree_ == kOutDegree) {
                conn_out.emplace_back(d.first);
            }
        }
        if (conn_in.empty()) {
            break;
        }
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "will try to close one in-degree connection...");
        // pick one in-degree conn
        auto random_index = RandomUint32() % conn_in.size();
        std::string nid = conn_in[random_index];
        auto wait_close_session = conn_in_ss[random_index];
        if (wait_close_session) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "try to close sessionid:%s of protocol:%u priority:%u nid:%s ",
                                wait_close_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                                wait_close_session->GetNetworkType(),
                                wait_close_session->GetPriority(), HexSubstr(nid).c_str());
            RemoveDeliver(nid, true);
            wait_close_session->Destroy();
        }
    } while (0);

    check_out_degree_empty_timer_->ExpiresAfter(check_out_degree_empty_interval_);
    check_out_degree_empty_timer_->AsyncWait(
        std::bind(&ConnectionManager::CheckOutDegreeFull, shared_from_base<ConnectionManager>()));
    */
}

void ConnectionManager::RegisterAddNodeCallback(const AddNodeCallback& cb) {
    add_node_callback_ = cb;
}

void ConnectionManager::RegisterRemoveNodeCallback(const RemoveNodeCallback& cb) {
    remove_node_callback_ = cb;
}

void ConnectionManager::RegisterUpdateSRtt(const UpdateSRttCallback& cb) {
    update_srtt_callback_ = cb;
    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "register updatesrtt callback");
}

void ConnectionManager::OnHeartbeatFailed(const std::string& nid) {
    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "on heartbeat failed of nid:%s", HexSubstr(nid).c_str());
    // attention: do not remove or destroy deliver in deliver_map

    // get node_info first, get later will maybe failed
    auto node_info = GetNodeInfoByNid(nid);

    bool connect_now = false;
    auto deliver = transport_->GetDeliver(nid);
    if (node_info && deliver) {
        auto session0_size = deliver->GetSessionSize(NetworkPriority::kLEVEL0);
        if (session0_size > 0) {
            // if 0 size > 0, still connect(add to waiting_connect ), should not remove neighbor
            std::lock_guard<std::mutex> guard(waiting_connect_nodes_mutex_);
            if (waiting_connect_nodes_.find(nid) == waiting_connect_nodes_.end()) {
                waiting_connect_nodes_[nid] = node_info;
            }
            DelFailedPingNode(nid);
            return;
        } else {
            // if 0 size == 0, connect now; remove neighbors
            connect_now = true;
        }
    }

    {
        std::lock_guard<std::mutex> lock(working_connections_mutex_);
        auto it = working_connections_.find(nid);
        if (it != working_connections_.end()) {
            working_connections_.erase(it);
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "remove deliver from working_connections_ ok");
        }
    }
    PushWorkingMetrics();

    {
        if (node_info != nullptr) {
            if (mem_stat_) {
                mem_stat_->RemoveNeighbor(node_info->GetNid());
            }
            remove_node_callback_(node_info);

            // waiting reconnect
            std::lock_guard<std::mutex> guard(waiting_connect_nodes_mutex_);
            if (waiting_connect_nodes_.find(nid) == waiting_connect_nodes_.end()) {
                waiting_connect_nodes_[nid] = node_info;
            }
        }
    }

    DelFailedPingNode(nid);

    if (connect_now) {
        std::set<NetworkPriority> priority_list = {NetworkPriority::kLEVEL0};
        deliver->Connect(node_info, priority_list);
    }
}

void ConnectionManager::OnSessionDown(const std::string& nid, NetworkType type, NetworkPriority priority) {
    if (connection_options_.p2p_mesh_type_ != P2pMeshType::kFullMesh) {
        return;
    }

    if (priority == NetworkPriority::kLEVEL0) {
        // only handle priority > 0 sessions, re-connect as soon as possible
        return;
    }

    // for fullmesh network

    // get node_info first, get later will maybe failed
    auto node_info = GetNodeInfoByNid(nid);
    auto deliver = transport_->GetDeliver(nid);
    if (!node_info || !deliver) {
        return;
    }

    if (CheckBlacklists(node_info)) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "found nid:%s in blacklists, OnSessionDown will stop reconnect",
                            HexEncode(node_info->GetNid()));
        return;
    }

    if (!VerifyNetworkAccess(node_info)) {
        // none-klevel0 sessin onerror, re-connect or disable connect based on VerifyNetworkAccess
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "verify network access failed of nid:%s, OnSessionDown will stop reconnect",
                            HexEncode(node_info->GetNid()));
        return;
    }

    auto session = deliver->GetSession(priority);
    if (session) {
        auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
        if (node_session->old_app_version_exist_) {
            CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                                "found priority:%u session exist and old_app_version_exist true, "
                                "OnSessionDown will stop reconnect",
                                (uint32_t)priority);
            return;
        } else {
            CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "found priority:%u session exist and old_app_version_exist false, "
                                 "OnSessionDown will continue reconnect",
                                 (uint32_t)priority);
        }
    }  // end if(session)

    // normal session down, reconnect as soon as possible
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "onsessiondown of nid:%s protocol:%u priority:%u",
                        HexEncode(nid),
                        type,
                        priority);
    std::set<NetworkPriority> priority_list = {priority};
    deliver->Connect(node_info, priority_list);

    return;
}

void ConnectionManager::UpdateNodeEndpoint(NodeInfoPtr to_node_info,
                                           const types::NodeDetail& from_node_info,
                                           std::shared_ptr<DeliverSession> session) {
    auto session_remote_ip = session->GetChannel()->GetRemoteAddr().address().to_string();
    NodeEndPoint ss_endpoint;

    std::set<NodeEndPoint> total_np;
    std::vector<NodeEndPoint> app_np;
    {
        std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
        auto ifind = app_nodes_map_.find(to_node_info->GetNid());
        if ((ifind != app_nodes_map_.end()) && (ifind->second.endpoints_.size() > 0)) {
            app_np = ifind->second.endpoints_;
        }
    }
    std::set<NodeEndPoint> app_np_set{app_np.begin(), app_np.end()};
    total_np = app_np_set;

    do {
        if (total_np.size() >= connection_options_.max_find_node_ip_cnt_) {
            break;
        }

        for (size_t i = 0; i < from_node_info.endpoints.Size(); ++i) {
            auto& np = from_node_info.endpoints[i];
            auto ip = np->ip.Acquire<std::string>();
            auto port = (uint16_t)np->port;
            auto protocol = np->protocol;
            auto address_type = np->address_type;
            if (ss_endpoint.ip_.empty()) {
                // use the first one port as listen port
                NodeEndPoint tmp_ss_endpoint{session_remote_ip, port, protocol, address_type};
                ss_endpoint = tmp_ss_endpoint;
            }

            bool found_flag = false;
            for (const auto& ep_item : app_np) {
                if ((ep_item.ip_ == ip)
                    && (ep_item.port_
                        == port) /* && (ep_item.protocol_ == protocol) && (ep_item.address_type_ == address_type) */) {
                    found_flag = true;
                    break;
                }
            }
            if (!found_flag) {
                NodeEndPoint endpoint{ip, port, protocol, address_type};
                total_np.insert(endpoint);
                if (total_np.size() >= connection_options_.max_find_node_ip_cnt_) {
                    break;
                }
            }
        }

        if (total_np.size() >= connection_options_.max_find_node_ip_cnt_) {
            break;
        }

        if (ss_endpoint.ip_.empty()) {
            // maybe from_node_info.endpoints.Size() == 0
            if (app_np.size() > 0) {
                NodeEndPoint tmp_ss_endpoint{session_remote_ip,
                                             app_np[0].port_,
                                             app_np[0].protocol_,
                                             app_np[0].address_type_};
                ss_endpoint = tmp_ss_endpoint;
            }
        }
        if ((!ss_endpoint.ip_.empty())
            && (connection_options_.get_remote_ip_from_connection_ == GetIpFromConnection::kGetIpFromConnectionOn)
            && (total_np.size() < connection_options_.max_find_node_ip_cnt_)) {
            total_np.insert(ss_endpoint);
        }
    } while (0);

    for (auto it = total_np.begin(); it != total_np.end();) {
        auto n = *it;
        if (n.ip_ == "0.0.0.0") {
            it = total_np.erase(it);
        } else {
            ++it;
        }
    }

    to_node_info->SetEndpoints({total_np.begin(), total_np.end()});

    NodeInfoPtr node_info = GetNodeInfoByNid(to_node_info->GetNid());
    if (node_info) {
        node_info->SetEndpoints({total_np.begin(), total_np.end()});
    }
    for (const auto& ep_item : to_node_info->GetEndpoints()) {
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "update public_ip:%s port:%u of node:%s total_ip_list_size:%zu",
                            ep_item.ip_.c_str(),
                            ep_item.port_,
                            HexEncode(to_node_info->Xid()).c_str(),
                            to_node_info->GetEndpoints().size());
    }
    return;
}

bool ConnectionManager::SetMemoryStat(const MemoryStatPtr& mem_stat) {
    if (mem_stat_) {
        CUBE_LOG_WARN("ConnectionManager set mem_stat failed, already setted");
        return false;
    }

    mem_stat_ = mem_stat;
    return true;
}

bool ConnectionManager::CheckBlacklists(const std::string& nid) {
    std::unique_lock<std::mutex> lock(runtime_mutex_);
    auto& blacklists = connection_options_.blacklists_;
    auto ifind = std::find(blacklists.begin(), blacklists.end(), nid);
    if (ifind != blacklists.end()) {
        return true;
    }

    auto rt_ifind = std::find(runtime_blacklists_.begin(), runtime_blacklists_.end(), nid);
    if (rt_ifind != runtime_blacklists_.end()) {
        return true;
    }

    return false;
}

bool ConnectionManager::CheckBlacklists(const NodeInfoPtr& node_info) {
    return CheckBlacklists(node_info->GetNid());
}

bool ConnectionManager::CheckInAppNodes(const std::string& nid) {
    std::unique_lock<std::mutex> lock(app_nodes_map_mutex_);
    auto ifind = app_nodes_map_.find(nid);
    if (ifind != app_nodes_map_.end()) {
        return true;
    }
    return false;
}

bool ConnectionManager::VerifyNetworkAccess(const std::string& nid, const std::string& pubkey, uint32_t priority) {
    if (!connection_options_.network_access_verify_) {
        // no need verify, just return true
        // CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "1verify network access true of nid:%s",
        // HexEncode(nid));
        return true;
    }
    if (priority == NetworkPriority::kLEVEL0) {
        // CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "2verify network access true of nid:%s",
        // HexEncode(nid));
        return true;
    }

    if (connection_options_.p2p_mesh_type_ != P2pMeshType::kFullMesh) {
        // CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "3verify network access failed of nid:%s",
        // HexEncode(nid));
        return false;
    }

    auto status = CheckInAppNodes(nid);
    if (!status) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "verify network access failed of nid:%s",
                            HexEncode(nid));
    } else {
        // CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "4verify network access true of nid:%s",
        // HexEncode(nid));
    }
    return status;
}

bool ConnectionManager::VerifyNetworkAccess(const NodeInfoPtr& node_info) {
    if (!connection_options_.network_access_verify_) {
        // no need verify, just return true
        // CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "5verify network access true of nid:%s",
        // HexEncode(node_info->GetNid()));
        return true;
    }

    if (connection_options_.p2p_mesh_type_ != P2pMeshType::kFullMesh) {
        // CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "6verify network access true of nid:%s",
        // HexEncode(node_info->GetNid()));
        return true;
    }

    auto status = CheckInAppNodes(node_info->GetNid());
    if (!status) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "7verify network access failed of nid:%s",
                            HexEncode(node_info->GetNid()));
    } else {
        // CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()), "8verify network access true of nid:%s",
        // HexEncode(node_info->GetNid()));
    }

    return status;
}

}  // namespace cubenet
