// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/routing/routing_strategy.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <queue>
#include <string>
#include <unordered_map>

#include "include/cubenet/common/const_define.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"
#include "src/crypto/mycrypto.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

DijkstraShortestPath::DijkstraShortestPath(bool enable_mst_table) : enable_mst_table_(enable_mst_table) {
    dijkstra_table_ = std::make_shared<DijkstraTableMap>();
}

// using dijkstra algorithm to calculate shortest path from from_node to all other vertices
void DijkstraShortestPath::ShortestPath(const Vertex& from_node, RoutePathMap& routes) const {
    auto begin = std::chrono::steady_clock::now();

    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    // Create a priority queue to store vertices that are being preprocessed.
    std::priority_queue<WeightPath, WeightPathVec, WeightPathCmpWeightGreater> pq;

    // Create a vector for distances from {from_node} to all others, and initialize all distances as
    // infinite (INF)
    // std::map<Vertex, Weight> dist;
    // std::map<Vertex, std::vector<Vertex>> route_path;

    // collect all nodes (get target nodes from all edges in dijkstra_table_)
    std::set<Vertex> all_nodes;
    for (const auto& item : *dijkstra_table_) {
        all_nodes.insert(item.first);  // source node
        for (const auto& pw : item.second) {
            all_nodes.insert(pw.to_node_);  // target node
        }
    }

    // initialize route info for all nodes
    for (const auto& to_node : all_nodes) {
        if (to_node == from_node) {
            // attention: this is important, from {from_node} to self, distance is 0
            RoutePath rp_value{from_node, to_node, 0, 0};
            routes[to_node] = rp_value;
        } else {
            RoutePath rp_value{from_node, to_node, INF, INF};
            routes[to_node] = rp_value;
        }
    }

    // Insert source itself in priority queue and initialize its distance as 0.
    WeightPath src_pw{from_node, from_node, 0, 0};
    pq.push(src_pw);

    // route_path[from_node].push_back(from_node);
    routes[from_node].route_path_.push_back(from_node);

    if (dijkstra_table_->find(from_node) == dijkstra_table_->end()) {
        // if there's no edge starting from from_node in dijkstra_table_, create an empty entry
        // so that we can continue to calculate other reachable nodes
        CUBE_LOG_WARN("ShortestPath from_node:%s not found in dijkstra_table_, create empty entry",
                      HexSubstr(from_node).c_str());
        WeightPathSet empty_set;
        dijkstra_table_->insert(std::make_pair(from_node, empty_set));
    }

    // Looping till priority queue becomes empty (or all distances are not finalized)
    while (!pq.empty()) {
        // The first vertex in pair is the minimum distance vertex, extract it from priority queue.
        // vertex label is stored in second of pair (it has to be done this way to keep the vertices
        // sorted distance (distance must be first item in pair)
        Vertex u = pq.top().to_node_;
        pq.pop();

        for (const auto &x : dijkstra_table_->at(u)) {
            // Get vertex label and weight of current adjacent of u.
            Vertex v = x.to_node_;
            Weight weight = x.wt_;

            // If there is shorted path to v through u.
            // if (dist[v] > dist[u] + weight) {
            if (routes[v].total_wt_ > routes[u].total_wt_ + weight) {
                // Updating distance of v
                routes[v].total_wt_ = routes[u].total_wt_ + weight;
                routes[v].total_rtt_ = routes[u].total_rtt_ + x.rtt_;
                WeightPath cur_pw{from_node, v, routes[v].total_wt_, routes[v].total_rtt_};
                pq.push(cur_pw);
                routes[v].route_path_ = routes[u].route_path_;
                routes[v].route_path_.push_back(v);
            }
        }  // end for (const auto &x)
    }  // end while (!pq.empty)

    auto end = std::chrono::steady_clock::now();
    auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin).count();
    CUBE_LOG_INFO("calculate dijkstra shortest path from %s, takes time:%ld ms",
                  HexSubstr(from_node).c_str(),
                  (uint64_t)diff);
}

void DijkstraShortestPath::BfsPath(const Vertex& from_node, RoutePathMap& routes) const {
    auto begin = std::chrono::steady_clock::now();

    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);

    if (dijkstra_table_->find(from_node) == dijkstra_table_->end()) {
        // if there's no edge starting from from_node in dijkstra_table_, create an empty entry
        CUBE_LOG_WARN("BfsPath from_node:%s not found in dijkstra_table_, create empty entry",
                      HexSubstr(from_node).c_str());
        WeightPathSet empty_set;
        dijkstra_table_->insert(std::make_pair(from_node, empty_set));
    }

    std::map<Vertex, bool> visited;
    // collect all nodes (get target nodes from all edges in dijkstra_table_)
    std::set<Vertex> all_nodes;
    for (const auto& item : *dijkstra_table_) {
        all_nodes.insert(item.first);  // source node
        visited[item.first] = false;
        for (const auto& pw : item.second) {
            all_nodes.insert(pw.to_node_);  // target node
            visited[pw.to_node_] = false;
        }
    }

    std::queue<Vertex> q;
    std::unordered_map<Vertex, Vertex> parent;  // use for recording parent node of each node

    q.push(from_node);
    visited[from_node] = true;
    parent[from_node] = NoneParent;

    while (!q.empty()) {
        Vertex current = q.front();
        q.pop();

        // Traverse all neighbor nodes of the current node
        for (const auto &x : dijkstra_table_->at(current)) {
            Vertex neighbor = x.to_node_;
            if (!visited[neighbor]) {
                q.push(neighbor);
                visited[neighbor] = true;
                parent[neighbor] = current;
            }
        }
    }  // end (while (!q.emty))

    auto reconstruct_path_callback = [&parent, &routes, this](const Vertex& src, const Vertex& dest) {
        RoutePath rp_value{src, dest, 0.0, 0.0};
        auto current = dest;
        while (current != NoneParent) {
            auto it = parent.find(current);
            if (it == parent.end()) {
                // Key not found, break to avoid std::out_of_range exception
                break;
            }
            rp_value.route_path_.push_back(current);
            if (current == src) {
                break;
            }
            current = it->second;
        }

        reverse(rp_value.route_path_.begin(), rp_value.route_path_.end());
        routes[dest] = rp_value;
    };

    for (const auto& item : *dijkstra_table_) {
        if (visited[item.first]) {
            reconstruct_path_callback(from_node, item.first);
        }
    }

    auto end = std::chrono::steady_clock::now();
    auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin).count();
    CUBE_LOG_INFO("calculate bfs path from %s, takes time:%llu ms", HexSubstr(from_node).c_str(), (uint64_t)diff);
}

