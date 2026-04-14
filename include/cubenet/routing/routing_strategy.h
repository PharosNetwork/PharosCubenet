// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ROUTING_ROUTING_STRATEGY_H_
#define CUBENET_INCLUDE_ROUTING_ROUTING_STRATEGY_H_

#include <atomic>
#include <chrono>
#include <iostream>
#include <map>
#include <mutex>
#include <queue>
#include <set>
#include <string>
#include <vector>
#include <functional>

#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>

#include "include/cubenet/routing/routing_utils.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "src/schema/cubenet.ssz.h"

namespace bp = boost::property_tree;

namespace cubenet {

// meaning a route from {from_node} to {to_node}
// different from WeightPath, RoutePath means maximum of probability {from_node} is not connected
// with {to_node} directly
struct RoutePath {
  public:
    RoutePath() {
        // for better performance, assume at least 3 route path
        route_path_.reserve(3);
    }

    RoutePath(const Vertex& from_node, const Vertex& to_node, const Weight& total_wt, float total_rtt)
            : from_node_{from_node}, to_node_{to_node}, total_wt_{total_wt}, total_rtt_{total_rtt} {
        // for better performance, assume at least 3 route path
        route_path_.reserve(3);
    }

    bool operator==(const RoutePath& route_path) const {
        if ((from_node_ == route_path.from_node_) && (to_node_ == route_path.to_node_)
            && (route_path_ == route_path.route_path_)) {
            // do not need cmp total_wt and total_rtt
            return true;
        }
        return false;
    }

  public:
    Vertex from_node_;
    Vertex to_node_;
    // the total weight from {from_node} to {to_node}
    Weight total_wt_{INF};
    float total_rtt_{INF};
    // store the shortest path vertex from {from_node} to {to_node}, vector[0] is {from_node},
    // vector[size-1] is {to_node}
    std::vector<Vertex> route_path_;
};

// key is {to_node}, value is RoutePath
using RoutePathMap = std::map<Vertex, RoutePath>;

class DSU {
  public:
    DSU() = default;
    ~DSU() = default;

    Vertex Find(const Vertex& i) {
        auto ifind = parent_.find(i);
        if (ifind == parent_.end()) {
            // not found, as -1
            return i;
        }

        return Find(ifind->second);
    }

    void Unite(const Vertex& x, const Vertex& y) {
        auto p1 = Find(x);
        auto p2 = Find(y);

        if (p1 != p2) {
            auto rfind1 = rank_.find(p1);
            auto rfind2 = rank_.find(p2);

            if (rfind1 == rank_.end()) {
                // init
                rank_[p1] = 1;
            }

            if (rfind2 == rank_.end()) {
                // init
                rank_[p2] = 1;
            }

            if (rank_[p1] < rank_[p2]) {
                parent_[p1] = p2;
                rank_[p2] += rank_[p1];
            } else {
                parent_[p2] = p1;
                rank_[p1] += rank_[p2];
            }
        }
    }

  private:
    // key is vertex, value is parent of vertex
    std::map<Vertex, Vertex> parent_;
    // key is vertex, value is rank(directlly sub nodes number)
    std::map<Vertex, uint32_t> rank_;
};

using NeighborTableQueryNodeFunc = std::function<bool(const std::string& xid)>;

// manage routes in all nodes
class DijkstraShortestPath {
  public:
    explicit DijkstraShortestPath(bool enable_mst_table = false);
    virtual ~DijkstraShortestPath() = default;

  public:
    // using dijkstra algorithm to calculate shortest path from from_node to all other vertices
    virtual void ShortestPath(const Vertex& from_node, RoutePathMap& routes) const;
    // BFS: Breadth-First Search
    virtual void BfsPath(const Vertex& from_node, RoutePathMap& routes) const;
    // Prints shortest paths from src to all other vertices
    virtual void PrintDijkstraTable() const;
    // update all dijkstra_table, if set force_replace true, than will reset dijkstra_table_ =
    // whole_route_info(only for demo)
    virtual bool UpdateDijkstraTable(const std::shared_ptr<DijkstraTableMap>& whole_route_info,
                                     bool force_replace = false);
    // add vertex
    virtual bool AddVertexWeightPath(const WeightPath& pw, bool check_blacklist = true);
    virtual bool AddVertexWeightPathCore(const WeightPath& pw);
    // remove vertex from dijkstra_table
    virtual bool RemoveVertexWeightPath(const WeightPath& pw);
    virtual bool RemoveDijkstraTableNid(std::string nid);
    virtual bool RemoveVertexWeightPathCore(const WeightPath& pw);
    virtual DijkstraTableMap CopyDijkstraTable() const;
    virtual std::string GetRoutingExchangeHash(
        std::chrono::time_point<std::chrono::system_clock> last_update_neighbors_time,
        const std::string& host_xid,
        NeighborTableQueryNodeFunc query_func);
    virtual void CreateRoutingExchangeSyncMessage(
        std::chrono::time_point<std::chrono::system_clock> last_update_neighbors_time,
        types::SszRoutingExchangeSyncMessage& routing_exchange_req,
        const std::string& host_xid,
        NeighborTableQueryNodeFunc query_func);
    virtual const LimitMap& GetLimitMap() const;
    virtual std::vector<WeightPath> KruskalsMst();
    virtual uint32_t NodeSize();
    virtual std::vector<std::string> GetAllNetNodes() const;

