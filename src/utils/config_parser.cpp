// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/config_parser.h"

#include <boost/any.hpp>
#include <boost/filesystem.hpp>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/metrics/metrics.h"
#include "include/cubenet/utils/p2p_utils_struct.h"
#include "include/cubenet/utils/utils.h"

namespace bfs = boost::filesystem;

namespace cubenet {
/*
    "connection_options": {
        "heartbeat_interval": 3000,
        "connection_check_interval": 5000,
        "srtt_policy": 0,
        "max_priority": 3
    }
*/
bool ConfigParser::ParseConnectionOptions(const bp::ptree& p2p_root, ConnectionOptions& connection_options) {
    try {
        CUBE_LOG_INFO("begin parse connection_options");
        cubenet::Properties prop;
        auto connection_root_op = p2p_root.get_child_optional("connection_options");
        if (!connection_root_op) {
            CUBE_LOG_WARN("connection_options not found, using default value");
        } else {
            auto connection_root = connection_root_op.get();
            if (connection_root.get_optional<uint32_t>("heartbeat_interval")) {
                connection_options.heartbeat_interval_ = connection_root.get<uint32_t>("heartbeat_interval");
            }
            if (connection_root.get_optional<uint32_t>("heartbeat_lost_count")) {
                connection_options.heartbeat_lost_count_ = connection_root.get<uint32_t>("heartbeat_lost_count");
            }
            if (connection_root.get_optional<uint32_t>("connection_check_interval")) {
                connection_options.connection_check_interval_ =
                    connection_root.get<uint32_t>("connection_check_interval");
            }
            if (connection_root.get_optional<uint32_t>("max_connect_retry_count")) {
                connection_options.max_connect_retry_count_ = connection_root.get<uint32_t>("max_connect_retry_count");
            }
            if (connection_root.get_optional<uint32_t>("check_srtt_interval")) {
                connection_options.check_srtt_interval_ = connection_root.get<uint32_t>("check_srtt_interval");
            }
            if (connection_root.get_optional<uint8_t>("srtt_policy")) {
                connection_options.srtt_policy_ = connection_root.get<uint8_t>("srtt_policy");
            }
            if (connection_root.get_optional<uint32_t>("metric_network_interval")) {
                connection_options.metirc_network_interval_ = connection_root.get<uint32_t>("metric_network_interval");
            }

            auto version_root_op = connection_root.get_child_optional("version");
            if (version_root_op) {
                auto version_root = version_root_op.get();
                if (version_root.get_optional<std::string>("app_version")) {
                    connection_options.version_info_.app_version_ = version_root.get<std::string>("app_version");
                }
                if (version_root.get_optional<uint32_t>("spec_version")) {
                    connection_options.version_info_.spec_version_ = version_root.get<uint32_t>("spec_version");
                }
            }

            auto zombiess_root_op = connection_root.get_child_optional("zombiesession_options");
            if (zombiess_root_op) {
                auto zombiess_root = zombiess_root_op.get();
                if (zombiess_root.get_optional<uint32_t>("zombie_action")) {
                    uint32_t zombie_action = zombiess_root.get<uint32_t>("zombie_action");
                    if (uint32_t(ZombieAction::kDsiabled) == zombie_action) {
                        connection_options.zombie_session_options_.zombie_action_ = ZombieAction::kDsiabled;
                    } else if (uint32_t(ZombieAction::kOnlyStat) == zombie_action) {
                        connection_options.zombie_session_options_.zombie_action_ = ZombieAction::kOnlyStat;
                    } else if (uint32_t(ZombieAction::kStatAndClean) == zombie_action) {
                        connection_options.zombie_session_options_.zombie_action_ = ZombieAction::kStatAndClean;
                    } else {
                        // for default
                        connection_options.zombie_session_options_.zombie_action_ = ZombieAction::kDsiabled;
                    }
                }
                if (zombiess_root.get_optional<uint32_t>("max_session_idle_time")) {
                    connection_options.zombie_session_options_.max_session_idle_time_ =
                        zombiess_root.get<uint32_t>("max_session_idle_time");
                }
                if (zombiess_root.get_optional<uint32_t>("all_stat_session_check_interval")) {
                    connection_options.zombie_session_options_.all_stat_session_check_interval_ =
                        zombiess_root.get<uint32_t>("all_stat_session_check_interval");
                }
            }

            if (connection_root.get_optional<bool>("enable_dropnode")) {
                connection_options.enable_dropnode = connection_root.get<bool>("enable_dropnode");
            }
            if (connection_root.get_optional<uint32_t>("max_priority")) {
                uint32_t max_priority = connection_root.get<uint32_t>("max_priority");
                if (max_priority > uint32_t(NetworkPriority::kLEVEL3)) {
                    connection_options.max_priority_ = NetworkPriority::kLEVEL3;
                } else {
                    connection_options.max_priority_ = NetworkPriority(max_priority);
                }
            }
            if (connection_root.get_optional<uint32_t>("black_list_expire_time")) {
                connection_options.black_list_expire_time_ = connection_root.get<uint32_t>("black_list_expire_time");
            }
            if (connection_root.get_optional<bool>("prefer_keep_connect_seeds")) {
                connection_options.prefer_keep_connect_seeds_ = connection_root.get<bool>("prefer_keep_connect_seeds");
            }
            if (connection_root.get_optional<uint32_t>("max_find_node_ip_cnt")) {
                connection_options.max_find_node_ip_cnt_ = connection_root.get<uint32_t>("max_find_node_ip_cnt");
            }

            if (connection_root.get_optional<uint32_t>("get_remote_ip_from_connection")) {
                uint32_t value = connection_root.get<uint32_t>("get_remote_ip_from_connection");
                if (value == uint32_t(GetIpFromConnection::kGetIpFromConnectionClose)) {
                    connection_options.get_remote_ip_from_connection_ = GetIpFromConnection::kGetIpFromConnectionClose;
                } else if (value == uint32_t(GetIpFromConnection::kGetIpFromConnectionOn)) {
                    connection_options.get_remote_ip_from_connection_ = GetIpFromConnection::kGetIpFromConnectionOn;
                } else {
                    // for now, if set not 0 or 1, then close
                    connection_options.get_remote_ip_from_connection_ = GetIpFromConnection::kGetIpFromConnectionClose;
                }
            }
            if (connection_root.get_optional<uint32_t>("ignore_seeds")) {
                uint32_t value = connection_root.get<uint32_t>("ignore_seeds");
                if (value == uint32_t(IgnoreSeeds::kIgnoreNothing)) {
                    connection_options.ignore_seeds_ = IgnoreSeeds::kIgnoreNothing;
                } else if (value == uint32_t(IgnoreSeeds::kIgnoreSeedsFromApp)) {
                    connection_options.ignore_seeds_ = IgnoreSeeds::kIgnoreSeedsFromApp;
                } else if (value == uint32_t(IgnoreSeeds::kIgnoreSeedsFromConfig)) {
                    connection_options.ignore_seeds_ = IgnoreSeeds::kIgnoreSeedsFromConfig;
                } else {
                    // for now, if set not 0 or 1, then ignore nothing
                    connection_options.ignore_seeds_ = IgnoreSeeds::kIgnoreNothing;
                }
            }

            // get blacklists

            auto op_blacklists_root = connection_root.get_child_optional("blacklists");
            if (op_blacklists_root) {
                auto blacklists_root = op_blacklists_root.get();
                for (const auto& item : blacklists_root) {
                    // Array element is a ptree node, key is empty (""), value is a string
                    std::string hex_nid = item.second.get_value<std::string>();
                    auto nid = HexDecode(hex_nid);
                    if (nid.empty()) {
                        continue;
                    }
                    connection_options.blacklists_.insert(nid);
                }
            }

            if (connection_root.get_optional<bool>("network_access_verify")) {
                connection_options.network_access_verify_ = connection_root.get<bool>("network_access_verify");
            }

            if (connection_root.get_optional<uint32_t>("max_client_connection_size")) {
                connection_options.max_client_connection_size_ =
                    connection_root.get<uint32_t>("max_client_connection_size");
            }
            if (connection_root.get_optional<uint32_t>("max_server_connection_size")) {
                connection_options.max_server_connection_size_ =
                    connection_root.get<uint32_t>("max_server_connection_size");
            }
            if (connection_root.get_optional<uint32_t>("max_connection_factor")) {
                connection_options.max_connection_factor_ = connection_root.get<uint32_t>("max_connection_factor");
            }
        }

        CUBE_LOG_INFO(
            "connection_options parse config success. heartbeat_interval %u, connection_check_interval %u, "
            "srtt_policy %u",
            connection_options.heartbeat_interval_,
            connection_options.connection_check_interval_,
            connection_options.srtt_policy_);
        return true;

    } catch (std::exception& e) {
        CUBE_LOG_ERROR("connection_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}


/*
bool ConfigParser::ParseMetricsOptions(const bp::ptree& cubenet_root, cubenet::Properties& prop) {
    try {
        CUBE_LOG_INFO("begin parse metrics_options");
        auto metrics_root_op = cubenet_root.get_child_optional("metrics");
        if (!metrics_root_op) {
            prop.SetProperty("property.cetina.job_name", DEFAULT_METRIC_JOB_NAME);
            prop.SetProperty("property.cetina.remote_host", DEFAULT_METRIC_REMOTE_HOST);
            prop.SetProperty("property.cetina.enable", DEFAULT_METRIC_ENABLE);
            CUBE_LOG_INFO("metric_options not found, using default value");
        } else {
            auto metrics_root = metrics_root_op.get();
            if (metrics_root.get_optional<std::string>("cetina_job_name")) {
                prop.SetProperty("property.cetina.job_name", metrics_root.get<std::string>("cetina_job_name"));
            }
            if (metrics_root.get_optional<std::string>("cetina_remote_host")) {
                prop.SetProperty("property.cetina.remote_host", metrics_root.get<std::string>("cetina_remote_host"));
            }
            if (metrics_root.get_optional<std::string>("cetina_enable")) {
                prop.SetProperty("property.cetina.enable", metrics_root.get<std::string>("cetina_enable"));
            }
        }

        auto p2p_root_op = cubenet_root.get_child_optional("p2p");
        if (p2p_root_op) {
            auto p2p_root = p2p_root_op.get();
            auto host_root = p2p_root.get_child_optional("host");
            if (host_root) {
                std::string myhost("");
                for (auto h : host_root.get()) {
                    auto item = h.second;

                    std::string ip = "";
                    uint16_t port = 0;

                    if (auto ip_optional = item.get_optional<std::string>("ip")) {
                        ip = *ip_optional;
                    } else {
                        ip = DEFAULT_HOST_IP;
                    }

                    if (auto port_optional = item.get_optional<uint16_t>("port")) {
                        port = *port_optional;
                    } else {
                        port = DEFAULT_HOST_PORT;
                    }

                    if (!ip.empty()) {
                        myhost = ip;
                        if (myhost == "0.0.0.0") {
                            auto local_ip = Metrics::GetLocalIP();
                            if (!local_ip.empty()) {
                                myhost = local_ip;
                            }
                        }
                    }
                    myhost = myhost + ":" + std::to_string(port);
                    if (!myhost.empty()) {
                        break;
                    }
                }
                prop.SetProperty("property.cetina.instance_name", myhost);
            }
        }
        CUBE_LOG_INFO("metrics_options parse config success");
        prop.Dump();
        return true;

    } catch (std::exception& e) {
        CUBE_LOG_ERROR("metrics_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}
*/

bool ConfigParser::ParseMetricsOptions(const bp::ptree& cubenet_root, MetricsOptions& metrics_options) {
    try {
        CUBE_LOG_INFO("begin parse metrics_options");
        auto metrics_root_op = cubenet_root.get_child_optional("metrics");
        if (metrics_root_op) {
            auto metrics_root = metrics_root_op.get();
            if (metrics_root.get_optional<bool>("cetina_enable")) {
                metrics_options.cetina_enable_ = metrics_root.get<bool>("cetina_enable");
            }
            if (metrics_root.get_optional<std::string>("cetina_job_name")) {
                metrics_options.cetina_job_name_ = metrics_root.get<std::string>("cetina_job_name");
            }
            if (metrics_root.get_optional<std::string>("cetina_remote_host")) {
                metrics_options.cetina_remote_host_ = metrics_root.get<std::string>("cetina_remote_host");
            }
            if (metrics_root.get_optional<uint16_t>("cetina_remote_port")) {
                metrics_options.cetina_remote_port_ = metrics_root.get<uint16_t>("cetina_remote_port");
            }
            if (metrics_root.get_optional<uint64_t>("cetina_push_interval_ms")) {
                metrics_options.cetina_push_interval_ms_ = metrics_root.get<uint64_t>("cetina_push_interval_ms");
            }
            if (metrics_root.get_optional<bool>("cetina_monitor_process")) {
                metrics_options.cetina_monitor_process_ = metrics_root.get<bool>("cetina_monitor_process");
            }
        }

        auto p2p_root_op = cubenet_root.get_child_optional("p2p");
        if (p2p_root_op) {
            auto p2p_root = p2p_root_op.get();
            auto host_root = p2p_root.get_child_optional("host");
            if (host_root) {
                std::string myhost("");
                for (auto h : host_root.get()) {
                    auto item = h.second;

                    std::string ip = "";
                    uint16_t port = 0;

                    if (auto ip_optional = item.get_optional<std::string>("ip")) {
                        ip = *ip_optional;
                    } else {
                        ip = DEFAULT_HOST_IP;
                    }

                    if (auto port_optional = item.get_optional<uint16_t>("port")) {
                        port = *port_optional;
                    } else {
                        port = DEFAULT_HOST_PORT;
                    }

                    if (!ip.empty()) {
                        myhost = ip;
                        if (myhost == "0.0.0.0") {
                            auto local_ip = Metrics::GetLocalIP();
                            if (!local_ip.empty()) {
                                myhost = local_ip;
                            }
                        }
                    }
                    myhost = myhost + ":" + std::to_string(port);
                    if (!myhost.empty()) {
                        break;
                    }
                }
                metrics_options.cetina_instance_name_ = myhost;
            }
        }
        CUBE_LOG_INFO("metrics_options parse config success");
        return true;

    } catch (std::exception& e) {
        CUBE_LOG_ERROR("metrics_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseRoutingOptions(const bp::ptree& p2p_root, RoutingOptions& routing_options) {
    try {
        CUBE_LOG_INFO("begin parse routing_options");
        auto op_routing_options_root = p2p_root.get_child_optional("routing_options");
        if (!op_routing_options_root) {
            routing_options = RoutingOptions();
            CUBE_LOG_INFO("routing_options: using default value");
            return true;
        }

        auto routing_options_root = op_routing_options_root.get();
        if (routing_options_root.get_optional<std::string>("mesh")) {
            auto mesh_type = routing_options_root.get<std::string>("mesh");
            if (mesh_type == "full") {
                routing_options.p2p_mesh_type_ = kFullMesh;
            }
            // invalid mesh_type or empty mesh_type or 'partial' mesh type is partial type as default
        }
        if (routing_options_root.get_optional<uint32_t>("bootstrap_interval")) {
            routing_options.bootstrap_interval_ = routing_options_root.get<uint32_t>("bootstrap_interval");
        }
        if (routing_options_root.get_optional<uint32_t>("findnode_interval")) {
            routing_options.findnode_interval_ = routing_options_root.get<uint32_t>("findnode_interval");
        }
        if (routing_options_root.get_optional<uint32_t>("find_node_policy")) {
            auto find_node_policy = routing_options_root.get<uint32_t>("find_node_policy");
            if (find_node_policy == uint32_t(kFindNodeClose)) {
                routing_options.find_node_policy_ = kFindNodeClose;
            } else if (find_node_policy == uint32_t(kFindNodeNormal)) {
                routing_options.find_node_policy_ = kFindNodeNormal;
            } else if (find_node_policy == uint32_t(kFindNodeLimitSize)) {
                routing_options.find_node_policy_ = kFindNodeLimitSize;
            } else {
                routing_options.find_node_policy_ = kFindNodeNormal;
            }
        }
        if (routing_options_root.get_optional<uint32_t>("findnode_limit_size")) {
            routing_options.findnode_limit_size_ = routing_options_root.get<uint32_t>("findnode_limit_size");
        }
        if (routing_options_root.get_optional<uint32_t>("pingnode_interval")) {
            routing_options.pingnode_interval_ = routing_options_root.get<uint32_t>("pingnode_interval");
        }
        if (routing_options_root.get_optional<uint32_t>("pingnode_begin_wait")) {
            routing_options.pingnode_begin_wait_ = routing_options_root.get<uint32_t>("pingnode_begin_wait");
        }
        if (routing_options_root.get_optional<uint32_t>("pingnode_wait_max_cnt")) {
            routing_options.pingnode_wait_max_cnt_ = routing_options_root.get<uint32_t>("pingnode_wait_max_cnt");
        }
        if (routing_options_root.get_optional<uint32_t>("routing_exchange_interval")) {
            routing_options.routing_exchange_interval_ =
                routing_options_root.get<uint32_t>("routing_exchange_interval");
        }
        if (routing_options_root.get_optional<uint32_t>("routing_check_dijkstra_interval")) {
            routing_options.routing_check_dijkstra_interval_ =
                routing_options_root.get<uint32_t>("routing_check_dijkstra_interval");
        }
        if (routing_options_root.get_optional<uint32_t>("routing_calculate_interval")) {
            routing_options.routing_calculate_interval_ =
                routing_options_root.get<uint32_t>("routing_calculate_interval");
        }
        if (routing_options_root.get_optional<uint32_t>("max_in_degree_nodes")) {
            routing_options.max_in_degree_nodes_ = routing_options_root.get<uint32_t>("max_in_degree_nodes");
        }
        if (routing_options_root.get_optional<uint32_t>("max_out_degree_nodes")) {
            routing_options.max_out_degree_nodes_ = routing_options_root.get<uint32_t>("max_out_degree_nodes");
        }
        if (routing_options_root.get_optional<uint32_t>("find_nodes_step_size")) {
            routing_options.find_nodes_step_size_ = routing_options_root.get<uint32_t>("find_nodes_step_size");
        }
        if (routing_options_root.get_optional<uint32_t>("update_endpoint_node_size")) {
            routing_options.update_endpoint_node_size_ =
                routing_options_root.get<uint32_t>("update_endpoint_node_size");
        }
        if (routing_options_root.get_optional<uint32_t>("boot_max_nodes")) {
            routing_options.boot_max_nodes_ = routing_options_root.get<uint32_t>("boot_max_nodes");
        }
        if (routing_options_root.get_optional<uint32_t>("max_hop_num")) {
            routing_options.max_hop_num_ = routing_options_root.get<uint32_t>("max_hop_num");
        }
        if (routing_options_root.get_optional<uint32_t>("repeated_value")) {
            routing_options.repeated_value_ = routing_options_root.get<uint32_t>("repeated_value");
        }
        if (routing_options_root.get_optional<uint32_t>("neighbor_check_interval")) {
            routing_options.neighbor_check_interval_ = routing_options_root.get<uint32_t>("neighbor_check_interval");
        }
        if (routing_options_root.get_optional<uint32_t>("neighbor_check_expire_time")) {
            routing_options.neighbor_check_expire_time_ =
                routing_options_root.get<uint32_t>("neighbor_check_expire_time");
        }
        CUBE_LOG_INFO("routing_options parse config success");
        return true;

    } catch (std::exception& e) {
        CUBE_LOG_ERROR("routing_options parse config failed, catch exception:%s", e.what());
        return false;
    }
    return true;
}

bool ConfigParser::ParseBroadcastOptions(const bp::ptree& p2p_root, BroadcastOptions& broadcast_options) {
    try {
        CUBE_LOG_INFO("begin parse broadcast_options");
        auto op_broadcast_options_root = p2p_root.get_child_optional("broadcast_options");
        if (!op_broadcast_options_root) {
            broadcast_options = BroadcastOptions();
            CUBE_LOG_INFO("broadcast_options: using default value");
            return true;
        }

        auto broadcast_options_root = op_broadcast_options_root.get();
        if (broadcast_options_root.get_optional<std::string>("strategy")) {
            auto strategy = broadcast_options_root.get<std::string>("strategy");
            if (strategy == "spt") {
                broadcast_options.type_ = kGossipShortestPathTree;
                // load spt field
                auto op_spt_root = broadcast_options_root.get_child_optional("spt");
                if (op_spt_root) {
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "bfs1") {
                broadcast_options.type_ = kGossipBfs1PathTree;
                // load spt field
                auto op_spt_root = broadcast_options_root.get_child_optional("bfs1");
                if (op_spt_root) {
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "bfs2") {
                broadcast_options.type_ = kGossipBfs2PathTree;
                // load spt field
                auto op_spt_root = broadcast_options_root.get_child_optional("bfs2");
                if (op_spt_root) {
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "bfs3") {
                broadcast_options.type_ = kGossipBfs3PathTree;
                // load spt field
                auto op_spt_root = broadcast_options_root.get_child_optional("bfs3");
                if (op_spt_root) {
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "sptbfs") {
                broadcast_options.type_ = kGossipShortestBfsPathTree;
                // load spt field
                auto op_spt_root = broadcast_options_root.get_child_optional("sptbfs");
                if (op_spt_root) {
                    // set and load some fileds
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "simple") {
                broadcast_options.type_ = kGossipSimple;
                // load simple field
                auto op_simple_root = broadcast_options_root.get_child_optional("simple");
                if (op_simple_root) {
                    auto simple_root = op_simple_root.get();
                    if (simple_root.get_optional<uint32_t>("next_relay_num")) {
                        broadcast_options.simple_broadcast_.next_relay_num_ =
                            simple_root.get<uint32_t>("next_relay_num");
                    }
                    if (simple_root.get_optional<uint32_t>("bloom_filter_element_num")) {
                        broadcast_options.simple_broadcast_.bloom_filter_element_num_ =
                            simple_root.get<uint32_t>("bloom_filter_element_num");
                    }
                    if (simple_root.get_optional<double>("bloom_filter_false_positive_rate")) {
                        broadcast_options.simple_broadcast_.bloom_filter_false_positive_rate_ =
                            simple_root.get<double>("bloom_filter_false_positive_rate");
                    }
                }
            } else {
                CUBE_LOG_WARN("broadcast_options invalid stategy %s", strategy.c_str());
            }
        }  // end if (broadcast_options_root.get_optional<std::string>("strategy"))

        // load multilayer multicast field
        auto op_multicast_root = broadcast_options_root.get_child_optional("multicast");
        if (op_multicast_root) {
            auto multicast_root = op_multicast_root.get();
            if (multicast_root.get_optional<uint32_t>("relay_repeat_count")) {
                broadcast_options.mul_multicast_.relay_repeat_count_ =
                    multicast_root.get<uint32_t>("relay_repeat_count");
                CUBE_LOG_INFO("broadcast_options.multicast.relay_repeat_count:%u",
                              broadcast_options.mul_multicast_.relay_repeat_count_);
            }
        }

        CUBE_LOG_INFO("broadcast_options parse config success");
        return true;

    } catch (std::exception& e) {
        CUBE_LOG_ERROR("broadcast_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseUnicastOptions(const bp::ptree& p2p_root, UnicastOptions& unicast_options) {
    try {
        CUBE_LOG_INFO("begin parse unicast_options");
        auto op_unicast_options_root = p2p_root.get_child_optional("unicast_options");
        if (!op_unicast_options_root) {
            unicast_options = UnicastOptions();
            CUBE_LOG_INFO("unicast_options: using default value");
            return true;
        }

        auto unicast_options_root = op_unicast_options_root.get();
        if (unicast_options_root.get_optional<std::string>("strategy")) {
            auto strategy = unicast_options_root.get<std::string>("strategy");
            if (strategy == "spt") {
                unicast_options.type_ = kUnicastShortestPathTree;
                // load spt field
                auto op_spt_root = unicast_options_root.get_child_optional("spt");
                if (op_spt_root) {
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "bfs1") {
                unicast_options.type_ = kUnicastBfs1PathTree;
                // load spt field
                auto op_spt_root = unicast_options_root.get_child_optional("bfs1");
                if (op_spt_root) {
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "bfs2") {
                unicast_options.type_ = kUnicastBfs2PathTree;
                // load spt field
                auto op_spt_root = unicast_options_root.get_child_optional("bfs2");
                if (op_spt_root) {
                    // set and load some fileds
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "bfs3") {
                unicast_options.type_ = kUnicastBfs3PathTree;
                // load spt field
                auto op_spt_root = unicast_options_root.get_child_optional("bfs3");
                if (op_spt_root) {
                    // auto spt_root = op_spt_root.get();
                }
            } else if (strategy == "sptbfs") {
                unicast_options.type_ = kUnicastShortestBfsPathTree;
                // load spt field
                auto op_spt_root = unicast_options_root.get_child_optional("sptbfs");
                if (op_spt_root) {
                    // auto spt_root = op_spt_root.get();
                }
            } else {
                CUBE_LOG_WARN("Invalid unicast_options.stategy %s", strategy.c_str());
            }
        }  // end if (unicast_options.get_optional<std::string>("strategy"))

        CUBE_LOG_INFO("unicast_options parse config success");
        return true;

    } catch (std::exception& e) {
        CUBE_LOG_ERROR("unicast_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseMemoryOptions(const bp::ptree& p2p_root, MemoryOptions& memory_options) {
    try {
        CUBE_LOG_INFO("begin parse memory_options");
        auto memory_root_op = p2p_root.get_child_optional("memory_options");
        if (!memory_root_op) {
            CUBE_LOG_ERROR("memory_options not found, using default value");
            // default no memory_options in config
            return true;
        }

        auto memory_root = memory_root_op.get();
        if (memory_root.get_optional<uint64_t>("max_mem_limit")) {
            memory_options.max_mem_limit_ = memory_root.get<uint64_t>("max_mem_limit");
        }
        if (memory_root.get_optional<uint32_t>("min_one_channel_mem_limit")) {
            memory_options.min_one_channel_mem_limit_ = memory_root.get<uint32_t>("min_one_channel_mem_limit");
        }
        if (memory_root.get_optional<uint32_t>("min_one_channel_mem_limit_step_percentage")) {
            // [50, 100)
            memory_options.min_one_channel_mem_limit_step_percentage_ =
                memory_root.get<uint32_t>("min_one_channel_mem_limit_step_percentage");
            if (memory_options.min_one_channel_mem_limit_step_percentage_ < 50) {
                memory_options.min_one_channel_mem_limit_step_percentage_ = 50;
            } else if (memory_options.min_one_channel_mem_limit_step_percentage_ > 99) {
                memory_options.min_one_channel_mem_limit_step_percentage_ = 99;
            }
            CUBE_LOG_INFO("memory_options set min_one_channel_mem_limit_step_percentage_:%u",
                          memory_options.min_one_channel_mem_limit_step_percentage_);
        }

        if (memory_root.get_optional<uint32_t>("read_mem_limit_percentage")) {
            // [1, 90]
            memory_options.read_mem_limit_percentage_ = memory_root.get<uint32_t>("read_mem_limit_percentage");
            if (memory_options.read_mem_limit_percentage_ < 1) {
                memory_options.read_mem_limit_percentage_ = 1;
            } else if (memory_options.read_mem_limit_percentage_ > 90) {
                memory_options.read_mem_limit_percentage_ = 90;
            }
            CUBE_LOG_INFO("memory_options set read_mem_limit_percentage:%u", memory_options.read_mem_limit_percentage_);
        }

        return true;

    } catch (std::exception& e) {
        CUBE_LOG_ERROR("memory_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseAliveCheckOptions(const bp::ptree& p2p_root, AliveCheckOptions& alive_check_options) {
    try {
        CUBE_LOG_INFO("begin parse alive_check_options");
        auto alive_root_op = p2p_root.get_child_optional("alive_check_options");
        if (!alive_root_op) {
            CUBE_LOG_DEBUG("alive_check_options not found, using default value");
            // default no alive_check_options in config
            return true;
        }

        auto alive_root = alive_root_op.get();
        if (alive_root.get_optional<uint32_t>("alive_check_interval")) {
            alive_check_options.alive_check_interval_ = alive_root.get<uint32_t>("alive_check_interval");
        }
        if (alive_root.get_optional<uint32_t>("deadlock_check")) {
            alive_check_options.deadlock_check_ = alive_root.get<uint32_t>("deadlock_check");
        }

        CUBE_LOG_INFO("alive_check_options parse config success");
        return true;
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("alive_check_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseExtraOptions(const bp::ptree& p2p_root, ExtraOptions& extra_options) {
    try {
        CUBE_LOG_INFO("begin parse extra_options");
        auto extra_root_op = p2p_root.get_child_optional("extra");
        if (!extra_root_op) {
            // invisible config
            return true;
        }

        auto extra_root = extra_root_op.get();
        if (extra_root.get_optional<bool>("pubkey_nid_verify")) {
            extra_options.pubkey_nid_verify_ = extra_root.get<bool>("pubkey_nid_verify");
        }

        CUBE_LOG_INFO("extra_options parse config success");
        return true;
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("extra_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseHostOptions(const bp::ptree& p2p_root, HostOptions& host_options, uint16_t tcp_port) {
    try {
        CUBE_LOG_INFO("begin parse host_options");
        auto op_host_root = p2p_root.get_child_optional("host");
        if (!op_host_root || op_host_root->empty()) {
            host_options = HostOptions{tcp_port};
            CUBE_LOG_INFO("host_options: using default: %s %s:%u",
                          DEFAULT_HOST_PROTOCOL.c_str(),
                          DEFAULT_HOST_IP.c_str(),
                          DEFAULT_HOST_PORT);
            return true;
        }

        // found host field
        // attention: this is important, maybe already contain default value
        host_options.addresses_.clear();

        auto make_ep_callback =
            [](const std::string& protocol_str, const std::string& ip, uint16_t port, NodeEndPoint& endpoint) -> bool {
            uint32_t address_type = AddressType::kIPV4;
            int ip_version = CheckIpVersion(ip.c_str());
            if (ip_version == 4) {
                address_type = AddressType::kIPV4;
            } else if (ip_version == 6) {
                address_type = AddressType::kIPV6;
            } else {
                address_type = AddressType::kDOMAIN;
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
                return false;
            }
            NodeEndPoint np{ip, port, protocol, address_type};
            endpoint = np;
            return true;
        };

        auto host_root = op_host_root.get();
        for (const auto& item : host_root) {
            HostNodeEndPoint host_ep;
            auto& host_info_root = item.second;
            std::string protocol_str = "";
            std::string ip1 = "";
            uint16_t port1 = 0;

            if (host_info_root.get_optional<std::string>("protocol")) {
                protocol_str = host_info_root.get<std::string>("protocol");
            } else {
                protocol_str = DEFAULT_HOST_PROTOCOL;
            }

            if (host_info_root.get_optional<std::string>("ip")) {
                ip1 = host_info_root.get<std::string>("ip");
            } else {
                ip1 = DEFAULT_HOST_IP;
            }

            if (host_info_root.get_optional<uint16_t>("port")) {
                port1 = host_info_root.get<uint16_t>("port");
            } else {
                port1 = DEFAULT_HOST_PORT;
            }
            // attention: use tcp_port high priority, then port from config
            if (tcp_port != 0) {
                port1 = tcp_port;
            }

            if (!make_ep_callback(protocol_str, ip1, port1, host_ep.local_address_)) {
                CUBE_LOG_ERROR("host_options parse config failed, invalid protocol:%s", protocol_str.c_str());
                continue;
            }
            CUBE_LOG_INFO("host_options: using from config: %s %s:%u", protocol_str.c_str(), ip1.c_str(), port1);

            std::vector<std::pair<std::string, uint16_t>> public_address;
            auto public_address_root_op = host_info_root.get_child_optional("public_address");
            if (public_address_root_op) {
                auto public_address_root = public_address_root_op.get();
                for (const auto& pitem : public_address_root) {
                    auto& pa_info_root = pitem.second;
                    auto public_ip = pa_info_root.get<std::string>("ip");
                    // if not set public port, then same as local port
                    uint16_t public_port = port1;
                    if (pa_info_root.count("port")) {
                        public_port = pa_info_root.get<uint16_t>("port");
                    }
                    host_ep.public_address_.emplace_back(public_ip, public_port);
                    CUBE_LOG_INFO("host_options add public_endpoint protocol:%s %s:%u",
                                  protocol_str.c_str(),
                                  public_ip.c_str(),
                                  public_port);
                }
            }

            bool repeated_port_or_protocol_flag = false;
            for (const auto& jtem : host_options.addresses_) {
                if (port1 == jtem.local_address_.port_) {
                    repeated_port_or_protocol_flag = true;
                    break;
                }
                if (host_ep.local_address_.protocol_ == jtem.local_address_.protocol_) {
                    repeated_port_or_protocol_flag = true;
                    break;
                }
            }
            if (repeated_port_or_protocol_flag) {
                CUBE_LOG_ERROR("host_options parse config failed, found repeated port:%u or protocol:%u",
                               port1,
                               host_ep.local_address_.protocol_);
                continue;
            }

            host_options.addresses_.push_back(host_ep);
        }  // end for (const auto& item : host_root) {

        if (host_options.addresses_.size() == 0) {
            host_options = HostOptions{tcp_port};
            CUBE_LOG_INFO("host_options: parse from config failed, using default: %s %s:%u",
                          DEFAULT_HOST_PROTOCOL.c_str(),
                          DEFAULT_HOST_IP.c_str(),
                          DEFAULT_HOST_PORT);
        }

        CUBE_LOG_INFO("host_options parse config success");
        return true;
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("host_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseSeedsOptions(const bp::ptree& p2p_root, SeedsOptions& seeds_options) {
    try {
        CUBE_LOG_INFO("begin parse seeds_options");
        auto op_seeds_root = p2p_root.get_child_optional("seeds");
        if (op_seeds_root) {
            auto seeds_root = op_seeds_root.get();
            for (auto it = seeds_root.begin(); it != seeds_root.end(); ++it) {
                auto& seed = it->second;
                auto hex_nid = seed.get<std::string>("nid");
                auto nid = HexDecode(hex_nid);
                auto ip = seed.get<std::string>("ip");
                auto port = seed.get<uint16_t>("port");
                auto protocol_str = seed.get<std::string>("protocol");

                uint32_t address_type = AddressType::kIPV4;
                int ip_version = CheckIpVersion(ip.c_str());
                if (ip_version == 4) {
                    address_type = AddressType::kIPV4;
                } else if (ip_version == 6) {
                    address_type = AddressType::kIPV6;
                } else {
                    address_type = AddressType::kDOMAIN;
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
                    CUBE_LOG_ERROR("seeds_option parse config failed, invalid protocol:%s", protocol_str.c_str());
                    continue;
                }

                seeds_options.seeds_.emplace_back(nid, ip, port, protocol, address_type);
            }  // end for (auto it = seeds_root.begin() ...)
        }  // end if (op_seeds_root)

        CUBE_LOG_INFO("seeds_options parse config success");
        return true;
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("seeds_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseAdminOptions(const bp::ptree& cubenet_root, AdminOptions& admin_options) {
    try {
        CUBE_LOG_INFO("begin parse admin_options");
        auto op_admin_root = cubenet_root.get_child_optional("admin");
        if (!op_admin_root) {
            admin_options.http_server_.emplace_back(DEFAULT_HTTP_SERVER_IP,
                                                    DEFAULT_HTTP_SERVER_PORT,
                                                    DEFAULT_HTTP_SERVER_STATUS);
            CUBE_LOG_INFO(
                "admin_options not found http_server, using default value, server_ip: %s, server_port: %u, status: %u",
                DEFAULT_HTTP_SERVER_IP.c_str(),
                DEFAULT_HTTP_SERVER_PORT,
                DEFAULT_HTTP_SERVER_STATUS);
            return true;
        }

        auto admin_root = op_admin_root.get();
        if (admin_root.count("permit_remote_debug")) {
            admin_options.permit_remote_debug_ = admin_root.get<bool>("permit_remote_debug");
        }
        if (admin_root.count("permit_remote_query")) {
            admin_options.permit_remote_query_ = admin_root.get<bool>("permit_remote_query");
        }

        // parse http_server config
        auto op_http_servers_root = admin_root.get_child_optional("http_server");

        if (!op_http_servers_root || op_http_servers_root->empty()) {
            admin_options.http_server_.emplace_back(DEFAULT_HTTP_SERVER_IP,
                                                    DEFAULT_HTTP_SERVER_PORT,
                                                    DEFAULT_HTTP_SERVER_STATUS);
            CUBE_LOG_INFO(
                "admin_options not found http_server, using default value, server_ip: %s, server_port: %u, status: %u",
                DEFAULT_HTTP_SERVER_IP.c_str(),
                DEFAULT_HTTP_SERVER_PORT,
                DEFAULT_HTTP_SERVER_STATUS);
        } else {
            auto http_servers_root = op_http_servers_root.get();
            bool use_default_flag = false;
            for (auto it = http_servers_root.begin(); it != http_servers_root.end(); ++it) {
                auto http_server_item_root = it->second;
                HttpServerInfo http_server_info;

                auto op_status = http_server_item_root.get_optional<bool>("status");
                if (!op_status) {
                    if (!DEFAULT_HTTP_SERVER_STATUS) {
                        // not exist, and default status is false
                        continue;
                    }
                } else {
                    if (!op_status.get()) {
                        // exist and status == false
                        continue;
                    }
                }
                http_server_info.status_ = true;

                // not exist or status == true; not exist then use default value status == true
                auto op_server_ip = http_server_item_root.get_optional<std::string>("server_ip");
                if (!op_server_ip) {
                    http_server_info.server_ip_ = DEFAULT_HTTP_SERVER_IP;
                } else {
                    http_server_info.server_ip_ = op_server_ip.get();
                }

                auto op_server_port = http_server_item_root.get_optional<uint16_t>("server_port");
                if (!op_server_port) {
                    http_server_info.server_port_ = DEFAULT_HTTP_SERVER_PORT;
                    use_default_flag = true;
                } else {
                    http_server_info.server_port_ = op_server_port.get();
                }

                // optional for http; required for https
                auto op_server_cert = http_server_item_root.get_optional<std::string>("server_cert");
                if (op_server_cert) {
                    http_server_info.server_cert_ = op_server_cert.get();
                }

                // optional for http; required for https
                auto op_server_key = http_server_item_root.get_optional<std::string>("server_key");
                if (op_server_key) {
                    http_server_info.server_key_ = op_server_key.get();
                }
                if (!http_server_info.server_cert_.empty() && !http_server_info.server_key_.empty()) {
                    http_server_info.protocol_ = HTTPS_PROTOCOL;
                } else {
                    http_server_info.protocol_ = HTTP_PROTOCOL;
                }
                admin_options.http_server_.push_back(http_server_info);

                CUBE_LOG_INFO(
                    "admin_options add http_server server_ip:%s "
                    "server_port:%u server_cert:%s server_key:%s",
                    http_server_info.server_ip_.c_str(),
                    http_server_info.server_port_,
                    http_server_info.server_cert_.c_str(),
                    http_server_info.server_key_.c_str());
                if (use_default_flag) {
                    // why? if using default value, only one ip:port is enough
                    break;
                }
            }  // end if (auto it = http_servers_root.begin()...)
        }  // end if (!op_http_servers_root || op_http_servers_root->empty()) else {}

        auto op_cube_data_root = admin_root.get_child_optional("cube_data_server");
        do {
            if (!op_cube_data_root) {
                break;
            }
            auto cube_data_root = op_cube_data_root.get();

            auto op_status = cube_data_root.get_optional<bool>("status");
            if (!op_status) {
                if (!DEFAULT_CUBE_DATA_HTTP_SERVER_STATUS) {
                    // not exist, and default status is false
                    break;
                }
            } else {
                if (!op_status.get()) {
                    // exist and status == false
                    break;
                }
            }
            admin_options.cube_data_server_.status_ = true;

            auto op_ip = cube_data_root.get_optional<std::string>("ip");
            if (!op_ip) {
                admin_options.cube_data_server_.server_ip_ = DEFAULT_HTTP_SERVER_IP;
            } else {
                admin_options.cube_data_server_.server_ip_ = op_ip.get();
            }

            auto op_port = cube_data_root.get_optional<std::string>("port");
            if (!op_port) {
                admin_options.cube_data_server_.server_port_ = DEFAULT_CUBE_DATA_HTTP_SERVER_PORT;
            } else {
                admin_options.cube_data_server_.server_port_ = DEFAULT_CUBE_DATA_HTTP_SERVER_STATUS;
            }

        } while (0);

        CUBE_LOG_INFO("admin_options parse config success");
        return true;
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("admin_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseCubeNetP2pOptions(const bp::ptree& config_root,
                                          CubenetOptions& cubenet_options,
                                          const ConfigParserGivenFields& given_fields) {
    // handle default values
    if ((given_fields.nid_.size() > 0) && (given_fields.nid_.size() != NID_SIZE)) {
        CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed, api parameter nid must be %u length binary string",
                       NID_SIZE);
        return false;
    }
    cubenet_options.nid_ = given_fields.nid_;

    if (!given_fields.private_key_file_.empty() && !given_fields.key_passwd_.empty()) {
        cubenet_options.private_key_file_ = given_fields.private_key_file_;
        cubenet_options.key_passwd_ = given_fields.key_passwd_;
    } else if (!given_fields.private_key_content_.empty() && !given_fields.key_passwd_.empty()) {
        // write temp key file
        std::string temp_key_file_path = GetCurrentWorkingDir() + TEMP_KEY_FILE_NAME;

        try {
            // Write to file
            std::ofstream tempFile(temp_key_file_path.c_str(), std::ios::out | std::ios::binary);
            if (!tempFile.is_open()) {
                CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed, opening temp file:%s failed",
                               temp_key_file_path.c_str());
                return false;
            }
            tempFile << given_fields.private_key_content_;
            tempFile.close();
        } catch (const std::exception& e) {
            CUBE_LOG_ERROR(
                "ParseCubeNetP2pOptions parse config failed, opening temp file:%s failed, catch exception:%s",
                temp_key_file_path.c_str(),
                e.what());
            // Delete file
            if (std::remove(temp_key_file_path.c_str()) != 0) {
                CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed, deleting file:%s failed",
                               temp_key_file_path.c_str());
            }

            return false;
        }

        cubenet_options.private_key_file_ = temp_key_file_path;
        cubenet_options.key_passwd_ = given_fields.key_passwd_;
    }
    HostOptions ho{given_fields.tcp_port_};
    cubenet_options.host_options_ = ho;

    auto op_cubenet_root = config_root.get_child_optional("cubenet");
    if (!op_cubenet_root) {
        CUBE_LOG_INFO("ParseCubeNetP2pOptions ignore, no cubenet found, using default value");
        return true;
    }

    auto cubenet_root = op_cubenet_root.get();
    auto op_p2p_root = cubenet_root.get_child_optional("p2p");
    if (op_p2p_root) {
        auto p2p_root = op_p2p_root.get();

        // parse nid
        if (given_fields.nid_.empty()) {
            auto op_nid_root = p2p_root.get_optional<std::string>("nid");
            if (!op_nid_root) {
                CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed, no nid found");
                return false;
            }
            auto hex_nid = op_nid_root.get();
            if (hex_nid.size() != NID_SIZE * 2) {
                CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed, nid:%s must be %u length hex string",
                               hex_nid.c_str(),
                               NID_SIZE * 2);
                return false;
            }

            try {
                auto nid = HexDecode(hex_nid);
                cubenet_options.nid_ = nid;
            } catch (std::exception& e) {
                CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed, nid:%s must be %u length hex string",
                               hex_nid.c_str(),
                               NID_SIZE * 2);
                return false;
            }
        }
        if (cubenet_options.nid_.empty()) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed, nid is empty");
            return false;
        }

        auto host_options_result = ParseHostOptions(p2p_root, cubenet_options.host_options_, given_fields.tcp_port_);
        if (!host_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseHostOptions");
            return false;
        }

        auto seeds_options_result = ParseSeedsOptions(p2p_root, cubenet_options.seeds_options_);
        if (!seeds_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseSeedsOptions");
            return false;
        }

        auto op_private_key_file = p2p_root.get_optional<std::string>("private_key_file");
        auto op_key_passwd = p2p_root.get_optional<std::string>("key_passwd");
        if (op_private_key_file) {
            auto private_key_file = op_private_key_file.get();
            if (!private_key_file.empty()) {
                cubenet_options.private_key_file_ = p2p_root.get<std::string>("private_key_file");
            }
        }
        if (op_key_passwd) {
            auto key_passwd = op_key_passwd.get();
            if (!key_passwd.empty()) {
                cubenet_options.key_passwd_ = p2p_root.get<std::string>("key_passwd");
            }
        }

        // compress options for network channel
        if (p2p_root.count("enable_compress")) {
            cubenet_options.enable_compress_ = p2p_root.get<bool>("enable_compress");
            if (cubenet_options.enable_compress_) {
                if (p2p_root.count("compress_size_limit")) {
                    cubenet_options.compress_size_limit_ = p2p_root.get<uint32_t>("compress_size_limit");
                }
                if (p2p_root.count("compress_type")) {
                    auto compress_type_str = p2p_root.get<std::string>("compress_type");
                    std::transform(compress_type_str.begin(),
                                   compress_type_str.end(),
                                   compress_type_str.begin(),
                                   [](unsigned char c) {
                                       return std::tolower(c);
                                   });

                    cubenet_options.compress_type_ = compress_type_str;
                }
            }
        }  // end if (p2p_root.count("enable_compress"))

        if (p2p_root.count("connect_timeout")) {
            cubenet_options.connect_timeout_ = p2p_root.get<uint32_t>("connect_timeout");
        }

        if (p2p_root.count("max_message_size")) {
            cubenet_options.max_message_size_ = p2p_root.get<uint64_t>("max_message_size");
        }

        bool enable_noise = false;
        for (const auto& item : cubenet_options.host_options_.addresses_) {
            if (item.local_address_.protocol_ == NetworkType::kNOISETCP) {
                enable_noise = true;
                break;
            }
        }
        if (enable_noise) {
            auto noise_cipher_suite_root = p2p_root.get_child_optional("noise_cipher_suite");
            if (noise_cipher_suite_root) {
                if (noise_cipher_suite_root->count("dh") && noise_cipher_suite_root->count("hash")
                    && noise_cipher_suite_root->count("aead")) {
                    auto noise_cipher_suite = noise_cipher_suite_root->get<std::string>("dh") + "_"
                                              + noise_cipher_suite_root->get<std::string>("aead") + "_"
                                              + noise_cipher_suite_root->get<std::string>("hash");
                    cubenet_options.noise_cipher_suite_ = noise_cipher_suite;
                }
            }
        }

        if (p2p_root.get_child_optional("secret")) {
            auto p2p_secret_root = p2p_root.get_child("secret");
            if (p2p_secret_root.count("ca_cert_file") && p2p_secret_root.count("cert_file")
                && p2p_secret_root.count("key_file")) {
                auto ca_cert_file_str = p2p_secret_root.get<std::string>("ca_cert_file");
                auto cert_file_str = p2p_secret_root.get<std::string>("cert_file");
                auto key_file_str = p2p_secret_root.get<std::string>("key_file");

                // Extend the relative path into an absolute path
                bfs::path ca_cert_file = ca_cert_file_str;
                bfs::path cert_file = cert_file_str;
                bfs::path key_file = key_file_str;
                if (!ca_cert_file.is_absolute()) {
                    ca_cert_file_str = GetCurrentWorkingDir() + ca_cert_file_str;
                }
                if (!cert_file.is_absolute()) {
                    cert_file_str = GetCurrentWorkingDir() + cert_file_str;
                }
                if (!key_file.is_absolute()) {
                    key_file_str = GetCurrentWorkingDir() + key_file_str;
                }
                cubenet_options.secret_.ca_cert_file_ = ca_cert_file_str;
                cubenet_options.secret_.cert_file_ = cert_file_str;
                cubenet_options.secret_.key_file_ = key_file_str;
            }

            if (p2p_root.count("disable_tls_cert")) {
                cubenet_options.disable_tls_cert_ = p2p_root.get<bool>("disable_tls_cert");
            }
        }  // if (p2p_root.get_child_optional("secret"))

        auto op_loadcache_nodes_root = p2p_root.get_optional<bool>("loadcache_nodes");
        if (op_loadcache_nodes_root) {
            cubenet_options.loadcache_nodes_ = op_loadcache_nodes_root.get();
        }

        if (p2p_root.count("acceptor_thread_cnt") > 0) {
            cubenet_options.acceptor_thread_cnt_ = p2p_root.get<uint32_t>("acceptor_thread_cnt");
        }

        if (p2p_root.count("handler_thread_cnt") > 0) {
            cubenet_options.handler_thread_cnt_ = p2p_root.get<uint32_t>("handler_thread_cnt");
        }

        if (p2p_root.count("worker_thread_cnt") > 0) {
            cubenet_options.worker_thread_cnt_ = p2p_root.get<uint32_t>("worker_thread_cnt");
        }

        if (p2p_root.count("inner_worker_thread_cnt") > 0) {
            cubenet_options.inner_worker_thread_cnt_ = p2p_root.get<uint32_t>("inner_worker_thread_cnt");
        }

        auto memory_options_result = ParseMemoryOptions(p2p_root, cubenet_options.memory_options_);
        if (!memory_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseMemoryOptions");
            return false;
        }

        auto alive_check_options_result = ParseAliveCheckOptions(p2p_root, cubenet_options.alive_check_options_);
        if (!alive_check_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseAliveCheckOptions");
            return false;
        }

        auto routing_options_result = ParseRoutingOptions(p2p_root, cubenet_options.routing_options_);
        if (!routing_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseRoutingOptions");
            return false;
        }

        auto unicast_options_result = ParseUnicastOptions(p2p_root, cubenet_options.unicast_options_);
        if (!unicast_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseUnicastOptions");
            return false;
        }

        auto broadcast_options_result = ParseBroadcastOptions(p2p_root, cubenet_options.broadcast_options_);
        if (!broadcast_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseBroadcastOptions");
            return false;
        }

        auto connection_options_result = ParseConnectionOptions(p2p_root, cubenet_options.connection_options_);
        if (!connection_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseConnectionOptions");
            return false;
        }

        auto extra_options_result = ParseExtraOptions(p2p_root, cubenet_options.extra_options_);
        if (!extra_options_result) {
            CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseExtraOptions");
            return false;
        }

    }  // end if (op_p2p_root)

    auto admin_options_result = ParseAdminOptions(cubenet_root, cubenet_options.admin_options_);
    if (!admin_options_result) {
        CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseAdminOptions");
        return false;
    }

    auto metrics_options_result = ParseMetricsOptions(cubenet_root, cubenet_options.metrics_options_);
    if (!metrics_options_result) {
        CUBE_LOG_ERROR("ParseCubeNetP2pOptions parse config failed in ParseMetricsOptions");
        return false;
    }

    return true;
}

bool ConfigParser::ParseLightNetOptions(const bp::ptree& cubenet_root,
                                        LightNetOptions& lightnet_options,
                                        uint16_t http_port,
                                        uint16_t ws_port) {
    try {
        CUBE_LOG_INFO("begin parse lightnet_options");
        auto op_lightnet_root = cubenet_root.get_child_optional("lightnet");
        if (!op_lightnet_root) {
            uint16_t hport = http_port == 0 ? DEFAULT_LIGHTNET_HTTP_SERVER_PORT : http_port;
            lightnet_options.addresses_.emplace_back(DEFAULT_LIGHTNET_HTTP_SERVER_IP, hport, NetworkType::kHTTP);
            CUBE_LOG_INFO("lightnet_options not found, using default value");
            return true;
        }

        auto lightnet_root = op_lightnet_root.get();
        auto op_host_root = lightnet_root.get_child_optional("host");
        if (!op_host_root || op_host_root->empty()) {
            uint16_t hport = http_port == 0 ? DEFAULT_LIGHTNET_HTTP_SERVER_PORT : http_port;
            lightnet_options.addresses_.emplace_back(DEFAULT_LIGHTNET_HTTP_SERVER_IP, hport, NetworkType::kHTTP);
            CUBE_LOG_INFO("lightnet_options not found, using default value");
            return true;
        }
        auto host_root = op_host_root.get();

        // found host field

        auto make_ep_callback = [](const std::string& protocol_str,
                                   const std::string& ip,
                                   uint16_t port,
                                   uint32_t npflag,
                                   NodeEndPoint& endpoint) -> bool {
            uint32_t address_type = AddressType::kIPV4;
            int ip_version = CheckIpVersion(ip.c_str());
            if (ip_version == 4) {
                address_type = AddressType::kIPV4;
            } else if (ip_version == 6) {
                address_type = AddressType::kIPV6;
            } else {
                address_type = AddressType::kDOMAIN;
            }
            uint32_t protocol = NetworkType::kUNKNOW;
            if (protocol_str == "http") {
                protocol = NetworkType::kHTTP;
            } else if (protocol_str == "ws") {
                protocol = NetworkType::kWEBSOCKET;
            } else {
                return false;
            }
            if (npflag > 2 || npflag == 0) {
                npflag = 2;
            }

            NodeEndPoint np{ip, port, protocol, address_type, npflag};

            endpoint = np;
            return true;
        };

        for (const auto& item : host_root) {
            NodeEndPoint ep;
            auto& host_info_root = item.second;
            std::string protocol_str = "";
            std::string ip1 = "";
            uint16_t port1 = 0;

            if (host_info_root.get_optional<std::string>("protocol")) {
                protocol_str = host_info_root.get<std::string>("protocol");
            } else {
                protocol_str = DEFAULT_LIGHTNET_HOST_PROTOCOL;
            }

            if (host_info_root.get_optional<std::string>("ip")) {
                ip1 = host_info_root.get<std::string>("ip");
            } else {
                ip1 = DEFAULT_LIGHTNET_HTTP_SERVER_IP;
            }

            if (host_info_root.get_optional<uint16_t>("port")) {
                port1 = host_info_root.get<uint16_t>("port");
            } else {
                port1 = DEFAULT_LIGHTNET_HTTP_SERVER_PORT;
            }

            // attention: use http_port/ws_port high priority, then port from config
            if (protocol_str == "http") {
                if (http_port != 0) {
                    port1 = http_port;
                }
            } else if (protocol_str == "ws") {
                if (ws_port != 0) {
                    port1 = ws_port;
                }
            } else {
                CUBE_LOG_ERROR("lightnet_options found invalid protocol:%s", protocol_str.c_str());
                continue;
            }
            uint32_t npflag = 2;  // kOUTSERVICE
            if (host_info_root.get_optional<uint16_t>("npflag")) {
                npflag = host_info_root.get<uint16_t>("npflag");
            }

            if (!make_ep_callback(protocol_str, ip1, port1, npflag, ep)) {
                CUBE_LOG_ERROR("lightnet_options parse config failed, invalid protocol:%s", protocol_str.c_str());
                continue;
            }
            CUBE_LOG_INFO("lightnet_options: using from config: %s %s:%u", protocol_str.c_str(), ip1.c_str(), port1);
            bool repeated_port_flag = false;
            for (const auto& jtem : lightnet_options.addresses_) {
                if (port1 == jtem.port_) {
                    repeated_port_flag = true;
                    break;
                }
            }
            if (repeated_port_flag) {
                CUBE_LOG_ERROR("lightnet_options parse config failed, found repeated port:%u", port1);
                continue;
            }

            lightnet_options.addresses_.push_back(ep);
        }  // end for (const auto& item : host_root) {

        if (lightnet_options.addresses_.size() == 0) {
            CUBE_LOG_ERROR("lightnet_options parse config failed, get nothing endpoint");
            return false;
        }

        if (lightnet_root.get_optional<uint32_t>("acceptor_thread_cnt")) {
            lightnet_options.acceptor_thread_cnt_ = lightnet_root.get<uint32_t>("acceptor_thread_cnt");
        }
        if (lightnet_root.get_optional<uint32_t>("handler_thread_cnt")) {
            lightnet_options.handler_thread_cnt_ = lightnet_root.get<uint32_t>("handler_thread_cnt");
        }
        if (lightnet_root.get_optional<uint32_t>("worker_thread_cnt")) {
            lightnet_options.worker_thread_cnt_ = lightnet_root.get<uint32_t>("worker_thread_cnt");
        }
        if (lightnet_root.get_optional<uint32_t>("max_session_count")) {
            lightnet_options.max_session_count_ = lightnet_root.get<uint32_t>("max_session_count");
        }
        if (lightnet_root.get_optional<uint32_t>("client_max_size")) {
            lightnet_options.client_max_size_ = lightnet_root.get<uint32_t>("client_max_size");
        }
        if (lightnet_root.get_optional<uint32_t>("max_buffer_capacity")) {
            lightnet_options.max_buffer_capacity_ = lightnet_root.get<uint32_t>("max_buffer_capacity");
        }
        if (lightnet_root.get_optional<uint32_t>("keepalive_timeout")) {
            lightnet_options.keepalive_timeout_ = lightnet_root.get<uint32_t>("keepalive_timeout");
        }
        if (lightnet_root.get_optional<uint32_t>("request_timeout")) {
            lightnet_options.request_timeout_ = lightnet_root.get<uint32_t>("request_timeout");
        }

        CUBE_LOG_INFO("lightnet_options parse config success");
        return true;
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("lightnet_options parse config failed, catch exception:%s", e.what());
        return false;
    }

    return true;
}

bool ConfigParser::ParseCubeNetLightNetOptions(const bp::ptree& config_root,
                                               CubenetOptions& cubenet_options,
                                               const ConfigParserGivenFields& given_fields) {
    // handle default values
    auto& lightnet_options = cubenet_options.lightnet_options_;

    auto op_cubenet_root = config_root.get_child_optional("cubenet");
    if (!op_cubenet_root) {
        uint16_t hport = given_fields.http_port_ == 0 ? DEFAULT_LIGHTNET_HTTP_SERVER_PORT : given_fields.http_port_;
        lightnet_options.addresses_.emplace_back(DEFAULT_LIGHTNET_HTTP_SERVER_IP, hport, NetworkType::kHTTP);
        CUBE_LOG_INFO("ParseCubeNetLightNetOptions ignore, no cubenet found, using default value");
        return true;
    }

    auto cubenet_root = op_cubenet_root.get();
    auto lightnet_options_result = ParseLightNetOptions(cubenet_root,
                                                        cubenet_options.lightnet_options_,
                                                        given_fields.http_port_,
                                                        given_fields.ws_port_);
    if (!lightnet_options_result) {
        CUBE_LOG_ERROR("ParseCubeNetLightNetOptions parse config failed in ParseLightNetOptions");
        return false;
    }

    return true;
}

}  // namespace cubenet