std::vector<WeightPath> DijkstraShortestPath::KruskalsMst() {
    if (!enable_mst_table_) {
        CUBE_LOG_WARN("KruskalsMst failed, not enable");
        return {};
    }

    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);

    if (mst_table_.size() < dijkstra_table_->size() - 1) {
        // edge >= vertex -1
        return {};
    }

    uint32_t total_wt = 0;
    std::vector<WeightPath> mini_span_tree;

    DSU dsu;

    for (auto& wp : mst_table_) {
        uint32_t wt = wp.wt_;
        Vertex x = wp.from_node_;
        Vertex y = wp.to_node_;

        if (dsu.Find(x) != dsu.Find(y)) {
            dsu.Unite(x, y);
            total_wt += wt;
            mini_span_tree.push_back(wp);
        }
    }

    return mini_span_tree;
}

void DijkstraShortestPath::PrintDijkstraTable() const {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    for (const auto& it : *dijkstra_table_) {
        std::string info;
        uint32_t c = 0;
        for (const auto& item : it.second) {
            if (c > 30) {
                break;
            }
            info += HexSubstr(item.to_node_) + ":" + std::to_string(item.wt_) + ",";
            ++c;
        }
        if (!info.empty() && info.back() == ',') {
            info.pop_back();
        }
        CUBE_LOG_DEBUG("dijkstra_table size:%u vertex:%s neighbor_size:%u %s",
                       dijkstra_table_->size(),
                       HexSubstr(it.first),
                       it.second.size(),
                       info.c_str());
    }
}

bool DijkstraShortestPath::UpdateDijkstraTable(const std::shared_ptr<DijkstraTableMap>& whole_route_info,
                                               bool replace_force) {
    if (replace_force) {
        // force replace
        dijkstra_table_ = whole_route_info;
        new_update_flag_.store(true);
        return true;
    }

    auto node_index = 0;

    bool update_status = false;
    for (const auto& item : *whole_route_info) {
        auto from_node = item.first;
        auto pw_set = item.second;
        CUBE_LOG_TRACE("node_index: %u, whole_route_info size:%u, from_node: %s, pw_set.size: %d",
                       node_index,
                       whole_route_info->size(),
                       HexSubstr(from_node).c_str(),
                       pw_set.size());
        for (const auto& spw : pw_set) {
            if (AddVertexWeightPath(spw)) {
                update_status = true;
            } else {
                CUBE_LOG_TRACE("AddVertexWeightPath Fail.");
            }
        }
        ++node_index;
    }
    if (update_status) {
        CUBE_LOG_INFO("reset new_update_flag_ is true.");
        new_update_flag_.store(true);
    }
    return update_status;
}

bool DijkstraShortestPath::AddVertexWeightPathCore(const WeightPath& pw) {
    // attention: do not lock here, must lock outside
    const auto& from_node = pw.from_node_;
    auto ifind = dijkstra_table_->find(from_node);
    CUBE_LOG_TRACE("dijkstra_table_ size:%u", dijkstra_table_->size());
    if (ifind != dijkstra_table_->end()) {
        auto sfind = ifind->second.find(pw);
        if (sfind != ifind->second.end()) {
            if ((*sfind).timestamp_ > pw.timestamp_) {
                // no need update
                CUBE_LOG_TRACE("from_node_: %s, to_node_: %s, local pw is new.",
                               HexSubstr(pw.from_node_).c_str(),
                               HexSubstr(pw.to_node_).c_str());
                return false;
            }

            if ((*sfind).timestamp_ == pw.timestamp_) {
                if (*sfind == pw) {
                    // no need update
                    CUBE_LOG_TRACE("from_node_: %s, to_node_: %s, local pw eq remote pw.",
                                   HexSubstr(pw.from_node_).c_str(),
                                   HexSubstr(pw.to_node_).c_str());
                    return false;
                }
                // meaning wt,rtt at leat one is different, usually happen when the first time
                // AddNode at both side
                // keep the path with smaller weight (better route)
                if (pw.wt_ >= (*sfind).wt_) {
                    CUBE_LOG_TRACE("from_node_: %s, to_node_: %s, local wt <= remote wt, keep local.",
                                   HexSubstr(pw.from_node_).c_str(),
                                   HexSubstr(pw.to_node_).c_str());
                    return false;
                }
                CUBE_LOG_TRACE("from_node_: %s, to_node_: %s, local pw is old.",
                               HexSubstr(pw.from_node_).c_str(),
                               HexSubstr(pw.to_node_).c_str());
            }

            // need upadte, erase first
            ifind->second.erase(sfind);
        }  // end if (sfind != ifind->second.end())

        // insert new pw or update pw.timestamp_
        ifind->second.insert(pw);
    } else {
        WeightPathSet s{pw};
        dijkstra_table_->insert(std::make_pair(from_node, s));
    }
    CUBE_LOG_TRACE(
        "insert AddVertexWeightPathCore pw.from_node:%s pw.to_node:%s pw.wt:%f "
        "pw.rtt:%f pw.timestamp:%lu",
        HexSubstr(pw.from_node_).c_str(),
        HexSubstr(pw.to_node_).c_str(),
        pw.wt_,
        pw.rtt_,
        pw.timestamp_);

    if (enable_mst_table_) {
        // add to mst table (ignore update timestamp, because mst do not need care about timestamp)
        mst_table_.insert(pw);
        CUBE_LOG_INFO("after insert mst_table size:%u", mst_table_.size());
    }

    return true;
}

bool DijkstraShortestPath::AddVertexWeightPath(const WeightPath& pw, bool check_blacklist) {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);

    CUBE_LOG_TRACE("AddVertexWeightPath limit_list_ size: %u", limit_list_.size());
    auto ifind = limit_list_.find(pw);
    if (ifind != limit_list_.end()) {
        if (check_blacklist) {
            if (pw.timestamp_ <= ifind->second) {
                CUBE_LOG_TRACE(
                    "weightpath in blacklist, forbidden add vertex:%s path:%s->%s timestmap:%lu "
                    "limit_timestamp:%lu",
                    HexSubstr(pw.from_node_).c_str(),
                    HexSubstr(pw.from_node_).c_str(),
                    HexSubstr(pw.to_node_).c_str(),
                    pw.timestamp_,
                    ifind->second);
                return false;
            }
        }

        // remove pw from black_list
        limit_list_.erase(ifind);
        CUBE_LOG_TRACE(
            "remove weightpath: from:%s to:%s timestamp:%lu from blacklist regardless of order, "
            "limit_list size:%u",
            HexSubstr(pw.from_node_).c_str(),
            HexSubstr(pw.to_node_).c_str(),
            pw.timestamp_,
            limit_list_.size());
    }
    bool status1 = AddVertexWeightPathCore(pw);
    WeightPath reverse_pw{pw.to_node_, pw.from_node_, pw.wt_, pw.rtt_, pw.timestamp_};
    bool status2 = AddVertexWeightPathCore(reverse_pw);
    if (status1 || status2) {
        new_update_flag_.store(true);
    }
    return (status1 || status2);
}

