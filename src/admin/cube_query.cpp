// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/admin/cube_query.h"

#include <algorithm>
#include <thread>
#include <chrono>
#include <iomanip>

#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "include/cubenet/routing/neighbor_table_manager.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

// begin class CubeQuery

CubeQuery::CubeQuery(std::shared_ptr<CubeAlarmCenter> cube_alarm) { cube_alarm_ = cube_alarm; }

bool CubeQuery::Initialize(const P2pNetworkImplPtr& p2p_net) {
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }
    p2p_net_ = p2p_net;
    return true;
}

bool CubeQuery::Startup() { return true; }

bool CubeQuery::Shutdown() { return true; }

bool CubeQuery::TestWorkingOk() {
    CUBE_LOG_INFO("cube query testworkingok");
    return true;
}

bool CubeQuery::GetBootstrapSeeds(bp::ptree& res) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    bp::ptree info_root;
    auto cm_vec = p2p_net->connection_manager_wrapper_->GetAllConnectionManager();

    for (const auto& cm : cm_vec) {
        std::vector<NodeInfoPtr> boot_node_info;
        {  // check invalid node
            std::unique_lock<std::mutex> lock(cm->boot_seeds_mutex_);
            for (const auto& bs : cm->boot_seeds_) {
                if (bs.nid_.size() != NID_SIZE) {
                    continue;
                }
                auto node_info = std::make_shared<NodeInfo>();
                auto kad_key = std::make_shared<KadKey>();
                kad_key->xprefix_ = cm->host_node_info_->KadKey()->xprefix_;
                std::copy(bs.nid_.begin(), bs.nid_.end(), kad_key->nid_.nid_);
                node_info->SetXid(kad_key->Get());
                if (node_info->Xid() == cm->host_node_info_->Xid()) {
                    continue;
                }
                if (bs.endpoints_.empty()) {
                    continue;
                }
                node_info->SetEndpoints(bs.endpoints_);
                node_info->SetPubkey(bs.pubkey_);

                boot_node_info.push_back(node_info);
            }
        }
        const auto& all_nodes = boot_node_info;

        bp::ptree net_root;
        net_root.put("xid", HexEncode(cm->host_node_info_->Xid()));

        bp::ptree seeds_root;
        for (const auto& node : all_nodes) {
            bp::ptree node_root;
            node_root.put("nid", node->GetHexNid());
            node_root.put("pubkey", node->GetPubkey());
            bp::ptree endpoints_root;
            for (const auto& ep : node->GetEndpoints()) {
                bp::ptree ep_item_root;
                ep_item_root.put("ip", ep.ip_);
                ep_item_root.put("port", ep.port_);
                ep_item_root.put("protocol", ep.protocol_);

                endpoints_root.push_back(std::make_pair("", ep_item_root));
            }
            node_root.put_child("endpoints", endpoints_root);

            seeds_root.push_back(std::make_pair("", node_root));
        }  // end for (const auto& node : all_nodes)
        net_root.put_child("seeds", seeds_root);

        info_root.push_back(std::make_pair("", net_root));
    }  // end for (const auto& nt : neighbor_tables) {

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}

bool CubeQuery::GetHostNodeInfo(bp::ptree& res) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    bp::ptree info_root;
    auto neighbor_tables = p2p_net->network_manager_->GetAllNeighborTable();
    for (const auto& nt : neighbor_tables) {
        auto host_node_info = nt->GetHostNodeInfo();

        bp::ptree net_root;
        net_root.put("xid", HexEncode(nt->GetHostNodeInfo()->Xid()));
        net_root.put("neighbor_size", nt->GetNeighborSize());

        bp::ptree endpoints_root;
        for (const auto& ep : nt->GetHostNodeInfo()->GetNodeEndPoints()) {
            bp::ptree ep_item_root;
            ep_item_root.put("ip", ep.ip_);
            ep_item_root.put("port", ep.port_);
            ep_item_root.put("protocol", ep.protocol_);

            endpoints_root.push_back(std::make_pair("", ep_item_root));
        }
        net_root.put_child("endpoints", endpoints_root);

        info_root.push_back(std::make_pair("", net_root));
    }  // end for (const auto& nt : neighbor_tables) {

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}