    virtual bool CheckLimitList(const WeightPath& pw);
    virtual bool CheckLimitList(const std::string& from_node, const std::string& to_node);
    virtual void ClearExpiredLimitList();

    virtual bp::ptree TraverseDijkstraTableAndRun(std::string target_nid);

  private:
    std::shared_ptr<DijkstraTableMap> dijkstra_table_;
    // minimum_spanning_tree, store the mst edges
    MstTable mst_table_;
    // enable mst or not, default is not-enable
    bool enable_mst_table_{false};
    LimitMap limit_list_;
    mutable std::mutex dijkstra_table_mutex_;
    std::atomic<bool> new_update_flag_{false};
    std::string routing_exchange_hash_;
};

class RoutingStrategy : public DijkstraShortestPath {
  public:
    explicit RoutingStrategy(const std::string& host, bool enable_mst_table = false);
    virtual ~RoutingStrategy() = default;

  public:
    void RecalculateRouting();
    // add vertex using default weight 1
    void AddNode(const std::string& from_node, const std::string& to_node);
    void AddNode(const WeightPath& pw);
    // remove vertex from dijkstra_table
    void RemoveNode(const std::string& from_node, const std::string& to_node);
    void RemoveNode(const WeightPath& pw);
    // update all dijkstra_table, if set force_replace true, than will reset dijkstra_table_ =
    // whole_route_info(only for demo)
    bool UpdateDijkstraTable(const std::shared_ptr<DijkstraTableMap>& whole_route_info,
                             bool force_replace = false) override;

    // query whole shortest path list from {host_node} to {to} in spt(shortest path tree) belong to
    // {host_node}
    // name: the name of algorithm to calculate route path, such as "spt", "bfs1", "bfs2"
    std::vector<std::string> QueryWholeRoutePath(const std::string& to, const std::string& name = "spt");
    // query next route path to {to} in spt(shortest path tree) belong to {host_node}
    std::string QueryNextRoutePath(const std::string& to, const std::string& name = "spt");
    // query next layer sub nodes from {host_node} in spt(shortest path tree) belong to {host_node}
    std::vector<std::string> QuerySubNodes(const std::string& name = "spt");

    // in minimum spanning tree, which nodes connected with host node
    std::vector<std::string> MstSubNodes();

    // check from host to other nodes is reachable or not? meaning is there a network-island?
    bool CheckAllNodesReachable();
    double GetReachRate();

    // query leaf node in which spt tree branch belong to {host_node};
    // return map, key is the first subnode from {host_node} of tree branch, value is leaf nodes
    // which is in this tree branch if leaf_nodes is empty, then query whole tree branch from
    // {host_node}
    std::map<std::string, std::vector<std::string>> QueryTreeBranch(const std::set<std::string>& leaf_nodes,
                                                                    const std::string& name = "spt");
    // same as above, but this function query whole tree branch from {host_node}
    std::map<std::string, std::vector<std::string>> QueryTreeBranch(const std::string& name = "spt");

    float QueryRoutePathRtt(const std::string& to);
    bp::ptree GetRoutePathInfo(std::string target_nid);
    void UpdateNeighbors(const std::set<std::string>& nodes_set);

  private:
    void PrintRoutePathMap();
    void PrintRoutePathMap(const std::string& from);
    void CorrectRoutePathMap(bool use_lock);

  private:
    std::string host_id_;

    // flag of addnode/removenode, if has new update, set true
    std::atomic<uint64_t> raw_djk_update_count_{0};
    std::atomic<uint64_t> current_djk_update_count_{0};
    // cache host_id to all others nodes route path and total weight
    // key is the name of algorithm to calculate route path, such as "bfs1", "bfs2"
    std::map<std::string, RoutePathMap> route_path_maps_;
    // std::chrono::steady_clock::time_point route_path_map_update_;
    mutable std::mutex route_path_maps_mutex_;

    mutable std::mutex nodes_set_mutex_;
    std::set<std::string> nodes_set_;
};

using RoutingStrategyPtr = std::shared_ptr<RoutingStrategy>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ROUTING_ROUTING_STRATEGY_H_