bool DijkstraShortestPath::RemoveVertexWeightPathCore(const WeightPath& pw) {
    // attention: do not lock here, must lock outside
    auto from_node = pw.from_node_;
    auto ifind = dijkstra_table_->find(from_node);
    if (ifind == dijkstra_table_->end()) {
        return false;
    }

    auto sfind = ifind->second.find(pw);
    if (sfind == ifind->second.end()) {
        return false;
    }

    // attention: only when timestamp_ in pw is newer then old_pw, meaning remove after
    // add action
    if (pw.timestamp_ < (*sfind).timestamp_) {
        CUBE_LOG_INFO(
            "remove vertex:%s path:%s->%s weight:%f timestamp:%lu failed, path size:%u "
            "dijkstra_table size:%u",
            HexSubstr(from_node).c_str(),
            HexSubstr(from_node).c_str(),
            HexSubstr(pw.to_node_).c_str(),
            pw.wt_,
            pw.timestamp_,
            ifind->second.size(),
            dijkstra_table_->size());
        return false;
    }

    ifind->second.erase(sfind);

    CUBE_LOG_INFO(
        "remove vertex:%s path:%s->%s weight:%f timestamp:%lu ok, path size:%u dijkstra_table "
        "size:%u",
        HexSubstr(from_node).c_str(),
        HexSubstr(from_node).c_str(),
        HexSubstr(pw.to_node_).c_str(),
        pw.wt_,
        pw.timestamp_,
        ifind->second.size(),
        dijkstra_table_->size());

    // after remove the last pw
    if (ifind->second.empty()) {
        dijkstra_table_->erase(ifind);
        CUBE_LOG_INFO("remove vertex:%s, dijkstra_table size:%u",
                      HexSubstr(from_node).c_str(),
                      dijkstra_table_->size());
    }

    if (enable_mst_table_) {
        mst_table_.erase(pw);
        CUBE_LOG_INFO("after erase mst_table size:%u", mst_table_.size());
    }

    return true;
}

bool DijkstraShortestPath::RemoveDijkstraTableNid(std::string xid) {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);

    // First, remove all edges pointing to this node from other nodes' WeightPathSet
    // WeightPathSet is sorted by to_node_, so we can use lower_bound/upper_bound to find range
    WeightPath search_pw;
    search_pw.to_node_ = xid;

    for (auto& item : *dijkstra_table_) {
        auto& weight_path_set = item.second;
        auto range = weight_path_set.equal_range(search_pw);
        if (range.first != range.second) {
            weight_path_set.erase(range.first, range.second);
            CUBE_LOG_INFO("Removed edges to %s from node %s",
                          HexSubstr(xid).c_str(), HexSubstr(item.first).c_str());
        }
    }

    // Then, remove the entry with key xid

    auto it = dijkstra_table_->find(xid);
    if (it != dijkstra_table_->end()) {
        dijkstra_table_->erase(it);
        CUBE_LOG_INFO("Deleted key %s from dijkstra_table", HexSubstr(xid).c_str());
    } else {
        CUBE_LOG_INFO("Key %s not found", HexSubstr(xid).c_str());
    }
    return true;
}

bool DijkstraShortestPath::RemoveVertexWeightPath(const WeightPath& pw) {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    // ignore order, {pw.from_node, pw.to_node} same as {pw.to_node, pw.from_node}
    auto ifind = limit_list_.find(pw);
    if (ifind == limit_list_.end()) {
        limit_list_[pw] = pw.timestamp_;
        CUBE_LOG_INFO(
            "put weightpath: from:%s to:%s timestmap:%lu to blacklist regardless of order, "
            "limit_list size:%u",
            HexSubstr(pw.from_node_).c_str(),
            HexSubstr(pw.to_node_).c_str(),
            pw.timestamp_,
            limit_list_.size());
    } else {
        if (pw.timestamp_ > ifind->second) {
            // attention: key pw.timestamp_ will not change, that is to say pw.timestamp_ != (new)
            // pw.timestamp_, so do not use limit_list_[pw] = pw.timestamp_;
            // limit_list_[pw] = pw.timestamp_;
            limit_list_.erase(ifind);
            limit_list_[pw] = pw.timestamp_;
            CUBE_LOG_INFO(
                "put weightpath: from:%s to:%s timestamp:%lu to blacklist regardless of order, "
                "limit_list "
                "size:%u",
                HexSubstr(pw.from_node_).c_str(),
                HexSubstr(pw.to_node_).c_str(),
                pw.timestamp_,
                limit_list_.size());
        }
    }

    bool status1 = RemoveVertexWeightPathCore(pw);
    WeightPath reverse_pw{pw.to_node_, pw.from_node_, pw.wt_, pw.rtt_, pw.timestamp_};
    bool status2 = RemoveVertexWeightPathCore(reverse_pw);

    if (status1 || status2) {
        new_update_flag_.store(true);
    }

    return (status1 || status2);
}

uint32_t DijkstraShortestPath::NodeSize() {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    return dijkstra_table_->size();
}

std::vector<std::string> DijkstraShortestPath::GetAllNetNodes() const {
    std::vector<std::string> all_nodes;
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    for (const auto& item : *dijkstra_table_) {
        all_nodes.push_back(item.first);
    }

    return all_nodes;
}

bool DijkstraShortestPath::CheckLimitList(const std::string& from_node, const std::string& to_node) {
    WeightPath pw{from_node, to_node};
    return CheckLimitList(pw);
}

bool DijkstraShortestPath::CheckLimitList(const WeightPath& pw) {
    return false;

    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    auto ifind = limit_list_.find(pw);
    if (ifind == limit_list_.end()) {
        return false;
    }
    return true;
}