bool CubeQuery::GetReachInfo(bp::ptree& res, const std::string& hex_dest_node) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto root_rt =
        p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(DefaultKadKeyPrefix));
    if (!root_rt) {
        CUBE_LOG_ERROR("root_rt is not found!");
        return false;
    }

    bp::ptree info_root;
    bp::ptree response_root;

    auto nid = HexDecode(hex_dest_node);
    auto dest_kad_key = std::make_shared<KadKey>();
    std::copy(nid.begin(), nid.end(), dest_kad_key->nid_.nid_);
    auto dest_xid = dest_kad_key->Get();
    auto hex_dest_xid = HexEncode(dest_xid);

    info_root.put("from_node", HexEncode(root_rt->GetHostNodeInfo()->Xid()));
    info_root.put("to_node", hex_dest_xid);

    if (p2p_net->routing_options_.p2p_mesh_type_ == P2pMeshType::kFullMesh) {
        // directly
        if (!root_rt->QueryNode(dest_xid, false)) {
            // should not happen
            bp::ptree route_path_root;
            bp::ptree empty_node;
            route_path_root.push_back(std::make_pair("", empty_node));
            info_root.put_child("route_path", route_path_root);
            info_root.put("total_weight", INF);

            response_root.put("status", "error");
        } else {
            bp::ptree route_path_root;
            route_path_root.push_back(
                std::make_pair("", bp::ptree(HexEncode(root_rt->GetHostNodeInfo()->GetNid()))));
            route_path_root.push_back(std::make_pair("", bp::ptree(hex_dest_xid)));
            info_root.put_child("route_path", route_path_root);
            info_root.put("total_weight", 0.0);

            response_root.put("status", "ok");
        }
    } else {
        float total_weight = root_rt->GetRoutingStrategy()->QueryRoutePathRtt(dest_xid);
        info_root.put("total_weight", total_weight);

        auto whole_route_path = root_rt->GetRoutingStrategy()->QueryWholeRoutePath(dest_xid);
        bp::ptree route_path_root;
        for (const auto& node : whole_route_path) {
            route_path_root.push_back(std::make_pair("", bp::ptree(HexEncode(node))));
        }
        info_root.put_child("route_path", route_path_root);
        if (whole_route_path.empty()) {
            response_root.put("status", "error");
        } else {
            response_root.put("status", "ok");
        }
    }

    response_root.put_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}

bool CubeQuery::GetAllReachInfo(bp::ptree& res) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto root_rt =
        p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(DefaultKadKeyPrefix));
    if (!root_rt) {
        CUBE_LOG_ERROR("root_rt is not found!");
        return false;
    }

    // ordered nodes from low to high
    auto all_nodes = root_rt->GetAllNetNode();
    // keep all xid
    std::vector<std::string> dest_node_list;
    for (const auto& item : all_nodes) {
        dest_node_list.push_back(item->Xid());
    }

    bp::ptree info_root;
    bp::ptree response_root;

    for (const auto& dest_node : dest_node_list) {
        bp::ptree info_item_root;
        info_item_root.put("from_node", HexEncode(root_rt->GetHostNodeInfo()->Xid()));
        info_item_root.put("to_node", HexEncode(dest_node));

        if (p2p_net->routing_options_.p2p_mesh_type_ == P2pMeshType::kFullMesh) {
            // directly
            if (!root_rt->QueryNode(dest_node, true)) {
                // should not happen
                bp::ptree route_path_root;
                bp::ptree empty_node;
                route_path_root.push_back(std::make_pair("", empty_node));
                info_item_root.put_child("route_path", route_path_root);
                info_item_root.put("total_weight", INF);

                // response_root.put("status", "error");
            } else {
                bp::ptree route_path_root;
                route_path_root.push_back(
                    std::make_pair("", bp::ptree(HexEncode(root_rt->GetHostNodeInfo()->GetNid()))));
                route_path_root.push_back(std::make_pair("", bp::ptree(HexEncode(dest_node))));
                info_item_root.put_child("route_path", route_path_root);
                info_item_root.put("total_weight", 0.0);

                // response_root.put("status", "ok");
            }
        } else {
            float total_weight = root_rt->GetRoutingStrategy()->QueryRoutePathRtt(dest_node);
            info_item_root.put("total_weight", total_weight);

            auto whole_route_path = root_rt->GetRoutingStrategy()->QueryWholeRoutePath(dest_node);
            bp::ptree route_path_root;
            for (const auto& node : whole_route_path) {
                route_path_root.push_back(std::make_pair("", bp::ptree(HexEncode(node))));
            }
            info_item_root.put_child("route_path", route_path_root);
        }

        info_root.push_back(std::make_pair("", info_item_root));
    }

    // calculate is_relay: to_node as a relay node for forwarding message
    for (auto& item_a : info_root) {
        auto& route_item = item_a.second;
        auto to_node = route_item.get<std::string>("to_node");
        uint32_t is_relay = 0;
        for (auto& item_b : info_root) {
            auto& route_path = item_b.second.get_child("route_path");
            if (route_path.size() > 2) {
                uint32_t i = 0;
                for (auto& nitem : route_path) {
                    if ((i == 0) || (i == route_path.size() - 1)) {
                        ++i;
                        continue;
                    }
                    if (to_node == nitem.second.get_value<std::string>()) {
                        ++is_relay;
                    }
                    ++i;
                }
            }
        }  // end for (auto& item_b : info_root)
        route_item.put("is_relay", is_relay);

    }  // end for (auto& item_a : info_root) {

    response_root.put_child("info", info_root);

    if (info_root.empty()) {
        response_root.put("status", "error");
    } else {
        response_root.put("status", "ok");
    }

    res.put_child("response", response_root);
    return true;
}

