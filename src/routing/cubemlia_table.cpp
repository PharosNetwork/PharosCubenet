// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/routing/cubemlia_table.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/utils/utils.h"
#include "pamir/cetina/cetina.h"
#include "src/crypto/mycrypto.h"
#include "src/schema/cubenet.ssz.h"
#include "generated/version.h"

namespace bp = boost::property_tree;

namespace {
// Helper function to safely convert ssz::ByteList to std::string
// This avoids the Acquire<T>() assertion failure when ByteList doesn't have the proper deleter
template <typename T>
std::string ByteListToString(const T& byte_list) {
    if (byte_list.Size() == 0) {
        return std::string();
    }
    return std::string(reinterpret_cast<const char*>(byte_list.Data()), byte_list.Size());
}
}  // namespace

namespace cubenet {

CubemliaTable::CubemliaTable(const HostNodeInfoPtr& host_node_info,
                             const ConnectionManagerWrapperPtr& connection_manager_wrapper,
                             const CubeAdminPtr& cube_admin)
        : start_time_(std::chrono::system_clock::now()),
          last_update_neighbors_time_(std::chrono::system_clock::now()),
          host_node_info_(host_node_info),
          connection_manager_wrapper_(connection_manager_wrapper),
          routing_strategy_(new RoutingStrategy(host_node_info_->Xid())),
          in_nodes_count_{0},
          out_nodes_count_{0},
          cube_admin_(cube_admin) {
    cube_thread_group_ = std::make_shared<IoCtxThreadGroup>();
}

CubemliaTable::~CubemliaTable() {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "~CubemliaTable");
}

bool CubemliaTable::Initialize(const std::vector<NodeDetail>& boot_seeds, RoutingOptions routing_options) {
    // default use spt
    UnicastOptions unicast_options;
    return Initialize(boot_seeds, routing_options, unicast_options);
}

bool CubemliaTable::Initialize(const std::vector<NodeDetail>& boot_seeds,
                               RoutingOptions routing_options,
                               UnicastOptions unicast_options) {
    if (!cube_thread_group_->Initialize("cubemliatable", 1)) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "CubemliaTable initialize failed cause thread group init failed.");
        return false;
    }
    {
        std::unique_lock<std::mutex> lock(boot_seeds_mutex_);
        boot_seeds_ = boot_seeds;
    }
    routing_options_ = routing_options;
    unicast_options_ = unicast_options;

    connection_manager_wrapper_->RegisterAddNodeCallback(
        std::bind(&CubemliaTable::OnAddNode, shared_from_base<CubemliaTable>(), std::placeholders::_1),
        host_node_info_->GetKadKeyPrefix());
    connection_manager_wrapper_->RegisterRemoveNodeCallback(
        std::bind(&CubemliaTable::OnRemoveNode, shared_from_base<CubemliaTable>(), std::placeholders::_1),
        host_node_info_->GetKadKeyPrefix());
    connection_manager_wrapper_->RegisterUpdateSRtt(
        std::bind(&CubemliaTable::OnUpdateSRtt, shared_from_base<CubemliaTable>(), std::placeholders::_1),
        host_node_info_->GetKadKeyPrefix());

    // init timer
    auto io_ctx = cube_thread_group_->GetIoContext();
    if (!io_ctx) {
        return false;
    }
    routing_sync_timer_.reset(new Timer(*io_ctx));
    routing_calculate_timer_.reset(new Timer(*io_ctx));
    print_routing_table_timer_.reset(new Timer(*io_ctx));
    check_dijjkstra_timer_.reset(new Timer(*io_ctx));

    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "CubemliaTable initialize success of host_node_info:%s %s mesh_type:%u",
                        HexEncode(host_node_info_->Xid()).c_str(),
                        HexSubstr(host_node_info_->Xid()).c_str(),
                        routing_options_.p2p_mesh_type_);
    return true;
}

const HostNodeInfoPtr& CubemliaTable::GetHostNodeInfo() const {
    return host_node_info_;
}

bool CubemliaTable::Startup() {
    // start all threads
    if (!cube_thread_group_->Startup()) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()), "group startup io thread group failed.");
        return false;
    }

    RecalculateRouting();
    UpdateRoutingTable();
    PrintRoutingTable();
    CheckDijkstraTableAndAllNodes();

    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "CubemliaTable startup successfully of neighbor_table:%s %s",
                        HexEncode(host_node_info_->Xid()).c_str(),
                        HexSubstr(host_node_info_->Xid()).c_str());
    return true;
}

bool CubemliaTable::Shutdown() {
    if (routing_sync_timer_) {
        routing_sync_timer_->Cancel();
    }
    if (routing_calculate_timer_) {
        routing_calculate_timer_->Cancel();
    }
    if (print_routing_table_timer_) {
        print_routing_table_timer_->Cancel();
    }
    if (check_dijjkstra_timer_) {
        check_dijjkstra_timer_->Cancel();
    }
    if (cube_thread_group_) {
        cube_thread_group_->Shutdown();
    }
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "CubemliaTable shutdown successfully of neighbor_table:%s %s",
                        HexEncode(host_node_info_->Xid()).c_str(),
                        HexSubstr(host_node_info_->Xid()).c_str());
    return true;
}

P2pMeshType CubemliaTable::GetMeshType() const {
    return routing_options_.p2p_mesh_type_;
}

void CubemliaTable::UpdateRoutingTable() {
    // Check for expired pending handshakes
    CheckPendingHandshakes();

    if (joined_.load() && routing_options_.p2p_mesh_type_ != P2pMeshType::kFullMesh) {
        // sync routing info from neighbor nodes
        SendWholeRoutingMessage();
    }

    // reset timer for next  routing sync
    auto node_routing_sync_interval_ms = std::chrono::milliseconds(routing_options_.routing_exchange_interval_);
    routing_sync_timer_->ExpiresAfter(node_routing_sync_interval_ms);
    routing_sync_timer_->AsyncWait(std::bind(&CubemliaTable::UpdateRoutingTable, shared_from_base<CubemliaTable>()));
}

void CubemliaTable::PrintRoutingTable() {
    std::string info;
    {
        std::unique_lock<std::mutex> lock(nodes_map_mutex_);
        uint32_t c = 0;
        for (const auto& item : nodes_map_) {
            if (c > 30) {
                break;
            }
            info += HexSubstr(item.first) + ",";
            ++c;
        }
        if (!info.empty() && info.back() == ',') {
            info.pop_back();
        }
    }
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "neighbors:%s neighbor size:%u",
                        info.c_str(),
                        GetNeighborSize());

    print_routing_table_timer_->ExpiresAfter(std::chrono::milliseconds(10000));
    print_routing_table_timer_->AsyncWait(
        std::bind(&CubemliaTable::PrintRoutingTable, shared_from_base<CubemliaTable>()));
}

void CubemliaTable::CheckDijkstraTable() {
    // Enumerate node nids from dijkstra_table
    CUBE_LOG_INFO("start check dijkstra table and all nodes");
    auto dijkstra_table = routing_strategy_->CopyDijkstraTable();
    std::map<std::string, std::vector<std::string>> dijkstra_table_map;
    for (const auto& item : dijkstra_table) {
        auto str_tmp = HexSubstr(item.first);
        size_t pos = str_tmp.rfind("..");
        if (pos != std::string::npos) {
            str_tmp = str_tmp.substr(pos + 2);
        }
        std::vector<std::string> to_nodes;
        for (const auto& sitem : item.second) {
            auto str = HexSubstr(sitem.to_node_);
            size_t spos = str.rfind("..");
            if (spos != std::string::npos) {
                str = str.substr(spos + 2);
            }
            to_nodes.push_back(str);
        }
        CUBE_LOG_DEBUG("kadkey_prefix: %s,current nid: %s, path size: %zu",
                       HexEncode(host_node_info_->GetKadKeyPrefix()).c_str(),
                       str_tmp.c_str(),
                       to_nodes.size());

        /*
        std::map<std::string, std::string> labels;
        labels.insert({"kadkey_prefix", HexEncode(host_node_info_->GetKadKeyPrefix())});
        labels.insert({"from_node", str_tmp});
        CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_DIJKSTRA_NODES_NUMS, to_nodes.size(), labels);
        */

        dijkstra_table_map[str_tmp] = to_nodes;
    }

    // Get node nids from all_nodes table
    auto kad_prefix = host_node_info_->GetKadKeyPrefix();
    auto cm = connection_manager_wrapper_->GetConnectionManager(kad_prefix);
    if (cm) {
        auto all_nodes = cm->GetAllNodes();

        // Iterate nodes not in dijkstra_table from all nodes
        std::vector<NodeInfoPtr> not_in_dijkstra_nodes;
        for (const auto& item : all_nodes) {
            auto item_nid = HexEncode(item.first);
            item_nid = item_nid.length() >= 6 ? item_nid.substr(item_nid.length() - 6) : item_nid;
            if (dijkstra_table_map.find(item_nid) == dijkstra_table_map.end()) {
                not_in_dijkstra_nodes.push_back(item.second);
            }
        }

        // Push metrics and write logs for not_in_dijkstra_nodes
        if (not_in_dijkstra_nodes.size() > 0) {
            CUBE_LOG_INFO("not_in_dijkstra_nodes size: %zu", not_in_dijkstra_nodes.size());
            for (const auto& item : not_in_dijkstra_nodes) {
                CUBE_LOG_INFO("not_in_dijkstra_nodes nid: %s", HexEncode(item->GetNid()).c_str());
                // Check if node not in dijkstra_table is in WorkingConnection, add it if so
                if (cm->IsInWorkingConnection(item->GetNid())) {
                    CUBE_LOG_INFO("nid: %s in working connections, will add it to dijkstra",
                                  HexEncode(item->GetNid()).c_str());
                    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                             last_update_neighbors_time_.time_since_epoch())
                                             .count();
                    WeightPath pw{host_node_info_->Xid(), item->Xid(), item->srtt_, item->rtt_, timestamp};
                    routing_strategy_->AddNode(pw);
                } else {
                    CUBE_LOG_WARN("nid: %s not in working connections, will not add it to dijkstra",
                                  HexEncode(item->GetNid()).c_str());
                }
            }
        } else {
            CUBE_LOG_INFO("not_in_dijkstra_nodes size is 0.");
        }

        std::map<std::string, std::string> labels;
        labels.insert({"kadkey_prefix", HexEncode(host_node_info_->GetKadKeyPrefix())});
        CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_DIJKSTRA_NODES_ERROR_NUMS, not_in_dijkstra_nodes.size(), labels);
    } else {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "CheckDijkstraTableAndAllNodes found invalid kadkeyprefix:%s",
                            HexEncode(kad_prefix).c_str());
    }  // end if (cm)
}

void CubemliaTable::CheckDijkstraTableAndAllNodes() {
    CheckDijkstraTable();
    check_dijjkstra_timer_->ExpiresAfter(std::chrono::milliseconds(routing_options_.routing_check_dijkstra_interval_));
    check_dijjkstra_timer_->AsyncWait(
        std::bind(&CubemliaTable::CheckDijkstraTableAndAllNodes, shared_from_base<CubemliaTable>()));
}

RoutingStrategyPtr CubemliaTable::GetRoutingStrategy() const {
    return routing_strategy_;
}

void CubemliaTable::RecalculateRouting() {
    routing_strategy_->RecalculateRouting();

    /*
    {  // Node graph
        uint32_t in = 0, out = 0;
        std::unique_lock<std::mutex> lock(nodes_map_mutex_);
        for (auto& n : nodes_vec_) {
            if (n->degree_ == kInDegree) {
                ++in;
            } else if (n->degree_ == kOutDegree) {
                ++out;
                std::string ngid(HexSubstr(host_node_info_->GetNid()));
                ngid.append(n->GetHexShortNid());
                NGEdge ngedge(ngid, HexSubstr(host_node_info_->GetNid()), n->GetHexShortNid(),
                              n->rtt_, n->srtt_);
                if (cube_admin_) {
                    cube_admin_->AddNGEdge(NGType::NGAllConnection, ngedge);
                }
            }
        }
        auto myep = host_node_info_->GetNodeEndPoints()[0];
        std::string my_addr = myep.ip_.append(":").append(std::to_string(myep.port_));
        NGNode ngnode(HexEncode(host_node_info_->GetNid()), my_addr, out, in);
        if (cube_admin_) {
            cube_admin_->AddNGNode(NGType::NGAllConnection, ngnode);
        }
    }
    */

    // reset timer for next  routing sync
    static std::chrono::milliseconds node_routing_cal_interval_ms =
        std::chrono::milliseconds(routing_options_.routing_calculate_interval_);
    routing_calculate_timer_->ExpiresAfter(node_routing_cal_interval_ms);
    routing_calculate_timer_->AsyncWait(
        std::bind(&CubemliaTable::RecalculateRouting, shared_from_base<CubemliaTable>()));
}

float CubemliaTable::GetRoutePathRtt(const std::string& to) const {
    return routing_strategy_->QueryRoutePathRtt(to);
}

bool CubemliaTable::CheckNodeExistAndReachable(const std::string& nid) const {
    auto kad_key = std::make_shared<KadKey>();
    kad_key->xprefix_ = host_node_info_->KadKey()->xprefix_;
    std::copy(nid.begin(), nid.end(), kad_key->nid_.nid_);
    auto rt_list = routing_strategy_->QueryWholeRoutePath(kad_key->Get());
    if (rt_list.empty()) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "CheckNodeExistAndReachable failed of nid:%s",
                            HexEncode(nid));
        return false;
    }

    return true;
}

bool CubemliaTable::CheckAllowNode(const std::string& nid, const std::string& pub_key) {
    // std::unique_lock<std::mutex> lock(allow_nodes_map_mutex_);
    // if (allow_nodes_map_.empty()) {
    //     // empty allow_nodes meaning no need care about allow or not
    //     return true;
    // }

    // auto it = allow_nodes_map_.find(nid);
    // if (it == allow_nodes_map_.end()) {
    //     return false;
    // }

    // if (it->second.pubkey_ != pub_key) {
    //     return false;
    // }

    return true;
}

void CubemliaTable::CalculateMostSpecversionFromNodes() {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    // key is specversion, value is count
    std::unordered_map<uint32_t, uint32_t> freq;
    uint32_t most_specversion = 0;
    uint32_t max_count = 0;

    for (const auto& item : nodes_map_) {
        auto& node_info = item.second;
        uint32_t lower_specversion = node_info->lower_specversion_;
        auto count = ++freq[lower_specversion];
        if (count > max_count) {
            max_count = count;
            most_specversion = lower_specversion;
        }
    }
    most_specversion_.store(most_specversion);
    return;
}