void DijkstraShortestPath::ClearExpiredLimitList() {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    uint64_t timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    bool expired_status = false;
    for (auto it = limit_list_.begin(); it != limit_list_.end();) {
        if (timestamp > it->second && ((timestamp - it->second) > WEIGHT_PATH_LIMIT_EXPIRED_TIME)) {
            it = limit_list_.erase(it);
            expired_status = true;
        } else {
            ++it;
        }
    }
    if (expired_status) {
        new_update_flag_.store(true);
        CUBE_LOG_DEBUG("ClearExpiredLimitList some expired, now size:%u", limit_list_.size());
    }
}

DijkstraTableMap DijkstraShortestPath::CopyDijkstraTable() const {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    CUBE_LOG_INFO("original djk_table size:%u", dijkstra_table_->size());
    auto djk_table = *dijkstra_table_;
    return djk_table;
}

const LimitMap& DijkstraShortestPath::GetLimitMap() const {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    return limit_list_;
}

std::string DijkstraShortestPath::GetRoutingExchangeHash(
    std::chrono::time_point<std::chrono::system_clock> last_update_neighbors_time,
    const std::string& host_xid,
    NeighborTableQueryNodeFunc query_func) {
    if (!new_update_flag_.load() && !routing_exchange_hash_.empty()) {
        // use old hash
        CUBE_LOG_DEBUG("GetRoutingExchangeHash use old hash:%s", routing_exchange_hash_);
        return routing_exchange_hash_;
    }

    uint64_t last_timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(last_update_neighbors_time.time_since_epoch()).count();
    std::string routing_info;
    // make sure lock in query_func not dead lock
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    for (const auto& item : *dijkstra_table_) {
        for (const auto& sitem : item.second) {
            auto timestamp = sitem.timestamp_;
            if (sitem.from_node_ == host_xid) {
                if (query_func(sitem.to_node_)) {
                    // update timestamp in sendmessage just in case
                    // eg. addnode and removenode will be a disorder, so use new timestamp to send
                    // not necessary update now_timestamp to LimitMap, just case abourt sendmessage
                    if (timestamp < last_timestamp) {
                        timestamp = last_timestamp;
                    }
                } else {
                    continue;
                }
            } else if (sitem.to_node_ == host_xid) {
                if (query_func(sitem.from_node_)) {
                    // update timestamp in sendmessage just in case
                    // eg. addnode and removenode will be a disorder, so use new timestamp to send
                    // not necessary update now_timestamp to LimitMap, just case abourt sendmessage
                    if (timestamp < last_timestamp) {
                        timestamp = last_timestamp;
                    }
                } else {
                    continue;
                }
            }

            char buf[256];
            bzero(buf, sizeof(buf));
            snprintf(buf,
                     sizeof(buf),
                     "from:%s to:%s wt:%f rtt:%f time:%lu",
                     HexSubstr(sitem.from_node_).c_str(),
                     HexSubstr(sitem.to_node_).c_str(),
                     sitem.wt_,
                     sitem.rtt_,
                     timestamp);
            routing_info += std::string(buf);
            CUBE_LOG_DEBUG("routing_exchange_info_djkmap: %s", buf);
        }
    }

    for (const auto& item : limit_list_) {
        auto timestamp = item.first.timestamp_;
        if (item.first.from_node_ == host_xid) {
            if (!query_func(item.first.to_node_)) {
                // update timestamp in sendmessage just in case
                // eg. addnode and removenode will be a disorder, so use new timestamp to send
                // not necessary update now_timestamp to LimitMap, just case abourt sendmessage
                if (timestamp < last_timestamp) {
                    timestamp = last_timestamp;
                }
            } else {
                continue;
            }
        } else if (item.first.to_node_ == host_xid) {
            if (!query_func(item.first.from_node_)) {
                // update timestamp in sendmessage just in case
                // eg. addnode and removenode will be a disorder, so use new timestamp to send
                // not necessary update now_timestamp to LimitMap, just case abourt sendmessage
                if (timestamp < last_timestamp) {
                    timestamp = last_timestamp;
                }
            } else {
                continue;
            }
        }

        char buf[256];
        bzero(buf, sizeof(buf));
        // because LimitsMap discard from/to order
        if (item.first.from_node_ < item.first.to_node_) {
            snprintf(buf,
                     sizeof(buf),
                     "from:%s to:%s wt:%f rtt:%f time:%lu",
                     HexSubstr(item.first.from_node_).c_str(),
                     HexSubstr(item.first.to_node_).c_str(),
                     item.first.wt_,
                     item.first.rtt_,
                     timestamp);
        } else {
            snprintf(buf,
                     sizeof(buf),
                     "from:%s to:%s wt:%f rtt:%f time:%lu",
                     HexSubstr(item.first.to_node_).c_str(),
                     HexSubstr(item.first.from_node_).c_str(),
                     item.first.wt_,
                     item.first.rtt_,
                     timestamp);
        }
        routing_info += std::string(buf);
        CUBE_LOG_DEBUG("routing_exchange_info_limits: %s", buf);
    }

    routing_exchange_hash_ = mycrypto::Digester::Digest(routing_info).hex();
    new_update_flag_.store(false);
    return routing_exchange_hash_;
}