bool CubeQuery::GetReachRate(bp::ptree& res) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    bp::ptree info_root;
    auto neighbor_tables = p2p_net->network_manager_->GetAllNeighborTable();
    for (const auto& nt : neighbor_tables) {
        auto all_nodes = nt->GetAllNetNode();

        bp::ptree net_root;
        net_root.put("xid", HexEncode(nt->GetHostNodeInfo()->Xid()));
        net_root.put("total_node_size", all_nodes.size() + 1);
        double reach_rate = nt->GetRoutingStrategy()->GetReachRate();
        net_root.put("reach_rate", reach_rate);

        info_root.push_back(std::make_pair("", net_root));
    }  // end for (const auto& nt : neighbor_tables) {

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}

// get all sessions info
/*
{
    "response": {
        "status": "ok",
        "info": {
            "6163636f756e746163636f756e746163636f756e746163636f756e7430303031": {
                "size": "1",
                "sessions": [
                    "0"
                ]
            },
            "6163636f756e746163636f756e746163636f756e746163636f756e7430303032": {
                "size": "1",
                "sessions": [
                    "0"
                ]
            },
            "6163636f756e746163636f756e746163636f756e746163636f756e7430303033": {
                "size": "1",
                "sessions": [
                    "0"
                ]
            }
        }
    }
}

// new version
{
    "response": {
        "status": "ok",
        "info": {
            "6163636f756e746163636f756e746163636f756e746163636f756e7430303031": {
                "size": "1",
                "sessions": [
                    "0"
                ],
                "v2_sessions": [
                    {
                        "sessionid": "xxxxxx",
                        "start_time": "xxxxxxx",
                        "remote_sessionid": "yyyyy",
                        "priority": 0,
                        "src_ip_port": "127.0.0.1:47890",
                        "dest_ip_port": "127.0.0.2:19000",
                        "role": "client"
                    },
                    {
                        "sessionid": "xxxxxx",
                        "start_time": "xxxxxxx",
                        "remote_sessionid": "yyyyy",
                        "priority": 1,
                        "src_ip_port": "127.0.0.1:19000",
                        "dest_ip_port": "127.0.0.2:47890",
                        "role": "server"
                    }
                ]
            }
        }
    }
}
*/