uint32_t CubemliaTable::GetMostSpecversionFromNodes() {
    return most_specversion_.load();
}

bool CubemliaTable::AddNode(const NodeInfoPtr& node_info) {
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                        "will AddNode info. xid:%s, nid:%s srtt:%f score:%f status:%u version:%s",
                        HexSubstr(node_info->Xid()).c_str(),
                        node_info->GetHexShortNid().c_str(),
                        node_info->GetSRtt(),
                        node_info->score_,
                        node_info->state_,
                        node_info->GetVersion());

    std::set<std::string> xid_set;
    bool add_status = true;
    do {
        if (node_info->Xid() == host_node_info_->Xid()) {
            add_status = false;
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "AddNode ignore of node:%s, xid is me:%s",
                                HexSubstr(node_info->Xid()).c_str(),
                                HexSubstr(host_node_info_->Xid()).c_str());
            break;
        }

        if (!node_info->IsConnected()) {
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "AddNode ignore of node:%s, not connected",
                                HexSubstr(node_info->Xid()).c_str());
            add_status = false;
            break;
        }

        std::unique_lock<std::mutex> lock(nodes_map_mutex_);
        auto ifind = nodes_map_.find(node_info->Xid());
        if (ifind != nodes_map_.end()) {
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "AddNode ignore of node:%s, already exist",
                                HexSubstr(node_info->Xid()).c_str());
            // attention: return true directlly
            return true;
        }

        nodes_map_[node_info->Xid()] = node_info;
        nodes_vec_.push_back(node_info);

        for (const auto& item : nodes_vec_) {
            xid_set.insert(item->Xid());
        }
    } while (0);

    if (!add_status) {
        return add_status;
    }

    CalculateMostSpecversionFromNodes();

    auto now = std::chrono::system_clock::now();
    auto diff = std::chrono::duration_cast<std::chrono::seconds>(now - start_time_).count();
    // update timestamp of update_neighbors_time
    last_update_neighbors_time_ = now;

    std::string alarm_info = std::string("AddNode ") + node_info->ToPrintString() + std::string(" neighbor size:")
                             + std::to_string(GetNeighborSize()) + std::string(" settling_time:")
                             + std::to_string(diff);
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), alarm_info.c_str());

    // from {host_id} to {nd}
    uint64_t timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(last_update_neighbors_time_.time_since_epoch()).count();
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "last_update_neighbors_time:%llu", timestamp);
    // use same timestamp with last_update_neighbors_time_
    WeightPath pw{host_node_info_->Xid(), node_info->Xid(), node_info->srtt_, node_info->rtt_, timestamp};
    routing_strategy_->UpdateNeighbors(xid_set);

    // Check if target node supports spec_version >= 1 (dual-confirmation)
    uint32_t target_spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(node_info);
    bool need_handshake = (target_spec_version >= 1);

    if (routing_options_.p2p_mesh_type_ != kFullMesh) {
        if (need_handshake) {
            // Dual-confirmation handshake: don't add edge now, wait for handshake to complete
            // The edge will be added in HandleHandshakeResponse when we receive the signed response
            CUBE_LOG_INFO("AddNode: deferring edge addition until handshake complete, from_node=%s, to_node=%s",
                          HexSubstr(host_node_info_->Xid()).c_str(),
                          HexSubstr(node_info->Xid()).c_str());
        } else {
            // Old version compatibility: add edge immediately
            routing_strategy_->AddNode(pw);
        }
        SendAddNodeRoutingMessage({node_info});
        SendWholeRoutingMessage();
    } else {
        // FullMesh mode: add edge immediately (no handshake needed)
        routing_strategy_->AddNode(pw);
    }
    joined_.store(true);

    // add to admin
    if (cube_admin_) {
        cube_admin_->GetCubeAlarmCenter()->AddAlarm(host_node_info_->Xid(), "add_node", alarm_info);
    }

    return true;
}

bool CubemliaTable::RemoveNode(const NodeInfoPtr& node_info) {
    return RemoveNode(node_info->Xid());
}

bool CubemliaTable::RemoveNode(const std::string& xid) {
    auto now = std::chrono::system_clock::now();
    auto diff = std::chrono::duration_cast<std::chrono::seconds>(now - start_time_).count();

    NodeInfoPtr node_info = QueryNode(xid);
    if (!node_info) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "RemoveNode failed of node:%s, not exist, neighbor size:%u",
                            HexSubstr(xid).c_str(),
                            nodes_map_.size());
        return false;
    }

    bool remove_status = false;
    std::set<std::string> xid_set;
    {
        std::unique_lock<std::mutex> lock(nodes_map_mutex_);
        auto ifind = nodes_map_.find(xid);
        if (ifind != nodes_map_.end()) {
            remove_status = true;
            nodes_map_.erase(ifind);
            for (auto it = nodes_vec_.begin(); it != nodes_vec_.end(); ++it) {
                if ((*it)->Xid() == xid) {
                    nodes_vec_.erase(it);
                    break;
                }
            }

            if (nodes_map_.empty()) {
                // just make sure same with nodes_map_
                nodes_vec_.clear();
                joined_.store(false);
                CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                    "empty neighbor_table:%s, set joined false",
                                    HexSubstr(host_node_info_->Xid()).c_str());
            }
        }  // end if (ifind != nodes_map_.end())

        for (const auto& item : nodes_vec_) {
            xid_set.insert(item->Xid());
        }

    }  // end lock

    if (!remove_status) {
        return true;
    }

    CalculateMostSpecversionFromNodes();

    // update timestamp of update_neighbors_time
    last_update_neighbors_time_ = now;
    std::string alarm_info = std::string("RemoveNode ") + node_info->ToPrintString() + std::string(" neighbor size:")
                             + std::to_string(GetNeighborSize()) + std::string(" settling_time:")
                             + std::to_string(diff);
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), alarm_info.c_str());
    // from {host_id} to {nd}
    uint64_t timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(last_update_neighbors_time_.time_since_epoch()).count();
    CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), "last_update_neighbors_time:%llu", timestamp);
    WeightPath pw{host_node_info_->Xid(), node_info->Xid(), timestamp};
    routing_strategy_->UpdateNeighbors(xid_set);
    routing_strategy_->RemoveNode(pw);
    if (routing_options_.p2p_mesh_type_ != kFullMesh) {
        // attention: must befor erase from nodes_map_ (because will notify remote-node to remote
        // node)
        SendDelNodeRoutingMessage({node_info});
        SendWholeRoutingMessage();
    }

    // add to admin
    if (cube_admin_) {
        cube_admin_->GetCubeAlarmCenter()->AddAlarm(host_node_info_->Xid(), "remove_node", alarm_info);
    }

    return true;
}

NodeInfoPtr CubemliaTable::QueryNode(const std::string& xid, bool use_xid) const {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    if (use_xid) {
        auto ifind = nodes_map_.find(xid);
        if (ifind == nodes_map_.end()) {
            return nullptr;
        }
        return ifind->second;
    }

    // use nid
    for (auto it = nodes_map_.begin(); it != nodes_map_.end(); ++it) {
        if (it->second->GetNid() == xid) {
            return it->second;
        }
    }

    return nullptr;
}

bool CubemliaTable::UpdatePathSRtt(const std::vector<NodeInfoPtr>& node_infos) {
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "udpate node srtt. node size:%zu", node_infos.size());
    if (routing_options_.p2p_mesh_type_ == kFullMesh) {
        return false;
    }
    if (node_infos.empty()) {
        return false;
    }

    for (const auto& n : node_infos) {
        // why? only use kOutDegree srtt value
        // if (n->degree_ == kInDegree) {
        //     continue;
        // }
        last_update_neighbors_time_ = std::chrono::system_clock::now();
        uint64_t timestamp =
            std::chrono::duration_cast<std::chrono::milliseconds>(last_update_neighbors_time_.time_since_epoch())
                .count();
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "---update node:%s srtt:%f, rtt:%f last_update_neighbors_time:%lu",
                             n->GetHexShortNid().c_str(),
                             n->srtt_,
                             n->rtt_,
                             timestamp);
        WeightPath pw{host_node_info_->Xid(), n->Xid(), n->srtt_, n->rtt_, timestamp};
        routing_strategy_->AddNode(pw);
    }
    if (routing_options_.p2p_mesh_type_ != kFullMesh) {
        SendAddNodeRoutingMessage(node_infos);
        SendWholeRoutingMessage();
    }
    return true;
}

NodeInfoPtr CubemliaTable::PickRandomNode() const {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    if (nodes_map_.empty()) {
        return nullptr;
    }

    auto it = nodes_map_.begin();
    auto random_index = RandomUint32() % nodes_map_.size();
    std::advance(it, random_index);
    return it->second;
}

std::vector<NodeInfoPtr> CubemliaTable::PickRandomNodes(uint32_t node_size) const {
    std::vector<NodeInfoPtr> pick_nodes;
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    if (nodes_map_.empty()) {
        return pick_nodes;
    }
    if (node_size == 0) {
        return pick_nodes;
    }

    if (node_size >= nodes_map_.size()) {
        for (const auto& item : nodes_map_) {
            pick_nodes.push_back(item.second);
        }
        return pick_nodes;
    }

    std::set<uint32_t> pick_index_set;
    while (true) {
        auto random_index = RandomUint32() % nodes_map_.size();
        pick_index_set.insert(random_index);
        if (pick_index_set.size() >= node_size) {
            break;
        }
    }

    auto begin = nodes_map_.begin();
    auto it = nodes_map_.begin();

    for (const auto& item : pick_index_set) {
        it = begin;
        std::advance(it, item);
        pick_nodes.push_back(it->second);
    }

    return pick_nodes;
}

const std::vector<NodeInfoPtr>& CubemliaTable::GetAllNeighborRef() const {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    return nodes_vec_;
}

std::vector<NodeInfoPtr> CubemliaTable::GetAllNeighbor() const {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    return nodes_vec_;
}

uint32_t CubemliaTable::TraverseNeighborAndRun(SendAllNeighborsCallback callback) {
    uint32_t broadcast_result = CubeErrorCode::kSuccess;
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    for (const auto& next_node : nodes_vec_) {
        auto status = callback(next_node);
        if (status != CubeErrorCode::kSuccess) {
            broadcast_result = status;
        }
    }

    return broadcast_result;
}

uint32_t CubemliaTable::GetNeighborSize() const {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    return nodes_map_.size();
}

std::vector<NodeInfoPtr> CubemliaTable::GetDijkstraSubNeighbor(const std::string& from) {
    auto subnodes = routing_strategy_->QuerySubNodes(from);
    std::vector<NodeInfoPtr> sub_neighbors;
    for (const auto& xid : subnodes) {
        auto node = QueryNode(xid);
        if (!node) {
            // assert false, usually not happen
            continue;
        }
        sub_neighbors.push_back(node);
    }

    return sub_neighbors;
}

std::vector<NodeInfoPtr> CubemliaTable::GetRandomNeighbor(uint32_t number_to_get) const {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    if (nodes_vec_.size() <= number_to_get) {
        return nodes_vec_;
    }

    auto neighbors = nodes_vec_;
    std::random_shuffle(neighbors.begin(), neighbors.end());
    // return std::vector<NodeInfoPtr>{nodes_vec_.begin(), nodes_vec_.begin() + number_to_get};
    return {neighbors.begin(), neighbors.begin() + number_to_get};
}

std::vector<NodeInfoPtr> CubemliaTable::GetAllNetNode() const {
    auto net_nodes = routing_strategy_->GetAllNetNodes();
    std::vector<NodeInfoPtr> nodes;
    for (const auto& item : net_nodes) {
        if (item == host_node_info_->Xid()) {
            // ignore host node
            continue;
        }
        auto ninfo = QueryNode(item, true);
        if (!ninfo) {
            ninfo = std::make_shared<NodeInfo>();
            ninfo->SetXid(item);
        }
        nodes.push_back(ninfo);
    }

    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "GetAllNetNode size %u", nodes.size());
    return nodes;
}

uint32_t CubemliaTable::GetAllNetNodeSize() const {
    return routing_strategy_->NodeSize();
}

bool CubemliaTable::SendRoutingExchangeHashReqMessage(const NodeInfoPtr& node_info) {
    if (!node_info) {
        return false;
    }
    types::SszRoutingExchangeHashReqMessage routing_exchange_hash_req;

    uint32_t spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(node_info);
    size_t pack_size =
        ssz::SSZObjectView<types::SszRoutingExchangeHashReqMessage>::PackedSize(routing_exchange_hash_req,
                                                                                spec_version);

    std::string msg(pack_size, '\0');
    ssz::SSZObjectView<types::SszRoutingExchangeHashReqMessage> view{
        ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};

    auto error = view.Pack(routing_exchange_hash_req, spec_version);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("SszRoutingExchangeHashReqMessage SerializeToString failed");
        return false;
    }

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kRoutingExchangeHashReqMessage;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->dest_node = node_info->Xid();

    uint32_t status = connection_manager_wrapper_->SendTransportMessage(transport_msg, node_info);
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                         "SendRoutingExchangeHashReqMessage status:%u dest_node:%s",
                         status,
                         HexSubstr(node_info->Xid()).c_str());
    return (status == CubeErrorCode::kSuccess);
}

bool CubemliaTable::SendWholeRoutingMessage() {
    auto random_node_info = PickRandomNode();
    if (!random_node_info) {
        return false;
    }
    // judge node version: for old version 0.3.0 or early, do not support
    // SendRoutingExchangeHashReqMessage()
    if (random_node_info->GetVersion().empty()) {
        // old version early or same 0.3.0
        return SendRoutingExchangeSyncMessage(random_node_info);
    } else {
        // new version later or same 0.4.0
        return SendRoutingExchangeHashReqMessage(random_node_info);
    }
}