void DijkstraShortestPath::CreateRoutingExchangeSyncMessage(
    std::chrono::time_point<std::chrono::system_clock> last_update_neighbors_time,
    types::SszRoutingExchangeSyncMessage& routing_exchange_req,
    const std::string& host_xid,
    NeighborTableQueryNodeFunc query_func) {
    auto djk_map_ptr = routing_exchange_req.djk_map.get();
    auto wp_map_ptr = djk_map_ptr->wp_map.get();

    uint64_t last_timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(last_update_neighbors_time.time_since_epoch()).count();
    // make sure lock in query_func not dead lock
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);
    for (const auto& item : *dijkstra_table_) {
        types::SszWeightPathList wpl;
        for (const auto& sitem : item.second) {
            auto timestamp = sitem.timestamp_;
            if (sitem.from_node_ == host_xid) {
                if (query_func(sitem.to_node_)) {
                    // update timestamp in sendmessage just in case
                    // eg. addnode and removenode will be a disorder, so use new timestamp to send
                    // not necessary update now_timestamp to LimitMap, just case abourt sendmessage
                    if (timestamp < last_timestamp) {
                        timestamp = last_timestamp;
                    }
                } else {
                    continue;
                }
            } else if (sitem.to_node_ == host_xid) {
                if (query_func(sitem.from_node_)) {
                    // update timestamp in sendmessage just in case
                    // eg. addnode and removenode will be a disorder, so use new timestamp to send
                    // not necessary update now_timestamp to LimitMap, just case abourt sendmessage
                    if (timestamp < last_timestamp) {
                        timestamp = last_timestamp;
                    }
                } else {
                    continue;
                }
            }
            types::SszWeightPath wp;
            wp.from_node = sitem.from_node_;
            wp.to_node = sitem.to_node_;
            wp.weight = std::to_string(sitem.wt_);
            wp.rtt = std::to_string(sitem.rtt_);
            wp.timestamp = timestamp;
            auto wp_ptr = std::make_shared<types::SszWeightPath>(std::move(wp));
            wpl.wp_list.PushBack(wp_ptr);
        }
        auto wpe = std::make_shared<types::WpMapEntry>();
        wpe->key = item.first;
        wpe->value = std::move(wpl);
        wp_map_ptr->PushBack(wpe);
    }

    for (const auto& item : limit_list_) {
        auto timestamp = item.first.timestamp_;
        if (item.first.from_node_ == host_xid) {
            if (!query_func(item.first.to_node_)) {
                // update timestamp in sendmessage just in case
                // eg. addnode and removenode will be a disorder, so use new timestamp to send
                // not necessary update now_timestamp to LimitMap, just case abourt sendmessage
                if (timestamp < last_timestamp) {
                    timestamp = last_timestamp;
                }
            } else {
                continue;
            }
        } else if (item.first.to_node_ == host_xid) {
            if (!query_func(item.first.from_node_)) {
                // update timestamp in sendmessage just in case
                // eg. addnode and removenode will be a disorder, so use new timestamp to send
                // not necessary update now_timestamp to LimitMap, just case abourt sendmessage
                if (timestamp < last_timestamp) {
                    timestamp = last_timestamp;
                }
            } else {
                continue;
            }
        }
        types::SszWeightPath swp;
        swp.from_node = item.first.from_node_;
        swp.to_node = item.first.to_node_;
        swp.weight = std::to_string(item.first.wt_);
        swp.rtt = std::to_string(item.first.rtt_);
        swp.timestamp = timestamp;
        auto swp_item = std::make_shared<types::SszWeightPath>(std::move(swp));
        routing_exchange_req.limit_list.PushBack(swp_item);
    }

    return;
}

bp::ptree DijkstraShortestPath::TraverseDijkstraTableAndRun(std::string target_nid) {
    std::unique_lock<std::mutex> lock(dijkstra_table_mutex_);

    bp::ptree info_tree;
    for (const auto& item : *dijkstra_table_) {
        bp::ptree vec_node;

        auto str_tmp = HexSubstr(item.first);
        size_t pos = str_tmp.rfind("..");
        if (pos != std::string::npos) {
            str_tmp = str_tmp.substr(pos + 2);
        }
        if (target_nid != "" && target_nid.find(str_tmp) == std::string::npos) {
            continue;
        }
        for (const auto& sitem : item.second) {
            bp::ptree p_item;
            auto str = HexSubstr(sitem.to_node_);
            size_t spos = str.rfind("..");
            if (spos != std::string::npos) {
                str = str.substr(spos + 2);
            }
            p_item.put("", str);
            vec_node.push_back(std::make_pair("", p_item));
        }
        info_tree.add_child(HexSubstr(item.first), vec_node);
    }

    return info_tree;
}

// end DijkstraShortestPath

// begin RoutingStrategy

RoutingStrategy::RoutingStrategy(const std::string& host, bool enable_mst_table)
        : DijkstraShortestPath(enable_mst_table), host_id_{host} {}

void RoutingStrategy::AddNode(const std::string& from_node, const std::string& to_node) {
    WeightPath pw{from_node, to_node};
    AddNode(pw);
}

void RoutingStrategy::AddNode(const WeightPath& pw) {
    if (AddVertexWeightPath(pw, false)) {
        CUBE_LOG_INFO("reset current_djk_update_count_ is %u.", current_djk_update_count_.load());
        ++current_djk_update_count_;
    }
}

void RoutingStrategy::RemoveNode(const std::string& from_node, const std::string& to_node) {
    WeightPath pw{from_node, to_node};
    RemoveNode(pw);
}

void RoutingStrategy::RemoveNode(const WeightPath& pw) {
    if (RemoveVertexWeightPath(pw)) {
        CUBE_LOG_INFO("reset current_djk_update_count_ is %u.", current_djk_update_count_.load());
        ++current_djk_update_count_;
    }
}

bool RoutingStrategy::UpdateDijkstraTable(const std::shared_ptr<DijkstraTableMap>& whole_route_info,
                                          bool replace_force) {
    bool update_status = DijkstraShortestPath::UpdateDijkstraTable(whole_route_info, replace_force);
    if (update_status) {
        CUBE_LOG_DEBUG("reset current_djk_update_count_ is %u.", current_djk_update_count_.load());
        ++current_djk_update_count_;
    }

    return update_status;
}

void RoutingStrategy::PrintRoutePathMap() {
    // attention: not lock here, lock outside

    CUBE_LOG_DEBUG("===my host:%s route_path_maps:", HexSubstr(host_id_).c_str());
    for (const auto& fitem : route_path_maps_) {
        for (const auto& item : fitem.second) {
            if (item.first == host_id_) {
                continue;
            }

            std::string info;
            for (uint32_t i = 0; i < item.second.route_path_.size(); ++i) {
                if (i != (item.second.route_path_.size() - 1)) {
                    info += HexSubstr(item.second.route_path_[i]) + ",";
                } else {
                    info += HexSubstr(item.second.route_path_[i]);
                }
            }

            CUBE_LOG_DEBUG("route_path_map:%s from:%s to:%s weight:%f path_size:%u paths: %s",
                           fitem.first,
                           HexSubstr(host_id_).c_str(),
                           HexSubstr(item.first).c_str(),
                           item.second.total_wt_,
                           item.second.route_path_.size(),
                           info.c_str());

        }  // end for (const auto& item : fitem.second) {
    }  // end for (const auto& fitem : route_path_maps_) {

    return;
}