bool CubeQuery::GetAllSessionsInfo(bp::ptree& res) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    bp::ptree info_root;
    auto transport = p2p_net->connection_manager_wrapper_->GetTransport();
    if (!transport) {
        CUBE_LOG_ERROR("transport is not found!");
        return false;
    }

    auto get_start_time_utc8 = [](std::chrono::time_point<std::chrono::system_clock> start_time) -> std::string {
        // Add 8 hours to get UTC+8 time point
        auto utc8_time = start_time + std::chrono::hours{8};

        // Truncate time point to seconds (avoid sub-second interference)
        auto utc8_seconds = std::chrono::floor<std::chrono::seconds>(utc8_time);

        // Convert to time_t (C-style time)
        std::time_t tt = std::chrono::system_clock::to_time_t(utc8_seconds);

        // Use gmtime to interpret time_t as UTC time structure
        // Note: Since we manually added 8 hours, the tm structure obtained here is actually the UTC+8 local time representation
        std::tm tm_utc8 = *std::gmtime(&tt);

        // Use stringstream and put_time for formatting
        std::ostringstream oss;
        oss << std::put_time(&tm_utc8, "%Y-%m-%d %H:%M:%S");

        return oss.str();
    };

    auto all_delivers = transport->GetAllDelivers();
    for (const auto& item : all_delivers) {
        auto nid = item.first;
        auto d = item.second;
        auto ss = d->GetAllSession();

        bp::ptree sessions_root;
        bp::ptree v2_sessions_root;
        for (const auto& s : ss) {
            bp::ptree p_root;
            p_root.put("", (uint32_t)s->GetPriority());
            sessions_root.push_back(std::make_pair("", p_root));

            bp::ptree v2_p_root;
            auto real_degree = s->RealDegree();
            std::string role = "client";
            if (real_degree == InOutDegree::kInDegree) {
                role = "server";
            }
            auto start_time = s->GetStartTime();
            auto start_time_str = get_start_time_utc8(start_time);
            v2_p_root.put("sessionid", s->GetSessionId().value_.hex().substr(0, 8).c_str());
            v2_p_root.put("start_time", start_time_str);
            v2_p_root.put("remote_sessionid", s->GetRemoteSid());
            v2_p_root.put("priority", (uint32_t)s->GetPriority());
            v2_p_root.put("src_ip_port", s->GetChannel()->GetLocalAddr().address().to_string() + std::string(":") + std::to_string(s->GetChannel()->GetLocalAddr().port()));
            v2_p_root.put("dest_ip_port", s->GetChannel()->GetRemoteAddr().address().to_string() + std::string(":") + std::to_string(s->GetChannel()->GetRemoteAddr().port()));
            v2_p_root.put("role", role);
            v2_sessions_root.push_back(std::make_pair("", v2_p_root));
        }

        bp::ptree ss_root;
        ss_root.put("size", d->GetSessionSize());
        ss_root.put_child("sessions", sessions_root);
        ss_root.put_child("v2_sessions", v2_sessions_root);

        info_root.put_child(HexEncode(nid), ss_root);
    }

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}

bool CubeQuery::GetAllNetNodeInfo(bp::ptree& res) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    bp::ptree info_root;
    auto neighbor_tables = p2p_net->network_manager_->GetAllNeighborTable();
    for (const auto& nt : neighbor_tables) {
        // auto all_nodes = nt->GetAllNeighbor();
        auto all_nodes = nt->GetAllNetNode();

        bp::ptree net_root;
        net_root.put("xid", HexEncode(nt->GetHostNodeInfo()->Xid()));

        bp::ptree neighbors_root;
        uint32_t direct_node_size = 0;
        for (const auto& node : all_nodes) {
            bp::ptree node_root;
            node_root.put("nid", node->GetHexNid());
            if (node->GetEndpoints().empty()) {
                node_root.put("mode", "relay");
            } else {
                ++direct_node_size;
                node_root.put("mode", "direct");
                node_root.put("pubkey", node->GetPubkey());
                bp::ptree endpoints_root;
                for (const auto& ep : node->GetEndpoints()) {
                    bp::ptree ep_item_root;
                    ep_item_root.put("ip", ep.ip_);
                    ep_item_root.put("port", ep.port_);
                    ep_item_root.put("protocol", ep.protocol_);

                    endpoints_root.push_back(std::make_pair("", ep_item_root));
                }
                node_root.put_child("endpoints", endpoints_root);
            }

            neighbors_root.push_back(std::make_pair("", node_root));
        }  // end for (const auto& node : all_nodes)
        net_root.put("total_node_size", all_nodes.size() + 1);
        net_root.put("direct_node_size", direct_node_size);
        net_root.put_child("neighbors", neighbors_root);

        info_root.push_back(std::make_pair("", net_root));
    }  // end for (const auto& nt : neighbor_tables) {

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}