bool CubemliaTable::SendRoutingExchangeSyncMessage(const NodeInfoPtr& node_info) {
    if (!node_info) {
        return false;
    }

    types::SszRoutingExchangeSyncMessage routing_exchange_req;
    auto query_func = [this](const std::string& xid) -> bool {
        if (QueryNode(xid)) {
            return true;
        }
        return false;
    };
    routing_strategy_->CreateRoutingExchangeSyncMessage(last_update_neighbors_time_,
                                                        routing_exchange_req,
                                                        host_node_info_->Xid(),
                                                        query_func);

    uint32_t spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(node_info);

    // Sign edges in the sync message (dual-confirmation mechanism)
    // Only sign if target node supports spec_version >= 1 (dual-confirmation)
    mycrypto::Keypair keypair;
    auto transport = connection_manager_wrapper_->GetTransport();
    if (transport) {
        keypair = transport->GetKeypair();
    }

    if (spec_version >= 1 && transport && keypair.type_ != mycrypto::KeyType::UNKNOWN) {
        // Sign edges in limit_list
        for (size_t i = 0; i < routing_exchange_req.limit_list.Size(); ++i) {
            auto& limit_item = routing_exchange_req.limit_list[i];
            auto from_node = ByteListToString(limit_item->from_node);
            auto to_node = ByteListToString(limit_item->to_node);
            float weight = 0.0f, rtt = 0.0f;
            SafeParseFloat(ByteListToString(limit_item->weight), weight);
            SafeParseFloat(ByteListToString(limit_item->rtt), rtt);

            // Sign as from_node if we are from_node
            if (from_node == host_node_info_->Xid()) {
                bytes signature;
                if (SignEdge(keypair, from_node, to_node, weight, rtt, limit_item->timestamp, signature)) {
                    limit_item->from_node_sig = signature;
                }
            }
            // Sign as to_node if we are to_node
            if (to_node == host_node_info_->Xid()) {
                bytes signature;
                if (SignEdge(keypair, from_node, to_node, weight, rtt, limit_item->timestamp, signature)) {
                    limit_item->to_node_sig = signature;
                }
            }
        }

        // Sign edges in djk_map
        auto wp_map = routing_exchange_req.djk_map->wp_map;
        for (size_t i = 0; i < wp_map->Size(); ++i) {
            auto& wp_list = (*wp_map)[i]->value.wp_list;
            for (size_t j = 0; j < wp_list.Size(); ++j) {
                auto& wp_item = wp_list[j];
                auto from_node = ByteListToString(wp_item->from_node);
                auto to_node = ByteListToString(wp_item->to_node);
                float weight = 0.0f, rtt = 0.0f;
                SafeParseFloat(ByteListToString(wp_item->weight), weight);
                SafeParseFloat(ByteListToString(wp_item->rtt), rtt);

                // Sign as from_node if we are from_node
                if (from_node == host_node_info_->Xid()) {
                    bytes signature;
                    if (SignEdge(keypair, from_node, to_node, weight, rtt, wp_item->timestamp, signature)) {
                        wp_item->from_node_sig = signature;
                    }
                }
                // Sign as to_node if we are to_node
                if (to_node == host_node_info_->Xid()) {
                    bytes signature;
                    if (SignEdge(keypair, from_node, to_node, weight, rtt, wp_item->timestamp, signature)) {
                        wp_item->to_node_sig = signature;
                    }
                }
            }
        }
    }
    size_t pack_size =
        ssz::SSZObjectView<types::SszRoutingExchangeSyncMessage>::PackedSize(routing_exchange_req, spec_version);

    std::string msg(pack_size, '\0');
    ssz::SSZObjectView<types::SszRoutingExchangeSyncMessage> view{
        ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};

    auto error = view.Pack(routing_exchange_req, spec_version);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("SszRoutingExchangeSyncMessage SerializeToString failed");
        return false;
    }

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kRoutingExchangeSyncMessage;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->dest_node = node_info->Xid();

    uint32_t status = connection_manager_wrapper_->SendTransportMessage(transport_msg, node_info);
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                         "SendRoutingExchangeSyncMessage status:%u dest_node:%s",
                         status,
                         HexSubstr(node_info->Xid()).c_str());

    {
        static std::atomic<uint32_t> events{0};
        CETINA_GAUGE_SET(K_CUBENET_ROUTING_EXCHANGE_SYNC_EVENT, events.load());
        ++events;
    }
    return (status == CubeErrorCode::kSuccess);
}

// add node will trigger RoutingExchangeAddNodeMessage
bool CubemliaTable::SendAddNodeRoutingMessage(const std::vector<NodeInfoPtr>& node_info_list) {
    if (node_info_list.empty()) {
        return false;
    }
    uint64_t timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(last_update_neighbors_time_.time_since_epoch()).count();

    // Get keypair for signing edges
    mycrypto::Keypair keypair;
    auto transport = connection_manager_wrapper_->GetTransport();
    if (transport) {
        keypair = transport->GetKeypair();
    }

    // Check if any neighbor supports spec_version >= 1 (dual-confirmation)
    bool need_signature = false;
    {
        std::unique_lock<std::mutex> lock(nodes_map_mutex_);
        for (const auto& neighbor_node_info : nodes_vec_) {
            uint32_t spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(neighbor_node_info);
            if (spec_version >= 1) {
                need_signature = true;
                break;
            }
        }
    }

    // Dual-confirmation handshake flow:
    // Step 1: from_node sends handshake message to to_node with only from_node_sig
    // Step 2: to_node signs to_node_sig and sends back to from_node
    // Step 3: from_node broadcasts fully signed edge to all neighbors
    for (const auto& node_info : node_info_list) {
        // Check if target node supports spec_version >= 1
        uint32_t target_spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(node_info);

        if (need_signature && target_spec_version >= 1 && transport && keypair.type_ != mycrypto::KeyType::UNKNOWN) {
            // Dual-confirmation handshake: send handshake message to to_node first
            WeightPath pw{host_node_info_->Xid(), node_info->Xid(), node_info->srtt_, node_info->rtt_, timestamp};
            types::SszWeightPath add_pw;
            add_pw.from_node = pw.from_node_;
            add_pw.to_node = pw.to_node_;
            add_pw.weight = std::to_string(pw.wt_);
            add_pw.rtt = std::to_string(pw.rtt_);
            add_pw.timestamp = pw.timestamp_;

            // Sign as from_node
            bytes signature;
            if (SignEdge(keypair, pw.from_node_, pw.to_node_, pw.wt_, pw.rtt_, pw.timestamp_, signature)) {
                add_pw.from_node_sig = signature;
                CUBE_LOG_INFO("SendAddNodeRoutingMessage: sending handshake to to_node=%s, from_node_sig signed",
                              HexSubstr(node_info->Xid()).c_str());

                // Track pending handshake
                {
                    std::lock_guard<std::mutex> lock(pending_handshakes_mutex_);
                    pending_handshakes_[node_info->Xid()] = std::chrono::system_clock::now();
                }

                // Send handshake message to to_node
                SendAddNodeRoutingHandshakeMessage(add_pw, node_info);
            } else {
                CUBE_LOG_ERROR("SendAddNodeRoutingMessage: failed to sign edge, possible key issue");
                // Security violation: signing failed, remove neighbor
                HandleSecurityViolation(node_info->Xid(), "signing_failed");
            }
        } else {
            // Old version compatibility: broadcast without signature
            SendAddNodeRoutingBroadcast({node_info});
        }
    }

    return true;
}

// Broadcast fully signed edge to all neighbors (after handshake complete or for old version)
bool CubemliaTable::SendAddNodeRoutingBroadcast(const std::vector<NodeInfoPtr>& node_info_list,
                                                const types::SszWeightPath* signed_edge) {
    if (node_info_list.empty() && !signed_edge) {
        return false;
    }

    types::SszRoutingExchangeAddNodeMessage routing_exchange_add_req;

    if (signed_edge) {
        // Use the provided signed edge - need to copy fields manually since SszWeightPath is non-copyable
        types::SszWeightPath edge_copy;
        edge_copy.from_node = ByteListToString(signed_edge->from_node);
        edge_copy.to_node = ByteListToString(signed_edge->to_node);
        edge_copy.weight = ByteListToString(signed_edge->weight);
        edge_copy.rtt = ByteListToString(signed_edge->rtt);
        edge_copy.timestamp = signed_edge->timestamp;
        if (signed_edge->from_node_sig.Size() > 0) {
            auto sig_view = signed_edge->from_node_sig.Acquire();
            edge_copy.from_node_sig = bytes(sig_view.begin(), sig_view.end());
        }
        if (signed_edge->to_node_sig.Size() > 0) {
            auto sig_view = signed_edge->to_node_sig.Acquire();
            edge_copy.to_node_sig = bytes(sig_view.begin(), sig_view.end());
        }
        auto edge_ptr = std::make_shared<types::SszWeightPath>(std::move(edge_copy));
        routing_exchange_add_req.add_pw.PushBack(edge_ptr);
    } else {
        // Create unsigned edge (for old version compatibility)
        uint64_t timestamp =
            std::chrono::duration_cast<std::chrono::milliseconds>(last_update_neighbors_time_.time_since_epoch())
                .count();
        for (const auto& node_info : node_info_list) {
            WeightPath pw{host_node_info_->Xid(), node_info->Xid(), node_info->srtt_, node_info->rtt_, timestamp};
            types::SszWeightPath add_pw;
            add_pw.from_node = pw.from_node_;
            add_pw.to_node = pw.to_node_;
            add_pw.weight = std::to_string(pw.wt_);
            add_pw.rtt = std::to_string(pw.rtt_);
            add_pw.timestamp = pw.timestamp_;
            auto add_pw_ptr = std::make_shared<types::SszWeightPath>(std::move(add_pw));
            routing_exchange_add_req.add_pw.PushBack(add_pw_ptr);
        }
    }

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kRoutingExchangeAddMessage;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->hop_num = 0;
    transport_msg->msg_id = TransportMsgIdIns.Id();

    {
        std::unique_lock<std::mutex> lock(nodes_map_mutex_);
        const auto& all_nodes = nodes_vec_;
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "SendAddNodeRoutingBroadcast target size:%u",
                             all_nodes.size());
        for (const auto& neighbor_node_info : all_nodes) {
            uint32_t spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(neighbor_node_info);
            size_t pack_size =
                ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage>::PackedSize(routing_exchange_add_req,
                                                                                        spec_version);
            std::string msg(pack_size, '\0');
            ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage> view{
                ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};
            auto error = view.Pack(routing_exchange_add_req, spec_version);
            if (error != ssz::SSZError::OK) {
                CUBE_LOG_WARN("SendAddNodeRoutingBroadcast: SerializeToString failed");
                return false;
            }
            transport_msg->msg = msg;
            transport_msg->dest_node = neighbor_node_info->Xid();
            uint32_t status = connection_manager_wrapper_->SendTransportMessage(transport_msg, neighbor_node_info);
            CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "SendAddNodeRoutingBroadcast status:%u dest_node:%s",
                                 status,
                                 HexSubstr(neighbor_node_info->Xid()).c_str());
        }
    }

    return true;
}

// Send handshake message to a specific target node (to_node)
bool CubemliaTable::SendAddNodeRoutingHandshakeMessage(const types::SszWeightPath& edge,
                                                       const NodeInfoPtr& target_node) {
    types::SszRoutingExchangeAddNodeMessage routing_exchange_add_req;
    // Copy fields manually since SszWeightPath is non-copyable
    types::SszWeightPath edge_copy;
    edge_copy.from_node = ByteListToString(edge.from_node);
    edge_copy.to_node = ByteListToString(edge.to_node);
    edge_copy.weight = ByteListToString(edge.weight);
    edge_copy.rtt = ByteListToString(edge.rtt);
    edge_copy.timestamp = edge.timestamp;
    if (edge.from_node_sig.Size() > 0) {
        auto sig_view = edge.from_node_sig.Acquire();
        edge_copy.from_node_sig = bytes(sig_view.begin(), sig_view.end());
    }
    if (edge.to_node_sig.Size() > 0) {
        auto sig_view = edge.to_node_sig.Acquire();
        edge_copy.to_node_sig = bytes(sig_view.begin(), sig_view.end());
    }
    auto edge_ptr = std::make_shared<types::SszWeightPath>(std::move(edge_copy));
    routing_exchange_add_req.add_pw.PushBack(edge_ptr);

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kRoutingExchangeAddMessage;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->hop_num = 0;
    transport_msg->msg_id = TransportMsgIdIns.Id();

    uint32_t spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(target_node);
    size_t pack_size =
        ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage>::PackedSize(routing_exchange_add_req, spec_version);
    std::string msg(pack_size, '\0');
    ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage> view{
        ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};
    auto error = view.Pack(routing_exchange_add_req, spec_version);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("SendAddNodeRoutingHandshakeMessage: SerializeToString failed");
        return false;
    }
    transport_msg->msg = msg;
    transport_msg->dest_node = target_node->Xid();

    CUBE_LOG_INFO("SendAddNodeRoutingHandshakeMessage: sending handshake to to_node=%s, from_node=%s",
                  HexSubstr(target_node->Xid()).c_str(),
                  HexSubstr(host_node_info_->Xid()).c_str());

    uint32_t status = connection_manager_wrapper_->SendTransportMessage(transport_msg, target_node);
    return status == 0;
}