bp::ptree RoutingStrategy::GetRoutePathInfo(std::string target_nid) {
    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
    bp::ptree info_tree;
    for (const auto& fitem : route_path_maps_) {
        bp::ptree outer_node;
        for (const auto& item : fitem.second) {
            if (item.first == host_id_) {
                continue;
            }
            bp::ptree vec_node;

            auto inner_key_tmp = HexSubstr(item.first);
            size_t inner_key_tmp_pos = inner_key_tmp.rfind("..");
            if (inner_key_tmp_pos != std::string::npos) {
                inner_key_tmp = inner_key_tmp.substr(inner_key_tmp_pos + 2);
            }

            if (target_nid != "" && target_nid.find(inner_key_tmp) == std::string::npos) {
                continue;
            }

            for (uint32_t i = 0; i < item.second.route_path_.size(); ++i) {
                auto str_tmp = HexSubstr(item.second.route_path_[i]);
                size_t pos = str_tmp.rfind("..");
                if (pos != std::string::npos) {
                    str_tmp = str_tmp.substr(pos + 2);
                }

                bp::ptree pitem;

                pitem.put("", str_tmp);
                vec_node.push_back(std::make_pair("", pitem));
            }
            outer_node.add_child(inner_key_tmp, vec_node);
        }
        info_tree.add_child(fitem.first, outer_node);
    }
    return info_tree;
}

// query whole route path list from {host_node} to {to} belong to {host_node}, name is algrithom
std::vector<std::string> RoutingStrategy::QueryWholeRoutePath(const std::string& to, const std::string& name) {
    if (to == host_id_) {
        CUBE_LOG_INFO("query next route path from self to self:%s", HexSubstr(to).c_str());
        return {};
    }

    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
    if (route_path_maps_.empty() || (route_path_maps_.find(name) == route_path_maps_.end())) {
        // expired, need recalculate
        if (name == "spt") {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");
        } else {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");

            RoutePathMap bfs_route_path_map;
            BfsPath(host_id_, bfs_route_path_map);
            route_path_maps_[name] = bfs_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:%s", name);
        }
        CorrectRoutePathMap(false);
    }

    auto ifind = route_path_maps_.find(name);
    if (ifind == route_path_maps_.end()) {
        CUBE_LOG_WARN("query route path from %s to %s error, not found name:%s",
                      HexSubstr(host_id_).c_str(),
                      HexSubstr(to).c_str(),
                      name);
        return {};
    }

    auto sfind = ifind->second.find(to);
    if (sfind == ifind->second.end()) {
        CUBE_LOG_WARN("query route path from %s to %s error", HexSubstr(host_id_).c_str(), HexSubstr(to).c_str());
        return {};
    }

    // route_path size is 1, usually dest is host
    // route_path size is 2, usually dest is directlly connecting
    // route_path size is bigger 2, should relay

    if (sfind->second.route_path_.size() < 2) {
        // invalid route path, vec[0] is {from_node}, vec[size-1] is {to_node}
        CUBE_LOG_WARN("query route path from %s to %s error, invalid route path size:%u",
                      HexSubstr(host_id_).c_str(),
                      HexSubstr(to).c_str(),
                      sfind->second.route_path_.size());
        return {};
    }

    return sfind->second.route_path_;
}

float RoutingStrategy::QueryRoutePathRtt(const std::string& to) {
    float total = 0.0;
    if (host_id_ == to) {
        return total;
    }

    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
    std::string name = "spt";
    if (route_path_maps_.empty() || (route_path_maps_.find(name) == route_path_maps_.end())) {
        // that means spt is default
        RoutePathMap spt_route_path_map;
        ShortestPath(host_id_, spt_route_path_map);
        route_path_maps_[name] = spt_route_path_map;
        CUBE_LOG_INFO("recalculate route path of name:spt");

        CorrectRoutePathMap(false);
    }

    auto ifind = route_path_maps_.find(name);
    if (ifind == route_path_maps_.end()) {
        CUBE_LOG_WARN("query route path rtt from %s to %s error, not found name:%s",
                      HexSubstr(host_id_).c_str(),
                      HexSubstr(to).c_str(),
                      name);
        return INF;
    }

    auto sfind = ifind->second.find(to);
    if (sfind == ifind->second.end()) {
        CUBE_LOG_WARN("query route path rtt from %s to %s error", HexSubstr(host_id_).c_str(), HexSubstr(to).c_str());
        return INF;
    }
    if (sfind->second.route_path_.size() >= 2) {
        total = sfind->second.total_rtt_;
    }
    return total;
}

// query leaf node in which spt tree branch belong to {host_node};
// return map, key is the first subnode from {host_node} of tree branch, value is leaf nodes which
// is in this tree branch
std::map<std::string, std::vector<std::string>> RoutingStrategy::QueryTreeBranch(
    const std::set<std::string>& leaf_nodes,
    const std::string& name) {
    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
    if (route_path_maps_.empty() || (route_path_maps_.find(name) == route_path_maps_.end())) {
        // expired, need recalculate

        if (name == "spt") {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");
        } else {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");

            RoutePathMap bfs_route_path_map;
            BfsPath(host_id_, bfs_route_path_map);
            route_path_maps_[name] = bfs_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:%s", name);
        }
        CorrectRoutePathMap(false);
    }

    std::map<std::string, std::vector<std::string>> result;
    std::string empty_string_key;

    auto ifind = route_path_maps_.find(name);
    if (ifind == route_path_maps_.end()) {
        CUBE_LOG_WARN("query tree branch from:%s error, not found name:%s",
                      HexSubstr(host_id_).c_str(), name);
        return result;
    }

    for (const auto& leaf_node : leaf_nodes) {
        if (leaf_node == host_id_) {
            CUBE_LOG_DEBUG("query tree branch ignore host:", HexSubstr(host_id_).c_str());
            continue;
        }

        auto sfind = ifind->second.find(leaf_node);
        if (sfind == ifind->second.end()) {
            CUBE_LOG_WARN("query tree branch from %s to %s error",
                          HexSubstr(host_id_).c_str(),
                          HexSubstr(leaf_node).c_str());
            auto& sub_leaf_nodes = result[empty_string_key];
            sub_leaf_nodes.push_back(leaf_node);
            continue;
        }

        if (sfind->second.route_path_.size() < 2) {
            // invalid route path, vec[0] is {from_node}, vec[size-1] is {to_node}
            CUBE_LOG_WARN("query tree branch from %s to %s error, invalid route path size:%u",
                          HexSubstr(host_id_).c_str(),
                          HexSubstr(leaf_node).c_str(),
                          sfind->second.route_path_.size());
            auto& sub_leaf_nodes = result[empty_string_key];
            sub_leaf_nodes.push_back(leaf_node);
            continue;
        }

        auto& tree_branch_first_node = sfind->second.route_path_[1];
        auto& sub_leaf_nodes = result[tree_branch_first_node];
        sub_leaf_nodes.push_back(leaf_node);
        CUBE_LOG_DEBUG("query tree branch from %s to %s, next node is %s, sub_leaf_nodes:%u",
                       HexSubstr(host_id_).c_str(),
                       HexSubstr(leaf_node).c_str(),
                       HexSubstr(sfind->second.route_path_[1]).c_str(),
                       sub_leaf_nodes.size());
    }

    return result;
}