/*

{
            "request": {
                "command": "GetAliveCheckInfo",
                "args": {
                }
            }
}

{
    "response": {
        "status": "ok",
        "info": [
            {
                "thread_id_str": "140088210093824",
                "last_alive_date": "2025-09-09 03:44:28",
                "is_deadlock": "no_deadlock"
            },
            {
                "thread_id_str": "140088629499648",
                "last_alive_date": "2025-09-09 03:44:28",
                "is_deadlock": "no_deadlock"
            },
            {
                "thread_id_str": "140088637892352",
                "last_alive_date": "2025-09-09 03:44:28",
                "is_deadlock": "no_deadlock"
            },
            {
                "thread_id_str": "140088646285056",
                "last_alive_date": "2025-09-09 03:44:28",
                "is_deadlock": "no_deadlock"
            },
            {
                "thread_id_str": "140088654677760",
                "last_alive_date": "2025-09-09 03:44:28",
                "is_deadlock": "no_deadlock"
            },
            {
                "thread_id_str": "140088663070464",
                "last_alive_date": "2025-09-09 03:44:28",
                "is_deadlock": "no_deadlock"
            }
        ]
    }
}

*/

bool CubeQuery::GetAliveCheckInfo(bp::ptree& res) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto transport = p2p_net->connection_manager_wrapper_->GetTransport();

    // map
    // key: thread_id_str
    // value: [last_alive_date, deadlock_happened or no_deadlock]
    std::map<std::string, std::vector<std::string>> alive_check_result = transport->GetAliveCheckInfo();

    bp::ptree info_root;
    for (const auto& item : alive_check_result) {
        auto thread_id_str = item.first;
        auto value = item.second;

        bp::ptree thread_alive_check_root;
        thread_alive_check_root.put("thread_id_str", thread_id_str);
        thread_alive_check_root.put("last_alive_date", value[0]);
        thread_alive_check_root.put("is_deadlock", value[1]);

        info_root.push_back(std::make_pair("", thread_alive_check_root));
    }

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}


bool CubeQuery::GetRoutePathInfo(bp::ptree& res, uint8_t path_type, std::string target_nid) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("Not find p2p_net!");
        return false;
    }
    auto root_rt =
        p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(DefaultKadKeyPrefix));
    if (!root_rt) {
        CUBE_LOG_ERROR("Not found root_rt!");
        return false;
    }
    bp::ptree info_tree;
    auto rsg = root_rt->GetRoutingStrategy();
    if (path_type == ROUTE_PATH) {
        info_tree = rsg->GetRoutePathInfo(target_nid);
    } else if (path_type == DIJKSTRA_TABLE_PATH) {
        info_tree = rsg->TraverseDijkstraTableAndRun(target_nid);
    }

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.add_child("info", info_tree);
    res.put_child("response", response_root);
    return true;
}


bool CubeQuery::GetNetworkInfo(bp::ptree& res, uint8_t xnetwork_id) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = xnetwork_id;
    auto cm = p2p_net->connection_manager_wrapper_->GetConnectionManager(KadKeyPrefixToString(kad_prefix));
    if (cm == nullptr) {
        CUBE_LOG_WARN("cm is nullptr, xnetwork_id:%u", xnetwork_id);
        bp::ptree response_root;
        response_root.put("status", "fail");
        response_root.put("info", "please check xnetwork_id");
        res.put_child("response", response_root);
        return true;
    }
    auto info_root = cm->TraverseNetworkInfo();

    auto transport = p2p_net->connection_manager_wrapper_->GetTransport();
    if (!transport) {
        CUBE_LOG_ERROR("Not found transport!");
        return false;
    }
    auto session_info = transport->GetAllSessions();
    info_root.put_child("sessions", session_info);

    auto root_rt =
    p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));
    if (!root_rt) {
        CUBE_LOG_ERROR("Not found root_rt!");
        return false;
    }
    auto neighbor_size = root_rt->GetNeighborSize();
    info_root.put("neighbor_size", neighbor_size);

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.add_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}