bool CubemliaTable::SendDelNodeRoutingMessage(const std::vector<NodeInfoPtr>& node_info_list) {
    if (node_info_list.empty()) {
        return false;
    }

    uint64_t timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(last_update_neighbors_time_.time_since_epoch()).count();
    types::SszRoutingExchangeDelNodeMessage routing_exchange_del_req;

    // Get keypair for signing edges
    mycrypto::Keypair keypair;
    auto transport = connection_manager_wrapper_->GetTransport();
    if (transport) {
        keypair = transport->GetKeypair();
    }

    // Check if any neighbor supports spec_version >= 1 (dual-confirmation)
    bool need_signature = false;
    {
        std::unique_lock<std::mutex> lock(nodes_map_mutex_);
        for (const auto& neighbor_node_info : nodes_vec_) {
            uint32_t spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(neighbor_node_info);
            if (spec_version >= 1) {
                need_signature = true;
                break;
            }
        }
    }

    for (const auto& node_info : node_info_list) {
        WeightPath pw{host_node_info_->Xid(), node_info->Xid(), timestamp};
        types::SszWeightPath del_pw;
        del_pw.from_node = pw.from_node_;
        del_pw.to_node = pw.to_node_;
        del_pw.weight = std::to_string(pw.wt_);
        del_pw.rtt = std::to_string(pw.rtt_);
        del_pw.timestamp = pw.timestamp_;

        // Sign the edge (dual-confirmation mechanism)
        // Only sign if at least one neighbor supports spec_version >= 1
        // We are from_node, so we sign as from_node
        if (need_signature && transport && keypair.type_ != mycrypto::KeyType::UNKNOWN) {
            bytes signature;
            if (SignEdge(keypair, pw.from_node_, pw.to_node_, pw.wt_, pw.rtt_, pw.timestamp_, signature)) {
                del_pw.from_node_sig = signature;
            } else {
                CUBE_LOG_WARN("SendDelNodeRoutingMessage: failed to sign edge");
            }
            // Note: to_node_sig should be obtained from the neighbor during Ping/Pong exchange
            // For now, we leave it empty - the receiver will verify what's available
        }

        auto del_pw_ptr = std::make_shared<types::SszWeightPath>(std::move(del_pw));
        routing_exchange_del_req.del_pw.PushBack(del_pw_ptr);
    }

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kRoutingExchangeDelMessage;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->hop_num = 0;
    transport_msg->msg_id = TransportMsgIdIns.Id();

    {
        std::unique_lock<std::mutex> lock(nodes_map_mutex_);
        const auto& all_nodes = nodes_vec_;
        // auto all_nodes = GetAllNeighbor();
        for (const auto& neighbor_node_info : all_nodes) {
            uint32_t spec_version = connection_manager_wrapper_->GetLowerSpecversionFromNodeInfo(neighbor_node_info);
            size_t pack_size =
                ssz::SSZObjectView<types::SszRoutingExchangeDelNodeMessage>::PackedSize(routing_exchange_del_req,
                                                                                        spec_version);
            std::string msg(pack_size, '\0');
            ssz::SSZObjectView<types::SszRoutingExchangeDelNodeMessage> view{
                ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};
            auto error = view.Pack(routing_exchange_del_req, spec_version);
            if (error != ssz::SSZError::OK) {
                CUBE_LOG_WARN("SszRoutingExchangeDelNodeMessage SerializeToString failed");
                return false;
            }
            transport_msg->msg = msg;
            transport_msg->dest_node = neighbor_node_info->Xid();
            uint32_t status = connection_manager_wrapper_->SendTransportMessage(transport_msg, neighbor_node_info);
            CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                                 "SendDelNodeRoutingMessage status:%u dest_node:%s",
                                 status,
                                 HexSubstr(neighbor_node_info->Xid()).c_str());
        }
    }

    return true;
}

// query next route path from {host_node} to {dest_node_id}
NodeInfoPtr CubemliaTable::QueryNextRouteNode(const NodeInfoPtr& node_info, UnicastType unicast_type) {
    return QueryNextRouteNode(node_info->Xid(), unicast_type);
}

// query next route path from {host_node} to {dest_node_id}
NodeInfoPtr CubemliaTable::QueryNextRouteNode(const std::string& xid, UnicastType unicast_type) {
    // first check node in neighbor table or not?
    auto node_info = QueryNode(xid);
    if (node_info) {
        // directlly connected
        return node_info;
    }

    // not set route_list, only using next path from each node
    std::string next_xid;
    if (unicast_type == kUnicastBfs1PathTree) {
        next_xid = routing_strategy_->QueryNextRoutePath(xid, "bfs1");
    } else if (unicast_type == kUnicastBfs2PathTree) {
        next_xid = routing_strategy_->QueryNextRoutePath(xid, "bfs2");
    } else if (unicast_type == kUnicastBfs3PathTree) {
        next_xid = routing_strategy_->QueryNextRoutePath(xid, "bfs3");
    } else {
        // unicast_options_.type_ == kUnicastShortestPathTree
        next_xid = routing_strategy_->QueryNextRoutePath(xid, "spt");
    }

    if (next_xid.empty()) {
        char alarm_info_buf[256];
        bzero(alarm_info_buf, 256);
        snprintf(alarm_info_buf,
                 sizeof(alarm_info_buf),
                 "QueryNextRouteNode failed from:%s to:%s of unicast_type:%u",
                 HexEncode(host_node_info_->Xid()).c_str(),
                 HexEncode(xid).c_str(),
                 unicast_options_.type_);  // NOLINT
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()), alarm_info_buf);

        // add to admin
        if (cube_admin_) {
            cube_admin_->GetCubeAlarmCenter()->AddAlarm(host_node_info_->Xid(),
                                                        "query_next_route",
                                                        std::string(alarm_info_buf));
        }

        {
            std::map<std::string, std::string> label_map;
            label_map["netid"] = HexEncode(host_node_info_->GetKadKeyPrefix());
            label_map["dest_node"] = HexEncode(xid);
            CETINA_COUNTER_INC_WITH_LABELS(K_CUBENET_QUERY_ROUTE_FAILED_NUM, label_map);
        }

        return nullptr;
    }

    node_info = QueryNode(next_xid);
    return node_info;
}

// send message from src to dest using shortest path which query from neighbor table
// attention: maybe msg will relay during more than one nodes
// for now, only build routing in DEFAULT_CHAIN_ID
uint32_t CubemliaTable::SendToClosestNode(const std::shared_ptr<types::TransportMessage>& message) {
    if (message->msg_id == 0) {
        message->msg_id = TransportMsgIdIns.Id();
    }

    if (ByteListToString(message->dest_node) == host_node_info_->Xid()) {
        CUBE_LOG_WARN("SendToClosestNode failed, abort send to self of msg_id:%u", message->msg_id);
        return CubeErrorCode::kSendToSelf;
    }

    auto node_info = QueryNode(ByteListToString(message->dest_node));
    if (node_info) {
        // directlly connected
        return connection_manager_wrapper_->SendTransportMessage(message, node_info);
    } else {
        if (routing_options_.p2p_mesh_type_ == kFullMesh) {
            CUBE_LOG_WARN("SendToClosestNode failed, query next route failed of msg_id:%u dest_node:%s ",
                          message->msg_id,
                          HexSubstr(ByteListToString(message->dest_node)).c_str());
        }
    }

    if (message->unicast_type == kUnicastShortestBfsPathTree) {
        uint32_t spt_result = CubeErrorCode::kError;
        do {
            auto next_node = QueryNextRouteNode(ByteListToString(message->dest_node), kUnicastShortestPathTree);
            if (!next_node) {
                CUBE_LOG_WARN(
                    "SendToClosestNode failed, query next route failed of msg_id:%u hop_num:%u "
                    "unicast_type:%u",
                    message->msg_id,
                    message->hop_num,
                    message->unicast_type);
                spt_result = CubeErrorCode::kRouteNotFound;
                break;
            }
            auto next_node_info = QueryNode(next_node->Xid());
            if (!next_node_info) {
                CUBE_LOG_WARN(
                    "SendToClosestNode failed, query next route failed of msg_id:%u hop_num:%u "
                    "unicast_type:%u",
                    message->msg_id,
                    message->hop_num,
                    message->unicast_type);
                spt_result = CubeErrorCode::kRouteNotFound;
                break;
            }

            if (next_node->Xid() == ByteListToString(message->src_node)) {
                CUBE_LOG_WARN(
                    "SendToClosestNode failed, query next route failed because send to src_node:%s, "
                    "dest_node:%s msg_id:%u msg_size:%u msg_type:%u hop_num:%u priority:%u send_time:%u",
                    HexSubstr(ByteListToString(message->src_node)).c_str(),
                    HexSubstr(ByteListToString(message->dest_node)).c_str(),
                    message->msg_id,
                    ByteListToString(message->msg).size(),
                    message->msg_type,
                    message->hop_num,
                    message->priority,
                    message->send_time);

                {
                    auto label = std::make_pair("broadcast_or_unicast", "unicast");
                    CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_CIRCLE_HAPPEN_MSG_NUM, label);
                }
                return CubeErrorCode::kRouteNotFound;
            }

            message->unicast_type = kUnicastShortestPathTree;
            spt_result = connection_manager_wrapper_->SendTransportMessage(message, next_node_info);
        } while (0);

        uint32_t bfs_result = CubeErrorCode::kError;
        do {
            auto next_node = QueryNextRouteNode(ByteListToString(message->dest_node), kUnicastBfs1PathTree);
            if (!next_node) {
                CUBE_LOG_WARN(
                    "SendToClosestNode failed, query next route failed of msg_id:%u hop_num:%u "
                    "unicast_type:%u",
                    message->msg_id,
                    message->hop_num,
                    message->unicast_type);
                bfs_result = CubeErrorCode::kRouteNotFound;
                break;
            }
            auto next_node_info = QueryNode(next_node->Xid());
            if (!next_node_info) {
                CUBE_LOG_WARN(
                    "SendToClosestNode failed, query next route failed of msg_id:%u hop_num:%u "
                    "unicast_type:%u",
                    message->msg_id,
                    message->hop_num,
                    message->unicast_type);
                bfs_result = CubeErrorCode::kRouteNotFound;
                break;
            }

            if (next_node->Xid() == ByteListToString(message->src_node)) {
                CUBE_LOG_WARN(
                    "SendToClosestNode failed, query next route failed because send to src_node:%s, "
                    "dest_node:%s msg_id:%u msg_size:%u msg_type:%u hop_num:%u priority:%u send_time:%u",
                    HexSubstr(ByteListToString(message->src_node)).c_str(),
                    HexSubstr(ByteListToString(message->dest_node)).c_str(),
                    message->msg_id,
                    ByteListToString(message->msg).size(),
                    message->msg_type,
                    message->hop_num,
                    message->priority,
                    message->send_time);

                {
                    auto label = std::make_pair("broadcast_or_unicast", "unicast");
                    CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_CIRCLE_HAPPEN_MSG_NUM, label);
                }
                return CubeErrorCode::kRouteNotFound;
            }

            message->unicast_type = kUnicastBfs1PathTree;
            bfs_result = connection_manager_wrapper_->SendTransportMessage(message, next_node_info);
        } while (0);

        if ((spt_result == CubeErrorCode::kSuccess) || (bfs_result == CubeErrorCode::kSuccess)) {
            return CubeErrorCode::kSuccess;
        }
        return CubeErrorCode::kRouteNotFound;

    } else {
        auto next_node = QueryNextRouteNode(ByteListToString(message->dest_node), UnicastType(message->unicast_type));
        if (!next_node) {
            CUBE_LOG_WARN("SendToClosestNode failed, query next route failed of msg_id:%u hop_num:%u",
                          message->msg_id,
                          message->hop_num);
            return CubeErrorCode::kRouteNotFound;
        }
        auto next_node_info = QueryNode(next_node->Xid());
        if (!next_node_info) {
            CUBE_LOG_WARN("SendToClosestNode failed, query next route failed of msg_id:%u hop_num:%u",
                          message->msg_id,
                          message->hop_num);
            return CubeErrorCode::kRouteNotFound;
        }

        if (next_node->Xid() == ByteListToString(message->src_node)) {
            CUBE_LOG_WARN(
                "SendToClosestNode failed, query next route failed because send to src_node:%s, "
                "dest_node:%s msg_id:%u msg_size:%u msg_type:%u hop_num:%u priority:%u send_time:%u",
                HexSubstr(ByteListToString(message->src_node)).c_str(),
                HexSubstr(ByteListToString(message->dest_node)).c_str(),
                message->msg_id,
                ByteListToString(message->msg).size(),
                message->msg_type,
                message->hop_num,
                message->priority,
                message->send_time);

            {  // metrics
                auto label = std::make_pair("broadcast_or_unicast", "unicast");
                CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_CIRCLE_HAPPEN_MSG_NUM, label);
            }
            return CubeErrorCode::kRouteNotFound;
        }

        return connection_manager_wrapper_->SendTransportMessage(message, next_node_info);
    }

    // should not come here
    return CubeErrorCode::kRouteNotFound;
}

uint32_t CubemliaTable::SendMessage(KadKey dest_node,
                                    std::shared_ptr<bytes> msg,
                                    uint32_t raw_data_type,
                                    uint32_t priority,
                                    uint32_t msg_id,
                                    P2pContext ctx) {
    if ((dest_node.GetKadKeyPrefix() != host_node_info_->GetKadKeyPrefix())
        || (dest_node.Get() == host_node_info_->Xid())) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                             "SendMessage failed, kadkeyprefix not match or send to self");
        return CubeErrorCode::kSendToSelf;
    }

    auto transport_message = std::make_shared<types::TransportMessage>();
    if (msg_id == 0) {
        transport_message->msg_id = TransportMsgIdIns.Id();
    } else {
        transport_message->msg_id = msg_id;
    }
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint32_t send_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    auto send_time = static_cast<uint32_t>(send_timestamp & 0xFFFFFFFF);
    transport_message->send_time = send_time;
    transport_message->src_node = host_node_info_->Xid();
    transport_message->dest_node = dest_node.Get();
    transport_message->hop_num = 0;
    transport_message->msg_type = raw_data_type;
    transport_message->kadkey_prefix = host_node_info_->GetKadKeyPrefix();

    types::P2pContextMessage p2p_context_msg;
    p2p_context_msg.trace_id = ctx.trace_id_;
    p2p_context_msg.block_height = ctx.block_height_;
    p2p_context_msg.consensus_round = ctx.consensus_round_;
    p2p_context_msg.priority = ctx.priority_;
    size_t pack_size = ssz::SSZObjectView<types::P2pContextMessage>::PackedSize(p2p_context_msg, 0);
    bytes msg_data;
    msg_data.resize(pack_size);
    auto view = ssz::SSZObjectView<types::P2pContextMessage>(ssz::Buffer{msg_data.data(), msg_data.size()});
    auto error = view.Pack(p2p_context_msg, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("P2pContextMessage SerializeToString failed");
        return CubeErrorCode::kSszError;
    }
    transport_message->reserved1 = msg_data;

    std::string msg_str(reinterpret_cast<const char*>(msg->data()), msg->size());
    transport_message->msg = std::move(msg_str);
    if (priority > NetworkPriority::kLEVEL3) {
        priority = NetworkPriority::kLEVEL3;
    }
    transport_message->priority = priority;
    transport_message->unicast_type = static_cast<uint32_t>(unicast_options_.type_);

    auto trace_id = ctx.trace_id_;
    auto p2p_priority = ctx.priority_;
    auto block_height = ctx.block_height_;
    auto consensus_round = ctx.consensus_round_;
    auto node_id = static_cast<uint16_t>(trace_id >> 48);
    auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
    auto counter = static_cast<uint32_t>(trace_id & 0xFFFFFFFF);
    CUBE_LOG_DEBUG(
        "unicast msg,  node_id[%u], trace_id[%u], msg_type %u, counter %u  priority %u, block_height %u, "
        "consensus_round %u",
        node_id,
        trace_id,
        p2p_msg_type,
        counter,
        p2p_priority,
        block_height,
        consensus_round);

    return SendToClosestNode(transport_message);
}