std::map<std::string, std::vector<std::string>> RoutingStrategy::QueryTreeBranch(const std::string& name) {
    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
    if (route_path_maps_.empty() || (route_path_maps_.find(name) == route_path_maps_.end())) {
        // expired, need recalculate

        if (name == "spt") {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");
        } else {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");

            RoutePathMap bfs_route_path_map;
            BfsPath(host_id_, bfs_route_path_map);
            route_path_maps_[name] = bfs_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:%s", name);
        }
        CorrectRoutePathMap(false);
    }

    std::map<std::string, std::vector<std::string>> result;

    auto ifind = route_path_maps_.find(name);
    if (ifind == route_path_maps_.end()) {
        CUBE_LOG_WARN("query whole tree branch from:%s error, not found name:%s",
                      HexSubstr(host_id_).c_str(), name);
        return result;
    }

    // query whole tree branch
    for (const auto& spt_item : ifind->second) {
        const auto& leaf_node = spt_item.first;
        if (leaf_node == host_id_) {
            continue;
        }
        const auto& route_path = spt_item.second.route_path_;

        if (route_path.size() < 2) {
            // invalid route path, vec[0] is {from_node}, vec[size-1] is {to_node}
            CUBE_LOG_WARN("query tree branch from %s error, invalid route path size:%u, leaf_node:%s",
                          HexSubstr(host_id_).c_str(),
                          route_path.size(),
                          HexSubstr(leaf_node).c_str());
            continue;
        }

        auto& tree_branch_first_node = route_path[1];
        auto& sub_leaf_nodes = result[tree_branch_first_node];
        sub_leaf_nodes.push_back(leaf_node);
        CUBE_LOG_DEBUG("query tree branch from %s, next node is %s, sub_leaf_nodes:%zu",
                       HexSubstr(host_id_).c_str(),
                       HexSubstr(route_path[1]).c_str(),
                       sub_leaf_nodes.size());
    }
    CUBE_LOG_DEBUG("query tree branch from %s, size:%zu", HexSubstr(host_id_).c_str(),
                   result.size());
    return result;
}

// query next route path to {to} in spt(shortest path tree) belong to {host_node}
std::string RoutingStrategy::QueryNextRoutePath(const std::string& to, const std::string& name) {
    if (to == host_id_) {
        CUBE_LOG_INFO("query next route path from self to self:%s", HexSubstr(to).c_str());
        return "";
    }

    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);

    if (route_path_maps_.empty() || (route_path_maps_.find(name) == route_path_maps_.end())) {
        // expired, need recalculate

        if (name == "spt") {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");
        } else {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");

            RoutePathMap bfs_route_path_map;
            BfsPath(host_id_, bfs_route_path_map);
            route_path_maps_[name] = bfs_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:%s", name);
        }
        CorrectRoutePathMap(false);
    }

    auto ifind = route_path_maps_.find(name);
    if (ifind == route_path_maps_.end()) {
        CUBE_LOG_WARN("query route path from:%s error, not found name:%s", HexSubstr(host_id_).c_str(), name.c_str());
        return "";
    }

    auto sfind = ifind->second.find(to);
    if (sfind == ifind->second.end()) {
        CUBE_LOG_WARN("query route path from %s to %s error", HexSubstr(host_id_).c_str(), HexSubstr(to).c_str());
        return "";
    }
    if (sfind->second.route_path_.size() < 2) {
        // invalid route path, vec[0] is {from_node}, vec[size-1] is {to_node}
        CUBE_LOG_WARN("query route path from %s to %s error, invalid route path size:%u",
                      HexSubstr(host_id_).c_str(),
                      HexSubstr(to).c_str(),
                      sfind->second.route_path_.size());
        return "";
    }
    CUBE_LOG_DEBUG("query next route path from %s to %s, next node is %s",
                   HexSubstr(host_id_).c_str(),
                   HexSubstr(to).c_str(),
                   HexSubstr(sfind->second.route_path_[1]).c_str());
    return sfind->second.route_path_[1];
}

// query next layer sub nodes from {host_node} in spt(shortest path tree) belong to {host_node}
std::vector<std::string> RoutingStrategy::QuerySubNodes(const std::string& name) {
    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);

    if (route_path_maps_.empty() || (route_path_maps_.find(name) == route_path_maps_.end())) {
        if (name == "spt") {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");
        } else {
            // that means spt is default
            RoutePathMap spt_route_path_map;
            ShortestPath(host_id_, spt_route_path_map);
            route_path_maps_["spt"] = spt_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:spt");

            RoutePathMap bfs_route_path_map;
            BfsPath(host_id_, bfs_route_path_map);
            route_path_maps_[name] = bfs_route_path_map;
            CUBE_LOG_INFO("recalculate route path of name:%s", name);
        }
        CorrectRoutePathMap(false);
    }

    auto ifind = route_path_maps_.find(name);
    if (ifind == route_path_maps_.end()) {
        CUBE_LOG_WARN("query subnodes from:%s error, not found name:%s", HexSubstr(host_id_).c_str(), name.c_str());
        return {};
    }

    std::set<std::string> tree_subnodes;
    for (const auto& item : ifind->second) {
        const auto& route_list = item.second.route_path_;
        for (uint32_t i = 0; i < route_list.size(); ++i) {
            if (route_list[i] == host_id_ && (i != route_list.size() - 1)) {
                tree_subnodes.insert(route_list[i + 1]);
                break;
            }
        }
    }

    CUBE_LOG_DEBUG("RoutingStrategy QuerySubNodes %u", tree_subnodes.size());

    return {tree_subnodes.begin(), tree_subnodes.end()};
}