bool CubeQuery::GetCubenetConfigInfo(bp::ptree& res) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("Not found root_rt!");
        return false;
    }
    auto info_root = p2p_net->GetBpCubenetOptions();
    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.add_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}


bool CubeQuery::RunCommand(const bp::ptree& req, bp::ptree& res) {
    try {
        auto cube_alarm = cube_alarm_.lock();
        if (!cube_alarm) {
            CUBE_LOG_ERROR("cube_alarm is not found!");
            return false;
        }

        const auto& op_request_root = req.get_child_optional("request");
        if (!op_request_root) {
            CUBE_LOG_WARN("request not in op_request_root!");
            return false;
        }
        const auto& request_root = op_request_root.get();
        auto op_cmd = request_root.get_optional<std::string>("command");
        if (!op_cmd) {
            CUBE_LOG_WARN("command not in op_request_root!");
            return false;
        }
        std::string cmd = op_cmd.get();
        std::transform(cmd.begin(), cmd.end(), cmd.begin(),
                       [](unsigned char c) { return std::tolower(c); });

        const auto& op_args_root = request_root.get_child_optional("args");
        if (!op_args_root) {
            CUBE_LOG_WARN("args not in op_request_root!");
            return false;
        }
        const auto& args_root = op_args_root.get();

        if (cmd == "getallnetnodeinfo") {
            CUBE_LOG_INFO("cube query will run cmd:getallnetnodeinfo");
            return GetAllNetNodeInfo(res);

        } else if (cmd == "getallsessionsinfo") {
            CUBE_LOG_INFO("cube query will run cmd:getallsessionsinfo");
            return GetAllSessionsInfo(res);

        } else if (cmd == "gethostnodeinfo") {
            CUBE_LOG_INFO("cube query will run cmd:gethostnodeinfo");
            return GetHostNodeInfo(res);

        } else if (cmd == "getreachrate") {
            CUBE_LOG_INFO("cube query will run cmd:getreachrate");
            return GetReachRate(res);

        } else if (cmd == "getreachinfo") {
            CUBE_LOG_INFO("cube query will run cmd:getreachinfo");
            auto hex_dest_node = args_root.get<std::string>("hex_dest_node");
            return GetReachInfo(res, hex_dest_node);

        } else if (cmd == "getallreachinfo") {
            CUBE_LOG_INFO("cube query will run cmd:getallreachinfo");
            return GetAllReachInfo(res);

        } else if (cmd == "getbootstrapseeds") {
            CUBE_LOG_INFO("cube query will run cmd:getbootstrapseeds");
            return GetBootstrapSeeds(res);

        } else if (cmd == "getalarm") {
            CUBE_LOG_INFO("cube query will run cmd:getalarm");

            return cube_alarm->GetAlarm(res);
        } else if (cmd == "getalivecheckinfo") {
            CUBE_LOG_INFO("cube query will run cmd:getalivecheckinfo");
            return GetAliveCheckInfo(res);
        } else if (cmd == "getroutepathinfo") {
            CUBE_LOG_INFO("cube query will run cmd:getroutepathinfo");
            // path_type: 0: route_path, 1: dijkstra_table_ path
            auto path_type = args_root.get<uint8_t>("path_type");
            // target_nid: when not empty, return the routing path of the specified nid; when empty, return the routing paths of all nid
            auto target_nid = args_root.get<std::string>("target_nid");
            return GetRoutePathInfo(res, path_type, target_nid);
        } else if (cmd == "getnetworkinfo") {
            CUBE_LOG_INFO("cube query will run cmd:getnetworkinfo");
            auto xnetwork_id = args_root.get<uint8_t>("xnetwork_id");
            return GetNetworkInfo(res, xnetwork_id);
        } else if (cmd == "getcubenetconfiginfo") {
            CUBE_LOG_INFO("cube query will run cmd:getcubenetconfiginfo");
            return GetCubenetConfigInfo(res);
        }

    } catch (std::exception& error) {
        CUBE_LOG_WARN("cube query failed, catch exception:%s", error.what());
        return false;
    }

    return false;
}

}  // namespace cubenet