uint32_t CubemliaTable::SendDirectMessage(KadKey dest_node,
                                          std::shared_ptr<bytes> msg,
                                          uint32_t raw_data_type,
                                          uint32_t priority,
                                          uint32_t msg_id,
                                          P2pContext ctx) {
    if ((dest_node.GetKadKeyPrefix() != host_node_info_->GetKadKeyPrefix())
        || (dest_node.Get() == host_node_info_->Xid())) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "SendMessage failed, kadkeyprefix not match or send to self");
        return CubeErrorCode::kSendToSelf;
    }

    auto transport_message = std::make_shared<types::TransportMessage>();
    if (msg_id == 0) {
        transport_message->msg_id = TransportMsgIdIns.Id();
    } else {
        transport_message->msg_id = msg_id;
    }
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint32_t send_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    auto send_time = static_cast<uint32_t>(send_timestamp & 0xFFFFFFFF);
    transport_message->send_time = send_time;
    transport_message->src_node = host_node_info_->Xid();
    transport_message->dest_node = dest_node.Get();
    transport_message->hop_num = 0;
    transport_message->msg_type = raw_data_type;
    transport_message->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    std::string msg_str(reinterpret_cast<const char*>(msg->data()), msg->size());
    transport_message->msg = std::move(msg_str);

    types::P2pContextMessage p2p_context_msg;
    p2p_context_msg.trace_id = ctx.trace_id_;
    p2p_context_msg.block_height = ctx.block_height_;
    p2p_context_msg.priority = ctx.priority_;
    size_t pack_size = ssz::SSZObjectView<types::P2pContextMessage>::PackedSize(p2p_context_msg, 0);
    bytes msg_data;
    msg_data.resize(pack_size);
    auto view = ssz::SSZObjectView<types::P2pContextMessage>(ssz::Buffer{msg_data.data(), msg_data.size()});
    auto error = view.Pack(p2p_context_msg, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("TransportHandshake SerializeToString failed");
        return CubeErrorCode::kSszError;
    }
    transport_message->reserved1 = msg_data;

    if (priority > NetworkPriority::kLEVEL3) {
        priority = NetworkPriority::kLEVEL3;
    }
    transport_message->priority = priority;

    if (ByteListToString(transport_message->dest_node) == host_node_info_->Xid()) {
        CUBE_LOG_WARN("SendDirectMessage failed, abort send to self");
        return CubeErrorCode::kSendToSelf;
    }

    auto next_node = QueryNextRouteNode(ByteListToString(transport_message->dest_node));
    if (!next_node || (next_node->Xid() != ByteListToString(transport_message->dest_node))) {
        CUBE_LOG_WARN("query next route in host:%s from:%s to:%s error, or not directly",
                      HexSubstr(host_node_info_->Xid()).c_str(),
                      HexSubstr(ByteListToString(transport_message->src_node)).c_str(),
                      HexSubstr(ByteListToString(transport_message->dest_node)).c_str());
        return CubeErrorCode::kRouteNotFound;
    }

    auto trace_id = ctx.trace_id_;
    auto p2p_priority = ctx.priority_;
    auto block_height = ctx.block_height_;
    auto consensus_round = ctx.consensus_round_;
    auto node_id = static_cast<uint16_t>(trace_id >> 48);
    auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
    auto counter = static_cast<uint32_t>(trace_id & 0xFFFFFFFF);
    CUBE_LOG_DEBUG(
        "unicast msg,  node_id[%u], trace_id[%u], msg_type %u, counter %u  priority %u, block_height %u, "
        "consensus_round %u",
        node_id,
        trace_id,
        p2p_msg_type,
        counter,
        p2p_priority,
        block_height,
        consensus_round);

    return connection_manager_wrapper_->SendTransportMessage(transport_message, next_node);
}

std::vector<NodeInfoPtr> CubemliaTable::GetMstSubNodes() {
    std::vector<NodeInfoPtr> mst_subnodes;
    auto mst_subnodes_vec = routing_strategy_->MstSubNodes();

    std::unique_lock<std::mutex> lock(nodes_map_mutex_);

    for (const auto& xid : mst_subnodes_vec) {
        auto ifind = nodes_map_.find(xid);
        if (ifind != nodes_map_.end()) {
            mst_subnodes.push_back(ifind->second);
        } else {
            CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                "can not found mst subnode of node_id:%s",
                                HexSubstr(xid).c_str());
        }
    }

    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()), "GetMstSubNodes return %zu nodes", mst_subnodes.size());
    return mst_subnodes;
}

void CubemliaTable::HandleRoutingExchangeMessage(const std::shared_ptr<DeliverSession>& session,
                                                 const std::shared_ptr<types::TransportMessage>& message) {
    if (routing_options_.p2p_mesh_type_ == kFullMesh) {
        CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandleRoutingExchangeMessage failed, fullmesh p2p no need routingexchange of "
                            "msg_type:%u",
                            message->msg_type);
        return;
    }

    if (ByteListToString(message->kadkey_prefix) != host_node_info_->GetKadKeyPrefix()) {
        CUBE_LOG_WARN("HandleRoutingExchangeMessage failed, kadkey_prefix:%s not match host kadkey_prefix:%s",
                      HexEncode(ByteListToString(message->kadkey_prefix)).c_str(),
                      HexEncode(host_node_info_->GetKadKeyPrefix()).c_str());
        return;
    }

    if (message->msg_type == kRoutingExchangeAddMessage) {
        HandleRoutingExchangeAddMessage(session, message);
    } else if (message->msg_type == kRoutingExchangeDelMessage) {
        HandleRoutingExchangeDelMessage(session, message);
    } else if (message->msg_type == kRoutingExchangeSyncMessage) {
        HandleRoutingExchangeSyncMessage(session, message);
    } else if (message->msg_type == kRoutingExchangeHashReqMessage) {
        HandleRoutingExchangeHashReqMessage(session, message);
    } else if (message->msg_type == kRoutingExchangeHashRspMessage) {
        HandleRoutingExchangeHashRspMessage(session, message);
    } else {
        CUBE_LOG_WARN("HandleRoutingExchangeMessage failed of invalid msg type %u", message->msg_type);
    }

    return;
}

void CubemliaTable::HandleRoutingExchangeAddMessage(const std::shared_ptr<DeliverSession>& session,
                                                    const std::shared_ptr<types::TransportMessage>& message) {
    if (message->msg_type != kRoutingExchangeAddMessage) {
        return;
    }

    types::SszRoutingExchangeAddNodeMessage routing_exchange_add_req;
    // Use Data() and Size() to access ByteList data without Acquire<string>() assertion
    std::vector<uint8_t> buf(message->msg.Data(), message->msg.Data() + message->msg.Size());
    auto error = ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage>(ssz::Buffer{buf.data(), buf.size()})
                     .Unpack(routing_exchange_add_req, session ? session ? session->GetLowerSpecversion() : 1 : 1);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN(
            "HandleRoutingExchangeAddMessage failed, SszRoutingExchangeAddNodeMessage "
            "ParseFromString failed");
        return;
    }

    uint32_t sender_spec_version = session ? session ? session->GetLowerSpecversion() : 1 : 1;

    for (size_t i = 0; i < routing_exchange_add_req.add_pw.Size(); ++i) {
        auto add_pw = routing_exchange_add_req.add_pw[i];
        std::string from_node = ByteListToString(add_pw->from_node);
        std::string to_node = ByteListToString(add_pw->to_node);
        bool has_from_sig = add_pw->from_node_sig.Size() > 0;
        bool has_to_sig = add_pw->to_node_sig.Size() > 0;

        float weight = 0.0f, rtt = 0.0f;
        std::string weight_str = ByteListToString(add_pw->weight);
        std::string rtt_str = ByteListToString(add_pw->rtt);
        if (!SafeParseFloat(weight_str, weight) || !SafeParseFloat(rtt_str, rtt)) {
            CUBE_LOG_WARN("HandleRoutingExchangeAddMessage: invalid weight:%s or rtt:%s, skipping edge",
                          weight_str.c_str(),
                          rtt_str.c_str());
            continue;
        }

        // Dual-confirmation handshake flow:
        // Case 1: We are to_node, only from_node_sig present -> handshake request
        // Case 2: We are from_node, both signatures present -> handshake response, broadcast
        // Case 3: We are third party, both signatures present -> verify and add to routing table
        // Case 4: No signatures (sender has no keypair) -> add directly for backward compatibility
        // Case 5: Partial signature (only one sig) -> reject for security

        if (sender_spec_version >= 1 && (has_from_sig || has_to_sig)) {
            // Case 1: Handshake request - we are to_node, need to sign to_node_sig
            if (to_node == host_node_info_->Xid() && has_from_sig && !has_to_sig) {
                CUBE_LOG_INFO("HandleRoutingExchangeAddMessage: received handshake request, from_node=%s, to_node=%s",
                              HexSubstr(from_node).c_str(),
                              HexSubstr(to_node).c_str());
                HandleHandshakeRequest(session, *add_pw);
                continue;
            }

            // Case 2: Handshake response - we are from_node, both signatures present
            if (from_node == host_node_info_->Xid() && has_from_sig && has_to_sig) {
                CUBE_LOG_INFO("HandleRoutingExchangeAddMessage: received handshake response, from_node=%s, to_node=%s",
                              HexSubstr(from_node).c_str(),
                              HexSubstr(to_node).c_str());
                HandleHandshakeResponse(session, *add_pw);
                continue;
            }

            // Case 3: Third party - verify both signatures before adding
            if (has_from_sig && has_to_sig) {
                // Convert signatures to bytes using Data() and Size() instead of Acquire()
                bytes from_sig(add_pw->from_node_sig.Data(),
                               add_pw->from_node_sig.Data() + add_pw->from_node_sig.Size());
                bytes to_sig(add_pw->to_node_sig.Data(), add_pw->to_node_sig.Data() + add_pw->to_node_sig.Size());

                bool sig_valid =
                    VerifyEdgeSignatures(from_node, to_node, weight, rtt, add_pw->timestamp, from_sig, to_sig);
                if (!sig_valid) {
                    std::string src_node_str = ByteListToString(message->src_node);
                    CUBE_LOG_ERROR(
                        "HandleRoutingExchangeAddMessage: third party signature verification failed! "
                        "Possible malicious edge from_node=%s, to_node=%s, sender=%s",
                        HexSubstr(from_node).c_str(),
                        HexSubstr(to_node).c_str(),
                        HexSubstr(src_node_str).c_str());
                    // Log security event but don't disconnect - we're a third party
                    if (cube_admin_) {
                        std::string alarm_info = "Invalid edge signature from_node=" + HexSubstr(from_node)
                                                 + ", to_node=" + HexSubstr(to_node)
                                                 + ", sender=" + HexSubstr(src_node_str);
                        cube_admin_->GetCubeAlarmCenter()->AddAlarm(host_node_info_->Xid(),
                                                                    "invalid_edge_signature",
                                                                    alarm_info);
                    }
                    continue;
                }
                CUBE_LOG_INFO("HandleRoutingExchangeAddMessage: third party verified edge, from_node=%s, to_node=%s",
                              HexSubstr(from_node).c_str(),
                              HexSubstr(to_node).c_str());
            } else {
                // Case 5: Partial signature - reject for security
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeAddMessage: edge has partial signature (from_sig=%d, to_sig=%d), "
                    "rejecting for security, from_node=%s, to_node=%s",
                    has_from_sig,
                    has_to_sig,
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str());
                continue;
            }
        } else {
            // Case 4: No signatures (sender has no keypair or old version)
            // For spec_version >= 1, reject unsigned messages for security
            if (sender_spec_version >= 1) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeAddMessage: spec_version >= 1 but no signatures, "
                    "rejecting for security, from_node=%s, to_node=%s",
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str());
                continue;
            }
            // For spec_version == 0, allow for backward compatibility
            CUBE_LOG_DEBUG(
                "HandleRoutingExchangeAddMessage: no signatures (sender has no keypair or old version), "
                "allowing for backward compatibility, from_node=%s, to_node=%s",
                HexSubstr(from_node).c_str(),
                HexSubstr(to_node).c_str());
        }

        // Add edge to routing table
        WeightPath pw{from_node, to_node, weight, rtt, add_pw->timestamp};
        routing_strategy_->AddNode(pw);
    }

    return;
}