bool RoutingStrategy::CheckAllNodesReachable() {
    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
    std::string name = "spt";
    auto ifind = route_path_maps_.find(name);
    if (ifind == route_path_maps_.end()) {
        CUBE_LOG_WARN("query route path from:%s error, not found name:%s", HexSubstr(host_id_).c_str(), name.c_str());
        return false;
    }

    if (ifind->second.size() < NodeSize()) {
        // the size of map which keep all route_path from host to other nodes is smaller than
        // total nodes number
        return false;
    }

    for (const auto& item : ifind->second) {
        auto& route_path = item.second.route_path_;
        if (route_path.back() != item.first) {
            // usually not come here
            // the last is the dest node, need match item.first
            return false;
        }
    }

    return true;
}

double RoutingStrategy::GetReachRate() {
    std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
    if (NodeSize() == 0) {
        return 0.0;
    }

    std::string name = "spt";
    auto ifind = route_path_maps_.find(name);
    if (ifind == route_path_maps_.end()) {
        CUBE_LOG_WARN("query route path from:%s error, not found name:%s", HexSubstr(host_id_).c_str(), name.c_str());
        return 0.0;
    }

    return ifind->second.size() / static_cast<double>(NodeSize()) * 100.0;
}

// find sub nodes from host(meaning in minimum spanning tree, which nodes connected with host)
std::vector<std::string> RoutingStrategy::MstSubNodes() {
    std::vector<std::string> mst_sub_nodes;
    auto mini_span_tree = KruskalsMst();
    for (const auto& wt : mini_span_tree) {
        if (wt.from_node_ == host_id_) {
            mst_sub_nodes.push_back(wt.to_node_);
        }
        if (wt.to_node_ == host_id_) {
            mst_sub_nodes.push_back(wt.from_node_);
        }
    }

    return mst_sub_nodes;
}

void RoutingStrategy::RecalculateRouting() {
    if (raw_djk_update_count_.load() == current_djk_update_count_.load()) {
        // no need re-calculate
        CUBE_LOG_DEBUG("raw_djk_update_count_ :%u , current_djk_update_count_: %u",
                       raw_djk_update_count_.load(),
                       current_djk_update_count_.load());
        std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
        static uint64_t count = 0;
        if (count % 15 == 0) {  // 15 * 2s = 30s
            PrintRoutePathMap();
        }
        ++count;
        return;
    }

    // assign current djk_update_count_ to raw_djk_update_count_, if current_djk_update_count_ updates during subsequent
    // calculation, the process will be triggered again
    CUBE_LOG_DEBUG("before recalculate spt, raw_djk_update_count_ :%u , current_djk_update_count_: %u",
                   raw_djk_update_count_.load(),
                   current_djk_update_count_.load());
    raw_djk_update_count_.store(current_djk_update_count_.load());
    {
        std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
        // empty route_path_map or something new route add or remove, routing need recalculate
        // attention: clear route_path_map_ is very important
        std::string name = "spt";
        RoutePathMap spt_route_path_map;
        ShortestPath(host_id_, spt_route_path_map);
        route_path_maps_[name] = spt_route_path_map;
        CUBE_LOG_INFO("recalculate route path of name:%s", name);

        name = "bfs1";
        RoutePathMap bfs_route_path_map;
        BfsPath(host_id_, bfs_route_path_map);
        route_path_maps_[name] = bfs_route_path_map;
        CUBE_LOG_INFO("recalculate route path of name:%s", name);

        CorrectRoutePathMap(false);

        PrintRoutePathMap();
    }
    PrintDijkstraTable();
    ClearExpiredLimitList();
    CUBE_LOG_INFO(
        "after recalculate spt, raw_djk_update_count_ :%u , current_djk_update_count_: %u, recalculate dijkstra "
        "shortestpath",
        raw_djk_update_count_.load(),
        current_djk_update_count_.load());
}

void RoutingStrategy::UpdateNeighbors(const std::set<std::string>& nodes_set) {
    std::unique_lock<std::mutex> lock(nodes_set_mutex_);
    nodes_set_ = std::move(nodes_set);
}

void RoutingStrategy::CorrectRoutePathMap(bool use_lock) {
    std::set<std::string> nodes_set_tmp;
    {
        std::unique_lock<std::mutex> lock(nodes_set_mutex_);
        nodes_set_tmp = nodes_set_;
    }

    auto callback = [this, &nodes_set_tmp]() -> void {
        for (auto& item : route_path_maps_) {
            auto name = item.first;
            auto& route_path_map = item.second;

            for (const auto& jtem : nodes_set_tmp) {
                auto ifind = route_path_map.find(jtem);
                if (ifind != route_path_map.end()) {
                    auto& dest_node = ifind->first;
                    auto& route_path = ifind->second;
                    if (route_path.route_path_.size() != 2) {
                        CUBE_LOG_WARN(
                            "CorrectRoutePathMap name:%s found invalid route_path from %s to "
                            "%s error, invalid route path size:%u, now correct route_path and dijkstra_table",
                            name.c_str(),
                            HexSubstr(host_id_).c_str(),
                            HexSubstr(dest_node).c_str(),
                            route_path.route_path_.size());

                        // correct route_path_maps_
                        route_path.route_path_.clear();
                        route_path.route_path_.push_back(host_id_);
                        route_path.route_path_.push_back(dest_node);

                        // sync update dijkstra_table_ to ensure correct path in next calculation
                        uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                                 std::chrono::system_clock::now().time_since_epoch())
                                                 .count();
                        WeightPath pw{host_id_, dest_node, 1.0, 1.0, timestamp};
                        AddVertexWeightPath(pw, false);
                    }
                } else {
                    RoutePath make_route_path{host_id_, jtem, 1.0, 1.0};
                    route_path_map[jtem] = make_route_path;
                    CUBE_LOG_WARN(
                        "CorrectRoutePathMap name:%s found not exist route_path from %s to "
                        "%s error, now correct route_path and dijkstra_table",
                        name.c_str(),
                        HexSubstr(host_id_).c_str(),
                        HexSubstr(jtem).c_str());

                    // sync update dijkstra_table_
                    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                             std::chrono::system_clock::now().time_since_epoch())
                                             .count();
                    WeightPath pw{host_id_, jtem, 1.0, 1.0, timestamp};
                    AddVertexWeightPath(pw, false);
                }  // end if (ifind != route_path_map.end()) {

            }  // end for (const auto& jtem : nodes_set_tmp) {

        }  // end for (auto& item : route_path_maps_) {
    };

    if (use_lock) {
        std::unique_lock<std::mutex> lock(route_path_maps_mutex_);
        callback();
    } else {
        callback();
    }

    return;
}

}  // namespace cubenet