// Handle handshake request: to_node signs and sends back to from_node
void CubemliaTable::HandleHandshakeRequest(const std::shared_ptr<DeliverSession>& session,
                                           const types::SszWeightPath& edge) {
    std::string from_node = ByteListToString(edge.from_node);
    std::string to_node = ByteListToString(edge.to_node);

    // Verify we are the to_node
    if (to_node != host_node_info_->Xid()) {
        CUBE_LOG_WARN("HandleHandshakeRequest: we are not to_node, from_node=%s, to_node=%s",
                      HexSubstr(from_node).c_str(),
                      HexSubstr(to_node).c_str());
        return;
    }

    // Check timestamp validity to prevent replay attacks
    // Note: timestamp is in milliseconds, same as WeightPath uses
    uint64_t current_time =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    int64_t age = static_cast<int64_t>(current_time) - static_cast<int64_t>(edge.timestamp);

    if (age < 0) {
        CUBE_LOG_WARN(
            "HandleHandshakeRequest: timestamp is in the future, from_node=%s, to_node=%s, "
            "timestamp=%llu, current_time=%llu, rejecting handshake",
            HexSubstr(from_node).c_str(),
            HexSubstr(to_node).c_str(),
            edge.timestamp,
            current_time);
        HandleSecurityViolation(from_node, "handshake_timestamp_future");
        return;
    }
    if (age > kSignatureMaxAgeMs) {
        CUBE_LOG_WARN(
            "HandleHandshakeRequest: signature expired, from_node=%s, to_node=%s, "
            "timestamp=%llu, current_time=%llu, age=%lld ms, max_age=%u ms, rejecting handshake",
            HexSubstr(from_node).c_str(),
            HexSubstr(to_node).c_str(),
            edge.timestamp,
            current_time,
            age,
            kSignatureMaxAgeMs);
        return;
    }

    // Verify from_node_sig is present
    if (edge.from_node_sig.Size() == 0) {
        CUBE_LOG_WARN("HandleHandshakeRequest: missing from_node_sig, from_node=%s, to_node=%s",
                      HexSubstr(from_node).c_str(),
                      HexSubstr(to_node).c_str());
        HandleSecurityViolation(from_node, "handshake_missing_from_node_sig");
        return;
    }

    // Verify from_node_sig
    float weight = 0.0f, rtt = 0.0f;
    SafeParseFloat(ByteListToString(edge.weight), weight);
    SafeParseFloat(ByteListToString(edge.rtt), rtt);

    // Get from_node pubkey using GetNodePubkey which can find pubkeys from various sources
    std::string from_pubkey = GetNodePubkey(from_node);
    if (from_pubkey.empty()) {
        CUBE_LOG_WARN("HandleHandshakeRequest: from_node has no pubkey, from_node=%s", HexSubstr(from_node).c_str());
        return;
    }

    // Convert signature using Data() and Size() instead of Acquire()
    bytes from_sig(edge.from_node_sig.Data(), edge.from_node_sig.Data() + edge.from_node_sig.Size());
    if (!VerifyEdgeSignature(from_pubkey, from_node, to_node, weight, rtt, edge.timestamp, from_sig)) {
        CUBE_LOG_WARN(
            "HandleHandshakeRequest: from_node_sig verification failed, from_node=%s, to_node=%s, "
            "weight=%.4f, rtt=%.4f, timestamp=%lu, pubkey_len=%zu, sig_len=%zu",
            HexSubstr(from_node).c_str(),
            HexSubstr(to_node).c_str(),
            weight,
            rtt,
            edge.timestamp,
            from_pubkey.size(),
            from_sig.size());
        HandleSecurityViolation(from_node, "handshake_invalid_from_node_sig");
        return;
    }

    CUBE_LOG_INFO("HandleHandshakeRequest: from_node_sig verified OK, from_node=%s, to_node=%s",
                  HexSubstr(from_node).c_str(),
                  HexSubstr(to_node).c_str());

    // Get keypair for signing
    mycrypto::Keypair keypair;
    auto transport = connection_manager_wrapper_->GetTransport();
    if (!transport) {
        CUBE_LOG_WARN("HandleHandshakeRequest: invalid transport");
        return;
    }

    keypair = transport->GetKeypair();
    if (keypair.type_ == mycrypto::KeyType::UNKNOWN) {
        CUBE_LOG_WARN("HandleHandshakeRequest: no valid keypair for signing");
        return;
    }

    // Sign as to_node
    bytes signature;
    if (!SignEdge(keypair, from_node, to_node, weight, rtt, edge.timestamp, signature)) {
        CUBE_LOG_ERROR("HandleHandshakeRequest: failed to sign edge, possible key issue");
        // Security violation: signing failed, remove from_node as it might be malicious
        HandleSecurityViolation(from_node, "signing_failed_in_handshake");
        return;
    }

    // Create response edge with both signatures
    types::SszWeightPath response_edge;
    response_edge.from_node = from_node;
    response_edge.to_node = to_node;
    response_edge.weight = ByteListToString(edge.weight);
    response_edge.rtt = ByteListToString(edge.rtt);
    response_edge.timestamp = edge.timestamp;
    // Copy from_node_sig
    response_edge.from_node_sig = from_sig;
    response_edge.to_node_sig = signature;

    CUBE_LOG_INFO("HandleHandshakeRequest: signed to_node_sig, sending response to from_node=%s",
                  HexSubstr(from_node).c_str());

    // Get from_node info to send response
    auto from_node_info = QueryNode(from_node);
    if (!from_node_info) {
        // Try to get from_node info from connection manager
        auto cms = connection_manager_wrapper_->GetAllConnectionManager();
        std::string nid = GetNidFromXid(from_node);
        for (const auto& cm : cms) {
            auto all_nodes = cm->GetAllNodes();
            auto it = all_nodes.find(nid);
            if (it != all_nodes.end() && it->second) {
                from_node_info = it->second;
                break;
            }
        }
    }
    if (!from_node_info) {
        CUBE_LOG_WARN("HandleHandshakeRequest: from_node not found for sending response, from_node=%s",
                      HexSubstr(from_node).c_str());
        return;
    }

    // Send handshake response back to from_node
    SendAddNodeRoutingHandshakeMessage(response_edge, from_node_info);
}

// Handle handshake response: from_node broadcasts fully signed edge to all neighbors
void CubemliaTable::HandleHandshakeResponse(const std::shared_ptr<DeliverSession>& session,
                                            const types::SszWeightPath& edge) {
    std::string from_node = ByteListToString(edge.from_node);
    std::string to_node = ByteListToString(edge.to_node);

    // Verify we are the from_node
    if (from_node != host_node_info_->Xid()) {
        CUBE_LOG_WARN("HandleHandshakeResponse: we are not from_node, from_node=%s, to_node=%s",
                      HexSubstr(from_node).c_str(),
                      HexSubstr(to_node).c_str());
        return;
    }

    // Verify both signatures
    float weight = 0.0f, rtt = 0.0f;
    SafeParseFloat(ByteListToString(edge.weight), weight);
    SafeParseFloat(ByteListToString(edge.rtt), rtt);

    // Convert signatures to bytes using Data() and Size() instead of Acquire()
    bytes from_sig(edge.from_node_sig.Data(), edge.from_node_sig.Data() + edge.from_node_sig.Size());
    bytes to_sig(edge.to_node_sig.Data(), edge.to_node_sig.Data() + edge.to_node_sig.Size());

    bool sig_valid = VerifyEdgeSignatures(from_node, to_node, weight, rtt, edge.timestamp, from_sig, to_sig);
    if (!sig_valid) {
        CUBE_LOG_ERROR("HandleHandshakeResponse: signature verification failed, possible attack from to_node");
        // Security violation: signature verification failed, remove to_node
        HandleSecurityViolation(to_node, "signature_verification_failed");
        return;
    }

    // Remove from pending handshakes since handshake completed successfully
    {
        std::lock_guard<std::mutex> lock(pending_handshakes_mutex_);
        pending_handshakes_.erase(to_node);
    }

    CUBE_LOG_INFO("HandleHandshakeResponse: handshake complete, broadcasting fully signed edge to all neighbors");

    // Add edge to our own routing table first
    WeightPath pw{from_node, to_node, weight, rtt, edge.timestamp};
    routing_strategy_->AddNode(pw);

    // Broadcast fully signed edge to all neighbors
    SendAddNodeRoutingBroadcast({}, &edge);
}

// Get node pubkey by xid - tries neighbor table first, then all known nodes
std::string CubemliaTable::GetNodePubkey(const std::string& node_xid) {
    // First check if this is our own node - return our own pubkey
    if (host_node_info_ && node_xid == host_node_info_->Xid()) {
        auto transport = connection_manager_wrapper_->GetTransport();
        if (transport) {
            mycrypto::Keypair keypair = transport->GetKeypair();
            if (keypair.type_ != mycrypto::KeyType::UNKNOWN) {
                bytes pubkey_bytes;
                if (keypair.GetPublicKey(pubkey_bytes).ok() && !pubkey_bytes.empty()) {
                    return std::string(pubkey_bytes.begin(), pubkey_bytes.end());
                }
            }
        }
    }

    // Then try neighbor table (QueryNode)
    auto node_info = QueryNode(node_xid);
    if (node_info) {
        std::string pubkey = node_info->GetPubkey();
        if (!pubkey.empty()) {
            return pubkey;
        }
    }

    // If not found in neighbor table, try ConnectionManager::GetAllNodes()
    // This allows us to get pubkey for nodes that are not direct neighbors
    auto transport = connection_manager_wrapper_->GetTransport();
    if (transport) {
        // Get all connection managers and search for the node
        auto cms = connection_manager_wrapper_->GetAllConnectionManager();
        std::string nid = GetNidFromXid(node_xid);
        for (const auto& cm : cms) {
            auto all_nodes = cm->GetAllNodes();
            auto it = all_nodes.find(nid);
            if (it != all_nodes.end() && it->second) {
                std::string pubkey = it->second->GetPubkey();
                if (!pubkey.empty()) {
                    return pubkey;
                }
            }
        }
    }

    return "";
}

// Verify both edge signatures
bool CubemliaTable::VerifyEdgeSignatures(const std::string& from_node,
                                         const std::string& to_node,
                                         float weight,
                                         float rtt,
                                         uint64_t timestamp,
                                         const bytes& from_node_sig,
                                         const bytes& to_node_sig) {
    // Check timestamp validity to prevent replay attacks
    // Note: timestamp is in milliseconds, same as WeightPath uses
    uint64_t current_time =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    int64_t age = static_cast<int64_t>(current_time) - static_cast<int64_t>(timestamp);

    if (age < 0) {
        CUBE_LOG_WARN(
            "VerifyEdgeSignatures: timestamp is in the future, from_node=%s, to_node=%s, "
            "timestamp=%llu, current_time=%llu",
            HexSubstr(from_node).c_str(),
            HexSubstr(to_node).c_str(),
            timestamp,
            current_time);
        return false;
    }

    if (age > kSignatureMaxAgeMs) {
        CUBE_LOG_WARN(
            "VerifyEdgeSignatures: signature expired (replay attack prevention), from_node=%s, to_node=%s, "
            "age=%lld ms, max_age=%u ms",
            HexSubstr(from_node).c_str(),
            HexSubstr(to_node).c_str(),
            age,
            kSignatureMaxAgeMs);
        return false;
    }

    // Get pubkeys using GetNodePubkey which searches both neighbor table and all known nodes
    std::string from_pubkey = GetNodePubkey(from_node);
    std::string to_pubkey = GetNodePubkey(to_node);

    if (from_pubkey.empty() || to_pubkey.empty()) {
        CUBE_LOG_WARN(
            "VerifyEdgeSignatures: missing pubkey, from_node=%s (pubkey_len=%zu), to_node=%s (pubkey_len=%zu)",
            HexSubstr(from_node).c_str(),
            from_pubkey.size(),
            HexSubstr(to_node).c_str(),
            to_pubkey.size());
        return false;
    }

    // Verify from_node_sig
    if (!VerifyEdgeSignature(from_pubkey, from_node, to_node, weight, rtt, timestamp, from_node_sig)) {
        CUBE_LOG_WARN("VerifyEdgeSignatures: from_node_sig verification FAILED, from_node=%s, to_node=%s",
                      HexSubstr(from_node).c_str(),
                      HexSubstr(to_node).c_str());
        return false;
    }

    // Verify to_node_sig
    if (!VerifyEdgeSignature(to_pubkey, from_node, to_node, weight, rtt, timestamp, to_node_sig)) {
        CUBE_LOG_WARN("VerifyEdgeSignatures: to_node_sig verification FAILED, from_node=%s, to_node=%s",
                      HexSubstr(from_node).c_str(),
                      HexSubstr(to_node).c_str());
        return false;
    }

    CUBE_LOG_INFO("VerifyEdgeSignatures: both signatures verified OK, from_node=%s, to_node=%s",
                  HexSubstr(from_node).c_str(),
                  HexSubstr(to_node).c_str());
    return true;
}

// Handle security violation - remove neighbor and disconnect
void CubemliaTable::HandleSecurityViolation(const std::string& node_xid,
                                            const std::string& reason,
                                            bool remove_from_pending) {
    CUBE_LOG_ERROR_TABLE(HexSubstr(host_node_info_->Xid()),
                         "Security violation detected: %s, removing node: %s",
                         reason.c_str(),
                         HexSubstr(node_xid).c_str());

    // Get node info before removal
    NodeInfoPtr node_info = QueryNode(node_xid);
    if (!node_info) {
        CUBE_LOG_WARN("HandleSecurityViolation: node not found in neighbor table: %s", HexSubstr(node_xid).c_str());
        return;
    }

    // Remove from pending handshakes if present (only if caller hasn't already done so)
    if (remove_from_pending) {
        std::lock_guard<std::mutex> lock(pending_handshakes_mutex_);
        pending_handshakes_.erase(node_xid);
    }

    // Remove from neighbor table
    RemoveNode(node_xid);

    // Disconnect the connection
    if (connection_manager_wrapper_) {
        connection_manager_wrapper_->DisconnectNode(node_info, {NetworkPriority::kLEVEL0});
    }

    // Log security event
    if (cube_admin_) {
        std::string alarm_info = "Security violation: " + reason + ", node: " + HexSubstr(node_xid);
        cube_admin_->GetCubeAlarmCenter()->AddAlarm(host_node_info_->Xid(), "security_violation", alarm_info);
    }
}

// Check and cleanup expired pending handshakes
void CubemliaTable::CheckPendingHandshakes() {
    auto now = std::chrono::system_clock::now();
    std::vector<std::string> expired_nodes;

    {
        std::lock_guard<std::mutex> lock(pending_handshakes_mutex_);
        for (auto it = pending_handshakes_.begin(); it != pending_handshakes_.end();) {
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - it->second).count();
            if (elapsed > kHandshakeTimeoutSeconds) {
                CUBE_LOG_WARN("CheckPendingHandshakes: handshake timeout for node: %s, elapsed: %ld seconds",
                              HexSubstr(it->first).c_str(),
                              elapsed);
                expired_nodes.push_back(it->first);
                it = pending_handshakes_.erase(it);
            } else {
                ++it;
            }
        }
    }

    // Handle expired handshakes as security violations
    // Pass false for remove_from_pending since we already removed them above
    for (const auto& node_xid : expired_nodes) {
        HandleSecurityViolation(node_xid, "handshake_timeout", false);
    }
}

void CubemliaTable::HandleRoutingExchangeDelMessage(const std::shared_ptr<DeliverSession>& session,
                                                    const std::shared_ptr<types::TransportMessage>& message) {
    if (message->msg_type != kRoutingExchangeDelMessage) {
        return;
    }

    types::SszRoutingExchangeDelNodeMessage routing_exchange_del_req;

    std::vector<uint8_t> buf(message->msg.Data(), message->msg.Data() + message->msg.Size());
    auto error = ssz::SSZObjectView<types::SszRoutingExchangeDelNodeMessage>(ssz::Buffer{buf.data(), buf.size()})
                     .Unpack(routing_exchange_del_req, session ? session ? session->GetLowerSpecversion() : 1 : 1);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN(
            "HandleRoutingExchangeDelMessage failed, SszRoutingExchangeDelNodeMessage "
            "ParseFromString failed");
        return;
    }

    for (size_t i = 0; i < routing_exchange_del_req.del_pw.Size(); ++i) {
        auto del_pw = routing_exchange_del_req.del_pw[i];
        float weight = 0.0f, rtt = 0.0f;
        std::string weight_str = ByteListToString(del_pw->weight);
        std::string rtt_str = ByteListToString(del_pw->rtt);
        if (!SafeParseFloat(weight_str, weight) || !SafeParseFloat(rtt_str, rtt)) {
            CUBE_LOG_WARN("HandleRoutingExchangeDelMessage: invalid weight:%s or rtt:%s, skipping edge",
                          weight_str.c_str(),
                          rtt_str.c_str());
            continue;
        }

        // Verify edge signature (single-signature model for delete operations)
        // Plan 1: Only the edge endpoints can delete, and only from_node_sig needs verification
        // Security model: Sender must be one of the edge endpoints (from_node or to_node)
        uint32_t sender_spec_version = session ? session->GetLowerSpecversion() : 1;
        std::string sender_xid = session->GetNodeId();
        std::string from_node = ByteListToString(del_pw->from_node);
        std::string to_node = ByteListToString(del_pw->to_node);

        // Check if signature is present
        bool has_from_sig = del_pw->from_node_sig.Size() > 0;

        // For spec_version >= 1 with signature, enforce single-signature verification
        if (sender_spec_version >= 1 && has_from_sig) {
            // Check 1: Sender must be an endpoint of the edge
            if (sender_xid != from_node && sender_xid != to_node) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeDelMessage: sender is not an edge endpoint! sender=%s, from_node=%s, "
                    "to_node=%s, rejecting delete request",
                    HexSubstr(sender_xid).c_str(),
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str());
                continue;
            }

            // Check 2: Timestamp validity (prevent replay attacks)
            // Note: timestamp is in milliseconds, same as WeightPath uses
            uint64_t current_time = std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::system_clock::now().time_since_epoch())
                                        .count();
            int64_t age = static_cast<int64_t>(current_time) - static_cast<int64_t>(del_pw->timestamp);

            if (age < 0) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeDelMessage: timestamp is in the future! from_node=%s, to_node=%s, "
                    "timestamp=%llu, current_time=%llu, rejecting delete request",
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str(),
                    del_pw->timestamp,
                    current_time);
                continue;
            }
            if (age > kSignatureMaxAgeMs) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeDelMessage: signature expired! from_node=%s, to_node=%s, "
                    "timestamp=%llu, current_time=%llu, age=%lld ms, max_age=%u ms, rejecting delete request",
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str(),
                    del_pw->timestamp,
                    current_time,
                    age,
                    kSignatureMaxAgeMs);
                continue;
            }

            // Convert signature using Data() and Size() instead of Acquire()
            bytes from_node_sig(del_pw->from_node_sig.Data(),
                                del_pw->from_node_sig.Data() + del_pw->from_node_sig.Size());

            CUBE_LOG_DEBUG(
                "HandleRoutingExchangeDelMessage: verifying edge signature, from_node=%s, to_node=%s, weight=%.4f, "
                "rtt=%.4f, timestamp=%lu, sender=%s",
                HexSubstr(from_node).c_str(),
                HexSubstr(to_node).c_str(),
                weight,
                rtt,
                del_pw->timestamp,
                HexSubstr(sender_xid).c_str());

            // Get pubkey using GetNodePubkey which searches both neighbor table and all known nodes
            std::string from_pubkey = GetNodePubkey(from_node);

            if (from_pubkey.empty()) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeDelMessage: cannot verify signature, missing pubkey for from_node=%s",
                    HexSubstr(from_node).c_str());
                continue;
            }

            // Verify from_node_sig only (single-signature model)
            bytes from_sig(from_node_sig.begin(), from_node_sig.end());
            if (!VerifyEdgeSignature(from_pubkey, from_node, to_node, weight, rtt, del_pw->timestamp, from_sig)) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeDelMessage: from_node_sig verification FAILED! from_node=%s, "
                    "to_node=%s, weight=%.4f, rtt=%.4f, timestamp=%lu, pubkey_len=%zu, sig_len=%zu",
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str(),
                    weight,
                    rtt,
                    del_pw->timestamp,
                    from_pubkey.size(),
                    from_sig.size());
                continue;
            }

            CUBE_LOG_INFO(
                "HandleRoutingExchangeDelMessage: edge signature verified OK (single-signature model), "
                "from_node=%s, to_node=%s, sender=%s",
                HexSubstr(from_node).c_str(),
                HexSubstr(to_node).c_str(),
                HexSubstr(sender_xid).c_str());
        } else {
            // spec_version == 0 or no signature (sender has no keypair): No signature verification (backward
            // compatibility)
            CUBE_LOG_DEBUG(
                "HandleRoutingExchangeDelMessage: no signature verification (spec_version=%u, has_sig=%d), "
                "skipping signature verification for edge from_node=%s, to_node=%s",
                sender_spec_version,
                has_from_sig,
                HexSubstr(from_node).c_str(),
                HexSubstr(to_node).c_str());
        }

        WeightPath pw{ByteListToString(del_pw->from_node),
                      ByteListToString(del_pw->to_node),
                      weight,
                      rtt,
                      del_pw->timestamp};
        routing_strategy_->RemoveNode(pw);
    }

    return;
}

void CubemliaTable::HandleRoutingExchangeSyncMessage(const std::shared_ptr<DeliverSession>& session,
                                                     const std::shared_ptr<types::TransportMessage>& message) {
    auto now = std::chrono::system_clock::now();
    uint64_t now_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();

    auto time_taking_callback = [this](std::chrono::time_point<std::chrono::system_clock> begin,
                                       const std::string& flag = "") -> void {
        auto end = std::chrono::system_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin);
        CUBE_LOG_INFO_TABLE(HexSubstr(host_node_info_->Xid()),
                            "HandleRoutingExchangeSyncMessage takes %llu ms, at flag:%s",
                            duration.count(),
                            flag.c_str());
    };

    if (message->msg_type != kRoutingExchangeSyncMessage) {
        return;
    }

    types::SszRoutingExchangeSyncMessage routing_exchange_sync;
    std::vector<uint8_t> buf(message->msg.Data(), message->msg.Data() + message->msg.Size());
    auto error = ssz::SSZObjectView<types::SszRoutingExchangeSyncMessage>(ssz::Buffer{buf.data(), buf.size()})
                     .Unpack(routing_exchange_sync, session ? session ? session->GetLowerSpecversion() : 1 : 1);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN(
            "HandleRoutingExchangeSyncMessage failed, SszRoutingExchangeSyncMessage "
            "ParseFromString failed");
        return;
    }

    auto remote_id = HexSubstr(session->GetNodeId());
    auto timestamp_ms_str = std::to_string(now_timestamp);
    CUBE_LOG_DEBUG("timestamp_ms_str: %s, remote_id: %s,routing_exchange_sync limit_list size: %u",
                   timestamp_ms_str.c_str(),
                   remote_id.c_str(),
                   routing_exchange_sync.limit_list.Size());

    bool need_update_timestamp = false;
    LimitMap limit_map;
    for (size_t i = 0; i < routing_exchange_sync.limit_list.Size(); ++i) {
        const auto& limit_item = routing_exchange_sync.limit_list[i];
        if (ByteListToString(limit_item->from_node) == host_node_info_->Xid()) {
            if (QueryNode(ByteListToString(limit_item->to_node))) {
                need_update_timestamp = true;
                CUBE_LOG_WARN("limits QueryNode found to_node:%s",
                              HexSubstr(ByteListToString(limit_item->to_node)).c_str());
                continue;
            }
        } else if (ByteListToString(limit_item->to_node) == host_node_info_->Xid()) {  // And the other way around
            if (QueryNode(ByteListToString(limit_item->from_node))) {
                need_update_timestamp = true;
                CUBE_LOG_WARN("limits QueryNode found from_node:%s",
                              HexSubstr(ByteListToString(limit_item->from_node)).c_str());
                continue;
            }
        }

        float weight = 0.0f, rtt = 0.0f;
        if (!SafeParseFloat(ByteListToString(limit_item->weight), weight)
            || !SafeParseFloat(ByteListToString(limit_item->rtt), rtt)) {
            CUBE_LOG_WARN("HandleRoutingExchangeSyncMessage limit_list: invalid weight:%s or rtt:%s, skipping edge",
                          ByteListToString(limit_item->weight).c_str(),
                          ByteListToString(limit_item->rtt).c_str());
            continue;
        }

        // Verify edge signature (single-signature model for limit_list)
        // limit_list is triggered by A-B disconnection, then propagated through the network
        // The sender may not be an edge endpoint (message can be forwarded)
        // Only need to verify that at least one signature from the edge endpoints is valid
        bool sig_verified = false;
        uint32_t sender_spec_version = session ? session->GetLowerSpecversion() : 1;
        std::string from_node = ByteListToString(limit_item->from_node);
        std::string to_node = ByteListToString(limit_item->to_node);

        // Check if any signature is present
        bool has_from_sig = (limit_item->from_node_sig.Size() > 0);
        bool has_to_sig = (limit_item->to_node_sig.Size() > 0);

        // For spec_version >= 1 with signature, enforce single-signature verification
        if (sender_spec_version >= 1 && (has_from_sig || has_to_sig)) {
            // Check 1: Timestamp validity (prevent replay attacks)
            // Note: timestamp is in milliseconds, same as WeightPath uses
            uint64_t current_time = std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::system_clock::now().time_since_epoch())
                                        .count();
            int64_t age = static_cast<int64_t>(current_time) - static_cast<int64_t>(limit_item->timestamp);

            if (age < 0) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeSyncMessage limit_list: timestamp is in the future! from_node=%s, "
                    "to_node=%s, timestamp=%llu, current_time=%llu, skipping edge",
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str(),
                    limit_item->timestamp,
                    current_time);
                continue;
            }
            if (age > kSignatureMaxAgeMs) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeSyncMessage limit_list: signature expired! from_node=%s, to_node=%s, "
                    "timestamp=%llu, current_time=%llu, age=%lld ms, max_age=%u ms, skipping edge",
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str(),
                    limit_item->timestamp,
                    current_time,
                    age,
                    kSignatureMaxAgeMs);
                continue;
            }

            CUBE_LOG_DEBUG(
                "HandleRoutingExchangeSyncMessage limit_list: verifying edge signature, from_node=%s, to_node=%s, "
                "weight=%.4f, rtt=%.4f, timestamp=%lu, has_from_sig=%d, has_to_sig=%d",
                HexSubstr(from_node).c_str(),
                HexSubstr(to_node).c_str(),
                weight,
                rtt,
                limit_item->timestamp,
                has_from_sig,
                has_to_sig);

            // Verify from_node_sig if present
            if (has_from_sig) {
                std::string from_pubkey = GetNodePubkey(from_node);
                if (!from_pubkey.empty()) {
                    auto from_node_sig = limit_item->from_node_sig.Acquire();
                    bytes from_sig(from_node_sig.begin(), from_node_sig.end());
                    if (VerifyEdgeSignature(from_pubkey,
                                            from_node,
                                            to_node,
                                            weight,
                                            rtt,
                                            limit_item->timestamp,
                                            from_sig)) {
                        sig_verified = true;
                        CUBE_LOG_INFO(
                            "HandleRoutingExchangeSyncMessage limit_list: from_node_sig verified OK, "
                            "from_node=%s, to_node=%s",
                            HexSubstr(from_node).c_str(),
                            HexSubstr(to_node).c_str());
                    } else {
                        CUBE_LOG_WARN(
                            "HandleRoutingExchangeSyncMessage limit_list: from_node_sig verification FAILED! "
                            "from_node=%s, to_node=%s, pubkey_len=%zu, sig_len=%zu",
                            HexSubstr(from_node).c_str(),
                            HexSubstr(to_node).c_str(),
                            from_pubkey.size(),
                            from_sig.size());
                    }
                }
            }

            // Verify to_node_sig if present and from_node_sig not yet verified
            if (!sig_verified && has_to_sig) {
                std::string to_pubkey = GetNodePubkey(to_node);
                if (!to_pubkey.empty()) {
                    auto to_node_sig = limit_item->to_node_sig.Acquire();
                    bytes to_sig(to_node_sig.begin(), to_node_sig.end());
                    if (VerifyEdgeSignature(to_pubkey,
                                            from_node,
                                            to_node,
                                            weight,
                                            rtt,
                                            limit_item->timestamp,
                                            to_sig)) {
                        sig_verified = true;
                        CUBE_LOG_INFO(
                            "HandleRoutingExchangeSyncMessage limit_list: to_node_sig verified OK, "
                            "from_node=%s, to_node=%s",
                            HexSubstr(from_node).c_str(),
                            HexSubstr(to_node).c_str());
                    } else {
                        CUBE_LOG_WARN(
                            "HandleRoutingExchangeSyncMessage limit_list: to_node_sig verification FAILED! "
                            "from_node=%s, to_node=%s, pubkey_len=%zu, sig_len=%zu",
                            HexSubstr(from_node).c_str(),
                            HexSubstr(to_node).c_str(),
                            to_pubkey.size(),
                            to_sig.size());
                    }
                }
            }

            if (!sig_verified) {
                CUBE_LOG_WARN(
                    "HandleRoutingExchangeSyncMessage limit_list: no valid signature found, skipping edge "
                    "from_node=%s, to_node=%s",
                    HexSubstr(from_node).c_str(),
                    HexSubstr(to_node).c_str());
                continue;
            }
        } else {
            // spec_version == 0 or no signature (sender has no keypair): No signature verification (backward
            // compatibility)
            CUBE_LOG_DEBUG(
                "HandleRoutingExchangeSyncMessage limit_list: no signature verification (spec_version=%u, has_sig=%d), "
                "skipping signature verification for edge from_node=%s, to_node=%s",
                sender_spec_version,
                (has_from_sig || has_to_sig),
                HexSubstr(from_node).c_str(),
                HexSubstr(to_node).c_str());
        }

        WeightPath wp{ByteListToString(limit_item->from_node),
                      ByteListToString(limit_item->to_node),
                      weight,
                      rtt,
                      limit_item->timestamp};
        routing_strategy_->RemoveNode(wp);
    }
    // time_taking_callback(now, "1");

    auto djk_map = std::make_shared<DijkstraTableMap>();
    auto proto_djk_map = routing_exchange_sync.djk_map->wp_map;  // ssz::List<std::shared_ptr<WpMapEntry>>
    CUBE_LOG_DEBUG("remote_id: %s, proto_djk_map size: %u", remote_id.c_str(), proto_djk_map->Size());

    // Get sender_spec_version for djk_map processing
    uint32_t sender_spec_version = session ? session->GetLowerSpecversion() : 1;

    for (size_t i = 0; i < proto_djk_map->Size(); ++i) {
        const auto& djk_map_item = (*proto_djk_map)[i];
        Vertex n = ByteListToString(djk_map_item->key);

        WeightPathSet wp_set;
        for (size_t i = 0; i < djk_map_item->value.wp_list.Size(); ++i) {
            WeightPath wp;
            wp.from_node_ = ByteListToString(djk_map_item->value.wp_list[i]->from_node);
            wp.to_node_ = ByteListToString(djk_map_item->value.wp_list[i]->to_node);
            // attention: when reboot, if from_node is host_node, maybe not connect with to_node
            // this time(eg. when test firewall)
            if (wp.from_node_ == host_node_info_->Xid()) {
                if (!QueryNode(wp.to_node_)) {
                    // not connect with to_node(sync routing is not right)
                    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                        "djk_map QueryNode not found to_node:%s",
                                        HexSubstr(wp.to_node_).c_str());
                    need_update_timestamp = true;

                    // add to limit(because limti maybe not contain this item)
                    WeightPath wpr{wp.from_node_, wp.to_node_, now_timestamp};
                    routing_strategy_->RemoveNode(wpr);
                    continue;
                }
            } else if (wp.to_node_ == host_node_info_->Xid()) {  // And the other way around
                if (!QueryNode(wp.from_node_)) {
                    // not connect with to_node(sync routing is not right)
                    CUBE_LOG_WARN_TABLE(HexSubstr(host_node_info_->Xid()),
                                        "djk_map QueryNode not found from_node:%s",
                                        HexSubstr(wp.from_node_).c_str());
                    need_update_timestamp = true;

                    // add to limit(because limti maybe not contain this item)
                    WeightPath wpr{wp.from_node_, wp.to_node_, now_timestamp};
                    routing_strategy_->RemoveNode(wpr);
                    continue;
                }
            }
            float weight = 0.0f, rtt = 0.0f;
            std::string weight_str = ByteListToString(djk_map_item->value.wp_list[i]->weight);
            std::string rtt_str = ByteListToString(djk_map_item->value.wp_list[i]->rtt);
            if (!SafeParseFloat(weight_str, weight) || !SafeParseFloat(rtt_str, rtt)) {
                CUBE_LOG_WARN("HandleRoutingExchangeSyncMessage djk_map: invalid weight:%s or rtt:%s, skipping edge",
                              weight_str.c_str(),
                              rtt_str.c_str());
                continue;
            }

            // Verify edge signatures (dual-confirmation mechanism)
            // djk_map contains edges to add, requires dual-signature verification
            bool sig_valid = true;
            bool sig_verified = false;

            // Check if signatures are present
            bool has_from_sig = (djk_map_item->value.wp_list[i]->from_node_sig.Size() > 0);
            bool has_to_sig = (djk_map_item->value.wp_list[i]->to_node_sig.Size() > 0);

            // For spec_version >= 1 with signatures, enforce dual-signature verification
            if (sender_spec_version >= 1 && has_from_sig && has_to_sig) {
                // Check 1: Timestamp validity (prevent replay attacks)
                // Note: timestamp is in milliseconds, same as WeightPath uses
                uint64_t current_time = std::chrono::duration_cast<std::chrono::milliseconds>(
                                            std::chrono::system_clock::now().time_since_epoch())
                                            .count();
                int64_t age = static_cast<int64_t>(current_time)
                              - static_cast<int64_t>(djk_map_item->value.wp_list[i]->timestamp);

                if (age < 0) {
                    CUBE_LOG_WARN(
                        "HandleRoutingExchangeSyncMessage djk_map: timestamp is in the future! from_node=%s, "
                        "to_node=%s, timestamp=%llu, current_time=%llu, skipping edge",
                        HexSubstr(wp.from_node_).c_str(),
                        HexSubstr(wp.to_node_).c_str(),
                        djk_map_item->value.wp_list[i]->timestamp,
                        current_time);
                    continue;
                }
                if (age > kSignatureMaxAgeMs) {
                    CUBE_LOG_WARN(
                        "HandleRoutingExchangeSyncMessage djk_map: signature expired! from_node=%s, to_node=%s, "
                        "timestamp=%llu, current_time=%llu, age=%lld ms, max_age=%u ms, skipping edge",
                        HexSubstr(wp.from_node_).c_str(),
                        HexSubstr(wp.to_node_).c_str(),
                        djk_map_item->value.wp_list[i]->timestamp,
                        current_time,
                        age,
                        kSignatureMaxAgeMs);
                    continue;
                }

                auto from_node_sig = djk_map_item->value.wp_list[i]->from_node_sig.Acquire();
                auto to_node_sig = djk_map_item->value.wp_list[i]->to_node_sig.Acquire();

                CUBE_LOG_DEBUG(
                    "HandleRoutingExchangeSyncMessage djk_map: verifying edge signatures, from_node=%s, to_node=%s, "
                    "weight=%.4f, rtt=%.4f, timestamp=%lu",
                    HexSubstr(wp.from_node_).c_str(),
                    HexSubstr(wp.to_node_).c_str(),
                    weight,
                    rtt,
                    djk_map_item->value.wp_list[i]->timestamp);

                // Get pubkeys using GetNodePubkey which searches both neighbor table and all known nodes
                std::string from_pubkey = GetNodePubkey(wp.from_node_);
                std::string to_pubkey = GetNodePubkey(wp.to_node_);

                if (!from_pubkey.empty() && !to_pubkey.empty()) {
                    bytes from_sig(from_node_sig.begin(), from_node_sig.end());
                    if (!VerifyEdgeSignature(from_pubkey,
                                             wp.from_node_,
                                             wp.to_node_,
                                             weight,
                                             rtt,
                                             djk_map_item->value.wp_list[i]->timestamp,
                                             from_sig)) {
                        CUBE_LOG_WARN(
                            "HandleRoutingExchangeSyncMessage djk_map: from_node_sig verification FAILED! "
                            "from_node=%s, to_node=%s, weight=%.4f, rtt=%.4f, timestamp=%lu, pubkey_len=%zu, "
                            "sig_len=%zu",
                            HexSubstr(wp.from_node_).c_str(),
                            HexSubstr(wp.to_node_).c_str(),
                            weight,
                            rtt,
                            djk_map_item->value.wp_list[i]->timestamp,
                            from_pubkey.size(),
                            from_sig.size());
                        sig_valid = false;
                    }

                    if (sig_valid) {
                        bytes to_sig(to_node_sig.begin(), to_node_sig.end());
                        if (!VerifyEdgeSignature(to_pubkey,
                                                 wp.from_node_,
                                                 wp.to_node_,
                                                 weight,
                                                 rtt,
                                                 djk_map_item->value.wp_list[i]->timestamp,
                                                 to_sig)) {
                            CUBE_LOG_WARN(
                                "HandleRoutingExchangeSyncMessage djk_map: to_node_sig verification FAILED! "
                                "from_node=%s, to_node=%s, weight=%.4f, rtt=%.4f, timestamp=%lu, pubkey_len=%zu, "
                                "sig_len=%zu",
                                HexSubstr(wp.from_node_).c_str(),
                                HexSubstr(wp.to_node_).c_str(),
                                weight,
                                rtt,
                                djk_map_item->value.wp_list[i]->timestamp,
                                to_pubkey.size(),
                                to_sig.size());
                            sig_valid = false;
                        }
                    }
                    sig_verified = true;
                    if (sig_valid) {
                        CUBE_LOG_INFO(
                            "HandleRoutingExchangeSyncMessage djk_map: edge signatures verified OK, from_node=%s, "
                            "to_node=%s",
                            HexSubstr(wp.from_node_).c_str(),
                            HexSubstr(wp.to_node_).c_str());
                    }
                } else {
                    CUBE_LOG_WARN(
                        "HandleRoutingExchangeSyncMessage djk_map: cannot verify signature, missing pubkey for "
                        "from_node=%s (pubkey_len=%zu) or to_node=%s (pubkey_len=%zu), skipping edge",
                        HexSubstr(wp.from_node_).c_str(),
                        from_pubkey.size(),
                        HexSubstr(wp.to_node_).c_str(),
                        to_pubkey.size());
                    sig_valid = false;
                }

                if (!sig_valid) {
                    CUBE_LOG_WARN(
                        "HandleRoutingExchangeSyncMessage djk_map: edge signature verification failed, skipping edge");
                    continue;
                }
            } else {
                // spec_version == 0 or no signatures (sender has no keypair): No signature verification (backward
                // compatibility)
                CUBE_LOG_DEBUG(
                    "HandleRoutingExchangeSyncMessage djk_map: no signature verification (spec_version=%u, "
                    "has_from_sig=%d, has_to_sig=%d), skipping signature verification for "
                    "edge from_node=%s, to_node=%s",
                    sender_spec_version,
                    has_from_sig,
                    has_to_sig,
                    HexSubstr(wp.from_node_).c_str(),
                    HexSubstr(wp.to_node_).c_str());
            }

            wp.wt_ = weight;
            wp.rtt_ = rtt;
            wp.timestamp_ = djk_map_item->value.wp_list[i]->timestamp;
            wp_set.insert(wp);
        }
        djk_map->insert(std::make_pair(n, wp_set));
    }
    // time_taking_callback(now, "2");

    // update whole routing table
    CUBE_LOG_DEBUG("remote_id: %s, djk_map size: %u", remote_id.c_str(), djk_map->size());
    routing_strategy_->UpdateDijkstraTable(djk_map);
    // attention: do not send back, or it will cause loop
    // time_taking_callback(now, "3");

    if (need_update_timestamp) {
        // if routing sync is different, just update last_update_neighbors_time, maybe the next
        // time sync will be good
        last_update_neighbors_time_ = now;
        CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                             "sync is different, host_node:%s last_update_neighbors_time:%lu",
                             HexSubstr(host_node_info_->Xid()),
                             now_timestamp);
    }

    time_taking_callback(now, "end");
    return;
}

void CubemliaTable::HandleRoutingExchangeHashReqMessage(const std::shared_ptr<DeliverSession>& session,
                                                        const std::shared_ptr<types::TransportMessage>& message) {
    if (message->msg_type != kRoutingExchangeHashReqMessage) {
        return;
    }

    auto query_func = [this](const std::string& xid) -> bool {
        if (QueryNode(xid)) {
            return true;
        }
        return false;
    };
    auto routing_exchange_hash =
        routing_strategy_->GetRoutingExchangeHash(last_update_neighbors_time_, host_node_info_->Xid(), query_func);
    types::SszRoutingExchangeHashRspMessage routing_exchange_hash_rsp;
    routing_exchange_hash_rsp.djk_map_hash = routing_exchange_hash;

    size_t pack_size = ssz::SSZObjectView<types::SszRoutingExchangeHashRspMessage>::PackedSize(
        routing_exchange_hash_rsp,
        session ? session->GetLowerSpecversion() : 1);
    std::vector<uint8_t> buf(pack_size);
    ssz::SSZObjectView<types::SszRoutingExchangeHashRspMessage> view{ssz::Buffer{buf.data(), buf.size()}};
    auto error = view.Pack(routing_exchange_hash_rsp, session ? session->GetLowerSpecversion() : 1);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("HandleRoutingExchangeHashReqMessage SerializeToString failed");
        return;
    }

    std::string msg(buf.begin(), buf.end());

    auto transport_msg = std::make_shared<types::TransportMessage>();
    transport_msg->msg_type = MessageType::kRoutingExchangeHashRspMessage;
    transport_msg->msg = msg;
    transport_msg->kadkey_prefix = host_node_info_->GetKadKeyPrefix();
    transport_msg->src_node = host_node_info_->Xid();
    transport_msg->dest_node = ByteListToString(message->src_node);
    uint32_t status = connection_manager_wrapper_->SendTransportMessage(session, transport_msg);
    CUBE_LOG_DEBUG_TABLE(HexSubstr(host_node_info_->Xid()),
                         "SendRoutingExchangeHashRspMessage status:%u dest_node:%s routing_exchange_hash:%s",
                         status,
                         HexSubstr(ByteListToString(message->src_node)).c_str(),
                         routing_exchange_hash);

    return;
}

void CubemliaTable::HandleRoutingExchangeHashRspMessage(const std::shared_ptr<DeliverSession>& session,
                                                        const std::shared_ptr<types::TransportMessage>& message) {
    if (message->msg_type != kRoutingExchangeHashRspMessage) {
        return;
    }

    types::SszRoutingExchangeHashRspMessage routing_exchange_hash_rsp;
    std::vector<uint8_t> buf(message->msg.Data(), message->msg.Data() + message->msg.Size());
    auto error = ssz::SSZObjectView<types::SszRoutingExchangeHashRspMessage>(ssz::Buffer{buf.data(), buf.size()})
                     .Unpack(routing_exchange_hash_rsp, session ? session ? session->GetLowerSpecversion() : 1 : 1);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN(
            "HandleRoutingExchangeHashRspMessage failed, ProtoProtoRoutingExchangeHashRspMessage "
            "ParseFromString failed");
        return;
    }

    auto query_func = [this](const std::string& xid) -> bool {
        if (QueryNode(xid)) {
            return true;
        }
        return false;
    };
    auto routing_exchange_hash =
        routing_strategy_->GetRoutingExchangeHash(last_update_neighbors_time_, host_node_info_->Xid(), query_func);

    auto node_info = QueryNode(ByteListToString(message->src_node));
    if (node_info && (ByteListToString(routing_exchange_hash_rsp.djk_map_hash) != routing_exchange_hash)) {
        CUBE_LOG_DEBUG("host:%s routing_exchange_hash:%s != target:%s routing_exchange_hash:%s",
                       HexSubstr(host_node_info_->Xid()).c_str(),
                       routing_exchange_hash.c_str(),
                       HexSubstr(ByteListToString(message->src_node)).c_str(),
                       ByteListToString(routing_exchange_hash_rsp.djk_map_hash).c_str());
        SendRoutingExchangeSyncMessage(node_info);
    } else {
        // only log
        CUBE_LOG_DEBUG("host:%s routing_exchange_hash:%s == target:%s routing_exchange_hash:%s",
                       HexSubstr(host_node_info_->Xid()).c_str(),
                       routing_exchange_hash.c_str(),
                       HexSubstr(ByteListToString(message->src_node)).c_str(),
                       ByteListToString(routing_exchange_hash_rsp.djk_map_hash).c_str());
    }

    return;
}

bool CubemliaTable::OnAddNode(const NodeInfoPtr node_info) {
    return AddNode(node_info);
}

bool CubemliaTable::OnRemoveNode(const NodeInfoPtr node_info) {
    return RemoveNode(node_info);
}

bool CubemliaTable::OnUpdateSRtt(const std::vector<NodeInfoPtr>& node_infos) {
    return UpdatePathSRtt(node_infos);
}

}  // namespace cubenet
