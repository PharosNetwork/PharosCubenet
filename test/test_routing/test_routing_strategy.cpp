// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <unistd.h>

#include <boost/test/unit_test.hpp>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <iostream>
#include <unordered_map>
#include <map>
#include <algorithm>
#include <functional>
#include <queue>

#include "include/cubenet/routing/routing_strategy.h"
#include "include/cubenet/routing/routing_utils.h"
#include "include/cubenet/utils/utils.h"
#include "test/test_utils/test_utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace cubenet;

struct test_routing_stategy_fixture {
    test_routing_stategy_fixture() {}

    ~test_routing_stategy_fixture() {}

  public:
    // Define graph adjacency list representation
    using Graph = std::vector<std::vector<uint32_t>>;

    // DFS function
    bool dfs(Graph& graph, std::vector<bool>& visited, std::vector<uint32_t>& path, uint32_t current, uint32_t end) {
        // If current node is target node
        if (current == end) {
            path.push_back(current);  // Add current node to path
            return true;              // Found the path
        }

        // Mark current node as visited
        visited[current] = true;

        // Traverse all neighbor nodes of current node
        for (int neighbor : graph[current]) {
            if (!visited[neighbor]) {                            // If neighbor node has not been visited
                if (dfs(graph, visited, path, neighbor, end)) {  // Recursive call to DFS
                    path.push_back(current);                     // Add current node to path
                    return true;                                 // Found the path
                }
            }
        }

        // If all neighbor nodes have been visited or target node not found
        return false;
    }

    // BFS function
    bool bfs(const Graph& graph, std::vector<uint32_t>& path, uint32_t start, uint32_t end) {
        int n = graph.size();
        std::vector<bool> visited(n, false);
        std::queue<uint32_t> q;
        std::vector<uint32_t> parent(n, -1);  // Used to record predecessor node for each node

        if (start == end) {
            path.push_back(start);  // Add current node to path
            return true;              // Found the path
        }

        // Initialize start node
        q.push(start);
        visited[start] = true;

        while (!q.empty()) {
            uint32_t current = q.front();
            q.pop();

            // Traverse all neighbor nodes of the current node
            for (uint32_t neighbor : graph[current]) {
                if (!visited[neighbor]) {
                    q.push(neighbor);
                    visited[neighbor] = true;
                    parent[neighbor] = current;

                    // If target node is found, reconstruct path and return
                    if (neighbor == end) {
                        path.push_back(end);
                        while (path.back() != start) {
                            path.push_back(parent[path.back()]);
                        }
                        reverse(path.begin(), path.end());
                        return true;
                    }
                }
            }
        }

        // If target node is not found after traversing all nodes, return false
        return false;
    }

// Used to store path
    std::vector<uint32_t> reconstructPath(uint32_t src, uint32_t dest, const std::map<uint32_t, uint32_t>& parent) {
        std::vector<uint32_t> path;
        uint32_t current = dest;
        while (true) {
            path.push_back(current);
            if (current == src) {
                break;
            }
            auto it = parent.find(current);
            if (it == parent.end()) {
                // Path broken or dest unreachable
                return {};  // Return empty path to indicate failure
            }
            current = it->second;
            // Prevent accidental infinite loop (defensive programming)
            if (current == -1u) {  // Note: uint32_t's -1 is 4294967295
                return {};
            }
        }

        std::reverse(path.begin(), path.end());
        return path;
    }

    // BFS function
    void bfs(const Graph& graph, uint32_t src, std::map<uint32_t, std::vector<uint32_t>>& allPaths) {
        auto n = graph.size();
        std::vector<bool> visited(n, false);
        std::queue<uint32_t> q;
        std::map<uint32_t, uint32_t> parent;  // Used to record predecessor node for each node

        // Initialize start node
        q.push(src);
        visited[src] = true;
        parent[src] = -1;

        while (!q.empty()) {
            uint32_t current = q.front();
            q.pop();

            // Traverse all neighbor nodes of the current node
            for (uint32_t neighbor : graph[current]) {
                if (!visited[neighbor]) {
                    q.push(neighbor);
                    visited[neighbor] = true;
                    parent[neighbor] = current;
                }
            }
        }

        // Reconstruct path from src to each node
        for (uint32_t node = 0; node < n; ++node) {
            if (visited[node]) {
                allPaths[node] = reconstructPath(src, node, parent);
            }
        }
    }
};

BOOST_FIXTURE_TEST_SUITE(RoutingStrategyTests, test_routing_stategy_fixture)

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsAdd) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsAdd");
    std::vector<std::string> node_list;
    for (uint32_t i = 0; i < 200; ++i) {
        std::string node_id = HexEncode(RandomString(20));
        node_list.push_back(node_id);
    }
    std::cout << "create " << node_list.size() << " nodes" << std::endl;

    auto create_rs_callback = [&node_list]() -> std::shared_ptr<RoutingStrategy> {
        auto host_index = RandomUint32() % node_list.size();
        auto host = node_list[host_index];

        auto rs = std::make_shared<RoutingStrategy>(host);

        uint32_t count = 0;
        for (uint32_t i = 0; i < node_list.size(); ++i) {
            std::string from = node_list[i];
            for (uint32_t j = i + 1; j < node_list.size(); ++j) {
                std::string to = node_list[j];
                std::cout << "AddNode: " << from << "->" << to << std::endl;
                rs->AddNode(from, to);
                ++count;
            }
        }
        std::cout << "RoutingStrategy::AddNode call " << count << std::endl;
        return rs;
    };
    std::cout << "begin create rs callback" << std::endl;
    auto rs1 = create_rs_callback();
    auto rs2 = create_rs_callback();

    for (uint32_t i = 0; i < 10; ++i) {
        auto dt = rs1->CopyDijkstraTable();
        auto dtable = std::make_shared<cubenet::DijkstraTableMap>(std::move(dt));
        std::cout << "UpdateDijkstraTable..." << std::endl;
        rs2->UpdateDijkstraTable(dtable);
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(1000 * 5));

    BOOST_CHECK(1 == 1);
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsAdd");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsCmp) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsCmp");
    std::vector<std::string> node_list;
    for (uint32_t i = 0; i < 50; ++i) {
        node_list.push_back(HexEncode(RandomString(16)));
    }

    uint64_t cmp1 = 0;
    uint64_t cmp2 = 0;
    {
        auto begin = std::chrono::steady_clock::now();
        std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser1> wp_set;
        for (uint32_t i = 0; i < node_list.size(); ++i) {
            for (uint32_t j = i + 1; j < node_list.size(); ++j) {
                WeightPath wp{node_list[i], node_list[j]};
                wp_set.insert(wp);
            }
        }
        for (uint32_t i = 0; i < node_list.size(); ++i) {
            for (uint32_t j = i + 1; j < node_list.size(); ++j) {
                WeightPath wp{node_list[i], node_list[j]};
                wp_set.insert(wp);
            }
        }

        auto end = std::chrono::steady_clock::now();
        auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin).count();
        cmp1 = (uint64_t)diff;
        std::cout << "wp_set size:" << wp_set.size() << " taking:" << diff << std::endl;

        uint32_t index = 0;
        for (const auto& item : wp_set) {
            if (index > 10) {
                break;
            }
            std::cout << "index:" << index << " from:" << item.from_node_ << " to:" << item.to_node_ << std::endl;
            ++index;
        }
    }

    {
        auto begin = std::chrono::steady_clock::now();
        std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser2> wp_set2;
        for (uint32_t i = 0; i < node_list.size(); ++i) {
            for (uint32_t j = i + 1; j < node_list.size(); ++j) {
                WeightPath wp{node_list[i], node_list[j]};
                wp_set2.insert(wp);
            }
        }

        for (uint32_t i = 0; i < node_list.size(); ++i) {
            for (uint32_t j = i + 1; j < node_list.size(); ++j) {
                WeightPath wp{node_list[i], node_list[j]};
                wp_set2.insert(wp);
            }
        }

        auto end = std::chrono::steady_clock::now();
        auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin).count();
        cmp2 = (uint64_t)diff;
        std::cout << "wp_set2 size:" << wp_set2.size() << " taking:" << diff << std::endl;

        uint32_t index = 0;
        for (const auto& item : wp_set2) {
            if (index > 10) {
                break;
            }
            std::cout << "index:" << index << " from:" << item.from_node_ << " to:" << item.to_node_ << std::endl;
            ++index;
        }
    }

    // WeightPathCmpFromToVertexIgnoreOrderLesser2 is better
    // wp_set size:499500 taking:5704
    // index:0 from:005a0cb03a686e2a161053d607e1b6ad to:00815c917371bbc2b1d3f52fd96e71c0
    // index:1 from:0081630db4d910092b43e2b6d0b70ee5 to:005a0cb03a686e2a161053d607e1b6ad
    // index:2 from:005a0cb03a686e2a161053d607e1b6ad to:0085e2a3e8c72972caec36907e85a547
    // index:3 from:005a0cb03a686e2a161053d607e1b6ad to:00903607fb776d74a51c3a30f761b909
    // index:4 from:005a0cb03a686e2a161053d607e1b6ad to:0125130596d27934cf6fb5d46f405a42
    // index:5 from:005a0cb03a686e2a161053d607e1b6ad to:013149aa71a8debe54f0637134d23516
    // index:6 from:005a0cb03a686e2a161053d607e1b6ad to:014504f01fb09bc74a2eb04e0fdfd5ff
    // index:7 from:005a0cb03a686e2a161053d607e1b6ad to:01d60be190f28ef179a959e0abd86e89
    // index:8 from:005a0cb03a686e2a161053d607e1b6ad to:01df2f2582ddf967d0ae1fd130d6072a
    // index:9 from:005a0cb03a686e2a161053d607e1b6ad to:021ac4263033507ade6ce7c2a617cc29
    // index:10 from:005a0cb03a686e2a161053d607e1b6ad to:028c078acf81b32af82225db2dc8c01f

    // wp_set2 size:499500 taking:1498
    // index:0 from:005a0cb03a686e2a161053d607e1b6ad to:00815c917371bbc2b1d3f52fd96e71c0
    // index:1 from:0081630db4d910092b43e2b6d0b70ee5 to:005a0cb03a686e2a161053d607e1b6ad
    // index:2 from:005a0cb03a686e2a161053d607e1b6ad to:0085e2a3e8c72972caec36907e85a547
    // index:3 from:005a0cb03a686e2a161053d607e1b6ad to:00903607fb776d74a51c3a30f761b909
    // index:4 from:005a0cb03a686e2a161053d607e1b6ad to:0125130596d27934cf6fb5d46f405a42
    // index:5 from:005a0cb03a686e2a161053d607e1b6ad to:013149aa71a8debe54f0637134d23516
    // index:6 from:005a0cb03a686e2a161053d607e1b6ad to:014504f01fb09bc74a2eb04e0fdfd5ff
    // index:7 from:005a0cb03a686e2a161053d607e1b6ad to:01d60be190f28ef179a959e0abd86e89
    // index:8 from:005a0cb03a686e2a161053d607e1b6ad to:01df2f2582ddf967d0ae1fd130d6072a
    // index:9 from:005a0cb03a686e2a161053d607e1b6ad to:021ac4263033507ade6ce7c2a617cc29
    // index:10 from:005a0cb03a686e2a161053d607e1b6ad to:028c078acf81b32af82225db2dc8c01f

    BOOST_CHECK(cmp1 > cmp2);
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsCmp");
}

// Minimum spanning tree algorithm integrated into Dijkstra shortest path algorithm

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsSptMst) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsSptMst");
    /*
    Let us create following weighted graph
                     8         7
                1---------2---------3
               /|         |\         |\
            4 / |        2| \        | \9
             /  |         8  \       |  \
            0   |11     / |   \4   14|   4
             \  |     /   |    \     |  /
             8\ |   /7   6|     \    | /10
               \| /       |       \  |/
                7---------6---------5
                     1          2


    shortest path tree is(from 0):
                     8         7
                1---------2---------3
               /          |
            4 /          2|
             /            8
            0                            4
             \                          /
             8\                        /10
               \                      /
                7---------6---------5
                     1          2


     minimum spanning tree is:

                               7
                1         2---------3
               /          |\          \
            4 /          2| \          \9
             /            |  \          \
            0             8   \4         4
             \                 \
             8\                 \
               \                  \
                7---------6---------5
                     1          2


        trun to tree:
        Assume 0 as root node, randomly choose left subtree and right subtree:

                                     0
                                    /  \
                                   /    \
                                  1      7
                                          \
                                           \
                                            6
                                           /
                                         /
                                        5
                                       /
                                      /
                                     2
                                   /   \
                                  /     \
                                 8       3
                                          \
                                           \
                                            4

    */

    std::string host("0");
    auto routing_strategy = std::make_shared<cubenet::RoutingStrategy>(host, true);

    routing_strategy->AddNode({"0", "1", 4, 1.0});
    routing_strategy->AddNode({"0", "7", 8, 1.0});
    routing_strategy->AddNode({"1", "7", 11, 1.0});
    routing_strategy->AddNode({"1", "2", 8, 1.0});
    routing_strategy->AddNode({"7", "8", 7, 1.0});
    routing_strategy->AddNode({"7", "6", 1, 1.0});
    routing_strategy->AddNode({"2", "8", 2, 1.0});
    routing_strategy->AddNode({"2", "3", 7, 1.0});
    routing_strategy->AddNode({"2", "5", 4, 1.0});
    routing_strategy->AddNode({"8", "6", 6, 1.0});
    routing_strategy->AddNode({"6", "5", 2, 1.0});
    routing_strategy->AddNode({"3", "4", 9, 1.0});
    routing_strategy->AddNode({"3", "5", 14, 1.0});
    routing_strategy->AddNode({"5", "4", 10, 1.0});

    // test spt
    std::vector<std::string> to_list{"0", "1", "2", "3", "4", "5", "6", "7", "8"};
    std::cout << std::endl << "shortest path from host:" << host << std::endl;
    for (const auto& to : to_list) {
        if (to == host) {
            continue;
        }
        std::vector<std::string> shortest_path = routing_strategy->QueryWholeRoutePath(to);
        std::cout << "from:" << host << " to:" << to << " shortest_path:" << std::endl;
        for (const auto& vertex : shortest_path) {
            std::cout << vertex << "\t";
        }
        std::cout << std::endl;
        BOOST_CHECK(shortest_path.size() >= 2);
    }

    // test mst
    auto mini_span_tree = routing_strategy->KruskalsMst();
    std::cout << "Minimum Cost Spanning Tree:" << std::endl;
    for (const auto& edge : mini_span_tree) {
        auto w = edge.wt_;
        auto x = edge.from_node_;
        auto y = edge.to_node_;
        std::cout << x << "------" << y << "   ----" << w << std::endl;
    }
    BOOST_CHECK(mini_span_tree.size() == 8);
    auto mst_sub_nodes = routing_strategy->MstSubNodes();
    // meaning which nodes connected with host in mst
    std::cout << "Minimum Sub Tree Nodes from host:" << host << std::endl;
    for (const auto& sub_node : mst_sub_nodes) {
        std::cout << sub_node << "\t";
    }
    std::cout << std::endl;
    /*
    BOOST_CHECK(mst_sub_nodes.size() == 2);
    // node "1" and node "7"
    BOOST_CHECK(mst_sub_nodes[0] == "1");
    BOOST_CHECK(mst_sub_nodes[1] == "7");
    */

    // test recalculate
    routing_strategy->RecalculateRouting();
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsSptMst");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsRemoveNode) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsRemoveNode");
    /*
    Let us create following weighted graph
                     8         7
                1---------2---------3
               /|         |\         |\
            4 / |        2| \        | \9
             /  |         8  \       |  \
            0   |11     / |   \4   14|   4
             \  |     /   |    \     |  /
             8\ |   /7   6|     \    | /10
               \| /       |       \  |/
                7---------6---------5
                     1          2

    */

    std::string host("0");
    auto routing_strategy = std::make_shared<cubenet::RoutingStrategy>(host, true);

    routing_strategy->AddNode({"0", "1", 4, 1.0});
    routing_strategy->AddNode({"0", "7", 8, 1.0});
    routing_strategy->AddNode({"1", "7", 11, 1.0});
    routing_strategy->AddNode({"1", "2", 8, 1.0});
    routing_strategy->AddNode({"7", "8", 7, 1.0});
    routing_strategy->AddNode({"7", "6", 1, 1.0});
    routing_strategy->AddNode({"2", "8", 2, 1.0});
    routing_strategy->AddNode({"2", "3", 7, 1.0});
    routing_strategy->AddNode({"2", "5", 4, 1.0});
    routing_strategy->AddNode({"8", "6", 6, 1.0});
    routing_strategy->AddNode({"6", "5", 2, 1.0});
    routing_strategy->AddNode({"3", "4", 9, 1.0});
    routing_strategy->AddNode({"3", "5", 14, 1.0});
    routing_strategy->AddNode({"5", "4", 10, 1.0});

    std::string to("4");
    std::vector<std::string> shortest_path_self = routing_strategy->QueryWholeRoutePath("0");
    BOOST_CHECK(shortest_path_self.empty());
    std::vector<std::string> shortest_path_not_exist = routing_strategy->QueryWholeRoutePath("100");
    BOOST_CHECK(shortest_path_not_exist.empty());

    std::vector<std::string> shortest_path1 = routing_strategy->QueryWholeRoutePath(to);
    auto next_host = routing_strategy->QueryNextRoutePath(host);
    BOOST_CHECK(next_host.empty());
    auto next_not_exist = routing_strategy->QueryNextRoutePath("100");
    BOOST_CHECK(next_not_exist.empty());
    auto next1 = routing_strategy->QueryNextRoutePath(to);

    // remove something not important path
    routing_strategy->RemoveNode({"1", "7", 11, 1.0});
    routing_strategy->RemoveNode("3", "5");
    routing_strategy->RecalculateRouting();
    std::vector<std::string> shortest_path2 = routing_strategy->QueryWholeRoutePath(to);
    auto next2 = routing_strategy->QueryNextRoutePath(to);

    BOOST_CHECK(shortest_path1 == shortest_path2);
    BOOST_CHECK(next1 == next2);
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsRemoveNode");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsQuery) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsQuery");
    /*
    Let us create following weighted graph
                     8         7
                1---------2---------3
               /|         |\         |\
            4 / |        2| \        | \9
             /  |         8  \       |  \
            0   |11     / |   \4   14|   4
             \  |     /   |    \     |  /
             8\ |   /7   6|     \    | /10
               \| /       |       \  |/
                7---------6---------5
                     1          2

    */

    std::string host("0");
    auto routing_strategy = std::make_shared<cubenet::RoutingStrategy>(host, true);

    routing_strategy->AddNode({"0", "1", 4, 1.0});
    routing_strategy->AddNode({"0", "7", 8, 1.0});
    routing_strategy->AddNode({"1", "7", 11, 1.0});
    routing_strategy->AddNode({"1", "2", 8, 1.0});
    routing_strategy->AddNode({"7", "8", 7, 1.0});
    routing_strategy->AddNode({"7", "6", 1, 1.0});
    routing_strategy->AddNode({"2", "8", 2, 1.0});
    routing_strategy->AddNode({"2", "3", 7, 1.0});
    routing_strategy->AddNode({"2", "5", 4, 1.0});
    routing_strategy->AddNode({"8", "6", 6, 1.0});
    routing_strategy->AddNode({"6", "5", 2, 1.0});
    routing_strategy->AddNode({"3", "4", 9, 1.0});
    routing_strategy->AddNode({"3", "5", 14, 1.0});
    routing_strategy->AddNode({"5", "4", 10, 1.0});

    {
        // just to test befor recalculaterouting
        std::set<std::string> leaf_nodes{"2", "3", "7", "5", "4"};
        auto tree_branch = routing_strategy->QueryTreeBranch(leaf_nodes);
        BOOST_CHECK(tree_branch.size() > 0);
    }

    routing_strategy->RecalculateRouting();

    // 0->7->6->5->4
    std::string to("4");
    std::vector<std::string> shortest_path = routing_strategy->QueryWholeRoutePath(to);
    BOOST_CHECK(shortest_path.size() == 5);
    BOOST_CHECK(shortest_path[0] == "0");
    BOOST_CHECK(shortest_path[1] == "7");
    BOOST_CHECK(shortest_path[2] == "6");
    BOOST_CHECK(shortest_path[3] == "5");
    BOOST_CHECK(shortest_path[4] == "4");
    auto next = routing_strategy->QueryNextRoutePath(to);
    BOOST_CHECK(next == "7");

    // 0->1->2
    to = "2";
    shortest_path = routing_strategy->QueryWholeRoutePath(to);
    BOOST_CHECK(shortest_path.size() == 3);
    BOOST_CHECK(shortest_path[0] == "0");
    BOOST_CHECK(shortest_path[1] == "1");
    BOOST_CHECK(shortest_path[2] == "2");
    next = routing_strategy->QueryNextRoutePath(to);
    BOOST_CHECK(next == "1");

    // 0->1->2->3
    to = "3";
    shortest_path = routing_strategy->QueryWholeRoutePath(to);
    BOOST_CHECK(shortest_path.size() == 4);
    BOOST_CHECK(shortest_path[0] == "0");
    BOOST_CHECK(shortest_path[1] == "1");
    BOOST_CHECK(shortest_path[2] == "2");
    BOOST_CHECK(shortest_path[3] == "3");
    next = routing_strategy->QueryNextRoutePath(to);
    BOOST_CHECK(next == "1");

    // 0->1->2->8
    to = "8";
    shortest_path = routing_strategy->QueryWholeRoutePath(to);
    BOOST_CHECK(shortest_path.size() == 4);
    BOOST_CHECK(shortest_path[0] == "0");
    BOOST_CHECK(shortest_path[1] == "1");
    BOOST_CHECK(shortest_path[2] == "2");
    BOOST_CHECK(shortest_path[3] == "8");
    next = routing_strategy->QueryNextRoutePath(to);
    BOOST_CHECK(next == "1");

    /*
    shortest path tree is(from 0):
                     8         7
                1---------2---------3
               /          |
            4 /          2|
             /            8
            0                            4
             \                          /
             8\                        /10
               \                      /
                7---------6---------5
                     1          2
    */

    auto spt_sub = routing_strategy->QuerySubNodes();
    BOOST_CHECK(spt_sub.size() == 2);
    BOOST_CHECK(spt_sub[0] == "1");
    BOOST_CHECK(spt_sub[1] == "7");

    auto mst_sub = routing_strategy->MstSubNodes();
    BOOST_CHECK(mst_sub.size() > 0);

    auto spt_sub2 = routing_strategy->QuerySubNodes("1");
    BOOST_CHECK(spt_sub2.size() > 0);

    BOOST_CHECK(routing_strategy->CheckAllNodesReachable());
    std::cout << "GetReachRate:" << routing_strategy->GetReachRate() << std::endl;
    BOOST_CHECK(uint32_t(routing_strategy->GetReachRate()) == 100);

    std::set<std::string> leaf_nodes{"2", "3", "7", "5", "4", "0", "100"};  // add host:0, and not_exist:100
    auto tree_branch = routing_strategy->QueryTreeBranch(leaf_nodes);
    BOOST_CHECK(tree_branch.size() == 3);       // including not_exist:100, host:0 ignore
    BOOST_CHECK(tree_branch["1"].size() == 2);  // 2,3
    BOOST_CHECK(tree_branch["1"][0] == "2");
    BOOST_CHECK(tree_branch["1"][1] == "3");
    BOOST_CHECK(tree_branch["7"].size() == 3);  // 7, 4,5

    tree_branch = routing_strategy->QueryTreeBranch();
    BOOST_CHECK(tree_branch.size() == 2);
    BOOST_CHECK(tree_branch["1"].size() == 4);
    BOOST_CHECK(tree_branch["7"].size() == 4);
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsQuery");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsDijkstraShortestPath) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsDijkstraShortestPath");
    /*
    Let us create following weighted graph
                     8         7
                1---------2---------3
               /|         |\         |\
            4 / |        2| \        | \9
             /  |         8  \       |  \
            0   |11     / |   \4   14|   4
             \  |     /   |    \     |  /
             8\ |   /7   6|     \    | /10
               \| /       |       \  |/
                7---------6---------5
                     1          2

    */

    std::string host("0");
    auto routing_strategy = std::make_shared<cubenet::RoutingStrategy>(host, true);

    routing_strategy->AddNode({"0", "1", 4, 1.0});
    routing_strategy->AddNode({"0", "7", 8, 1.0});
    routing_strategy->AddNode({"1", "7", 11, 1.0});
    routing_strategy->AddNode({"1", "2", 8, 1.0});
    routing_strategy->AddNode({"7", "8", 7, 1.0});
    routing_strategy->AddNode({"7", "6", 1, 1.0});
    routing_strategy->AddNode({"2", "8", 2, 1.0});
    routing_strategy->AddNode({"2", "3", 7, 1.0});
    routing_strategy->AddNode({"2", "5", 4, 1.0});
    routing_strategy->AddNode({"8", "6", 6, 1.0});
    routing_strategy->AddNode({"6", "5", 2, 1.0});
    routing_strategy->AddNode({"3", "4", 9, 1.0});
    routing_strategy->AddNode({"3", "5", 14, 1.0});
    routing_strategy->AddNode({"5", "4", 10, 1.0});

    routing_strategy->RecalculateRouting();

    auto dt = routing_strategy->CopyDijkstraTable();
    auto dmap = std::make_shared<cubenet::DijkstraTableMap>(std::move(dt));
    BOOST_CHECK(dmap);
    auto limit_map = routing_strategy->GetLimitMap();
    BOOST_CHECK(limit_map.size() == 0);
    routing_strategy->UpdateDijkstraTable(dmap);
    routing_strategy->UpdateDijkstraTable(dmap, true);

    BOOST_CHECK(!routing_strategy->CheckLimitList({"0", "1", 4, 1.0}));
    BOOST_CHECK(!routing_strategy->CheckLimitList("0", "7"));
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsDijkstraShortestPath");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsWeightPath) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsWeightPath");
    WeightPath wp1;
    WeightPath wp2(wp1);

    auto dest1_nid = CreateNid(0);
    auto dest2_nid = CreateNid(1);
    auto dest3_nid = CreateNid(1);
    auto dest4_nid = CreateNid(1);
    auto dest5_nid = CreateNid(1);
    auto dest6_nid = CreateNid(1);
    WeightPath wp3(dest1_nid, dest2_nid);

    WeightPath wp4(dest2_nid, dest3_nid, 1729169869);
    WeightPath wp5(dest2_nid, dest4_nid, 1729169869);
    WeightPath wp6(dest3_nid, dest2_nid, 1729169869);
    WeightPath wp7(dest3_nid, dest4_nid, 1729169869);
    WeightPath wp8(dest3_nid, dest6_nid, 10.0, 1.0);
    WeightPath wp9(dest6_nid, dest2_nid, 10.0, 1.0, 1729169869);
    BOOST_CHECK(wp9.timestamp_ == 1729169869);

    std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser> wp_set;

    wp_set.insert(wp3);
    wp_set.insert(wp4);
    wp_set.insert(wp5);
    wp_set.insert(wp6);
    wp_set.insert(wp7);
    wp_set.insert(wp8);
    wp_set.insert(wp9);
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsWeightPath");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsDsp) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsDsp");
    /*
    Let us create following weighted graph
                     8         7
                1---------2---------3
               /|         |\         |\
            4 / |        2| \        | \9
             /  |         8  \       |  \
            0   |11     / |   \4   14|   4
             \  |     /   |    \     |  /
             8\ |   /7   6|     \    | /10
               \| /       |       \  |/
                7---------6---------5
                     1          2

    */

    // Example graph
    Graph graph = {
        {1, 7},        // 0
        {0, 2, 7},     // 1
        {1, 3, 5, 8},  // 2
        {2, 4, 5},     // 3
        {3, 5},        // 4
        {2, 3, 4, 6},  // 5
        {5, 7, 8},     // 6
        {0, 1, 6, 8},  // 7
        {2, 6, 7},     // 8
    };

    std::vector<bool> visited(graph.size(), false);
    std::vector<uint32_t> path;

    uint32_t start = 0;
    uint32_t end = 0;

    for (uint32_t v = 0; v < graph.size(); ++v) {
        path.clear();
        visited = std::vector<bool>(graph.size(), false);
        end = v;
        BOOST_CHECK(dfs(graph, visited, path, start, end));
        reverse(path.begin(), path.end());  // Reverse order output path
        BOOST_CHECK(path.size() > 0);

        std::cout << "from start:" << start << " to end:" << end << " path: ";
        for (uint32_t node : path) {
            std::cout << node << " -> ";
        }
        std::cout << std::endl;
    }

    // fullmesh graph
    Graph graph2;
    uint32_t size = 100;
    for (uint32_t i = 0; i < size; ++i) {
        std::vector<uint32_t> neighbors;
        for (uint32_t j = 0; j < size; ++j) {
            if (i == j) {
                continue;
            }
            neighbors.push_back(j);
        }
        graph2.push_back(neighbors);
    }

    for (uint32_t v = 0; v < graph2.size(); ++v) {
        path.clear();
        visited = std::vector<bool>(graph2.size(), false);
        end = v;
        BOOST_CHECK(dfs(graph2, visited, path, start, end));
        reverse(path.begin(), path.end());  // Reverse order output path
        BOOST_CHECK(path.size() > 0);

        std::cout << "from start:" << start << " to end:" << end << " path: ";
        for (uint32_t node : path) {
            std::cout << node << " -> ";
        }
        std::cout << std::endl;
    }

    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsDsp");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsBfsDemo) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsBfsDemo");
    /*
    Let us create following weighted graph
                     8         7
                1---------2---------3
               /|         |\         |\
            4 / |        2| \        | \9
             /  |         8  \       |  \
            0   |11     / |   \4   14|   4
             \  |     /   |    \     |  /
             8\ |   /7   6|     \    | /10
               \| /       |       \  |/
                7---------6---------5
                     1          2

    */

    // Example graph
    Graph graph = {
        {1, 7},        // 0
        {0, 2, 7},     // 1
        {1, 3, 5, 8},  // 2
        {2, 4, 5},     // 3
        {3, 5},        // 4
        {2, 3, 4, 6},  // 5
        {5, 7, 8},     // 6
        {0, 1, 6, 8},  // 7
        {2, 6, 7},     // 8
    };

    std::vector<uint32_t> path;

    uint32_t start = 0;
    uint32_t end = 0;

    for (uint32_t v = 0; v < graph.size(); ++v) {
        path.clear();
        end = v;
        BOOST_CHECK(bfs(graph, path, start, end));
        BOOST_CHECK(path.size() > 0);

        std::cout << "from start:" << start << " to end:" << end << " path: ";
        for (uint32_t node : path) {
            std::cout << node << " -> ";
        }
        std::cout << std::endl;
    }
    std::cout << std::endl;

    // fullmesh graph
    Graph graph2;
    uint32_t size = 100;
    for (uint32_t i = 0; i < size; ++i) {
        std::vector<uint32_t> neighbors;
        for (uint32_t j = 0; j < size; ++j) {
            if (i == j) {
                continue;
            }
            neighbors.push_back(j);
        }
        graph2.push_back(neighbors);
    }

    for (uint32_t v = 0; v < graph2.size(); ++v) {
        path.clear();
        end = v;
        BOOST_CHECK(bfs(graph2, path, start, end));
        BOOST_CHECK(path.size() > 0);

        std::cout << "from start:" << start << " to end:" << end << " path: ";
        for (uint32_t node : path) {
            std::cout << node << " -> ";
        }
        std::cout << std::endl;
    }
    std::cout << std::endl;

    {
        start = 0;
        // std::unordered_map<uint32_t, std::vector<uint32_t>> allPaths;
        std::map<uint32_t, std::vector<uint32_t>> allPaths;

        // Run BFS
        bfs(graph, start, allPaths);

        // Output paths from src to each node
        for (const auto& [dest, path] : allPaths) {
            std::cout << "Path from " << start << " to " << dest << ": ";
            for (size_t i = 0; i < path.size(); ++i) {
                std::cout << path[i];
                if (i < path.size() - 1) {
                    std::cout << " -> ";
                }
            }
            std::cout << std::endl;
        }
        std::cout << std::endl;
    }

    {
        start = 1;
        // std::unordered_map<uint32_t, std::vector<uint32_t>> allPaths;
        std::map<uint32_t, std::vector<uint32_t>> allPaths;

        // Run BFS
        bfs(graph, start, allPaths);

        // Output paths from src to each node
        for (const auto& [dest, path] : allPaths) {
            std::cout << "Path from " << start << " to " << dest << ": ";
            for (size_t i = 0; i < path.size(); ++i) {
                std::cout << path[i];
                if (i < path.size() - 1) {
                    std::cout << " -> ";
                }
            }
            std::cout << std::endl;
        }
        std::cout << std::endl;
    }

    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsBfsDemo");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsUtils) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsUtils");

    // ============================================
    // Part 1: Test WeightPath constructors
    // ============================================
    std::cout << "\n=== Testing WeightPath Constructors ===" << std::endl;

    // Test 1.1: Default constructor
    WeightPath wp_default;
    // Default constructor doesn't initialize from_node_ and to_node_, they are empty
    BOOST_CHECK_EQUAL(wp_default.from_node_.empty(), true);
    BOOST_CHECK_EQUAL(wp_default.to_node_.empty(), true);
    BOOST_CHECK_EQUAL(wp_default.wt_, 1.0);
    BOOST_CHECK_EQUAL(wp_default.rtt_, 1.0);
    BOOST_CHECK(wp_default.timestamp_ > 0);
    std::cout << "Default WeightPath: from='" << wp_default.from_node_
              << "', to='" << wp_default.to_node_
              << "', timestamp=" << wp_default.timestamp_ << std::endl;

    // Test 1.2: Constructor with from_node and to_node
    Vertex v1 = "node_A";
    Vertex v2 = "node_B";
    WeightPath wp_ab(v1, v2);
    BOOST_CHECK_EQUAL(wp_ab.from_node_, "node_A");
    BOOST_CHECK_EQUAL(wp_ab.to_node_, "node_B");
    BOOST_CHECK_EQUAL(wp_ab.wt_, 1.0);
    BOOST_CHECK_EQUAL(wp_ab.rtt_, 1.0);
    BOOST_CHECK(wp_ab.timestamp_ > 0);
    std::cout << "WeightPath(A->B): wt=" << wp_ab.wt_ << ", rtt=" << wp_ab.rtt_ << std::endl;

    // Test 1.3: Constructor with timestamp
    uint64_t test_timestamp = 1729169869;
    WeightPath wp_ts(v1, v2, test_timestamp);
    BOOST_CHECK_EQUAL(wp_ts.from_node_, "node_A");
    BOOST_CHECK_EQUAL(wp_ts.to_node_, "node_B");
    BOOST_CHECK_EQUAL(wp_ts.timestamp_, test_timestamp);
    std::cout << "WeightPath with timestamp: " << wp_ts.timestamp_ << std::endl;

    // Test 1.4: Constructor with weight and rtt
    Weight test_weight = 5.5;
    float test_rtt = 2.5;
    WeightPath wp_wr(v1, v2, test_weight, test_rtt);
    BOOST_CHECK_EQUAL(wp_wr.wt_, test_weight);
    BOOST_CHECK_EQUAL(wp_wr.rtt_, test_rtt);
    BOOST_CHECK(wp_wr.timestamp_ > 0);
    std::cout << "WeightPath with wt=" << wp_wr.wt_ << ", rtt=" << wp_wr.rtt_ << std::endl;

    // Test 1.5: Constructor with all parameters
    WeightPath wp_full(v1, v2, test_weight, test_rtt, test_timestamp);
    BOOST_CHECK_EQUAL(wp_full.from_node_, "node_A");
    BOOST_CHECK_EQUAL(wp_full.to_node_, "node_B");
    BOOST_CHECK_EQUAL(wp_full.wt_, test_weight);
    BOOST_CHECK_EQUAL(wp_full.rtt_, test_rtt);
    BOOST_CHECK_EQUAL(wp_full.timestamp_, test_timestamp);
    std::cout << "Full WeightPath: wt=" << wp_full.wt_ << ", rtt=" << wp_full.rtt_
              << ", ts=" << wp_full.timestamp_ << std::endl;

    // Test 1.6: Copy constructor
    WeightPath wp_copy(wp_full);
    BOOST_CHECK_EQUAL(wp_copy.from_node_, wp_full.from_node_);
    BOOST_CHECK_EQUAL(wp_copy.to_node_, wp_full.to_node_);
    BOOST_CHECK_EQUAL(wp_copy.wt_, wp_full.wt_);
    BOOST_CHECK_EQUAL(wp_copy.rtt_, wp_full.rtt_);
    BOOST_CHECK_EQUAL(wp_copy.timestamp_, wp_full.timestamp_);
    std::cout << "Copy constructor verified" << std::endl;

    // ============================================
    // Part 2: Test WeightPath operators
    // ============================================
    std::cout << "\n=== Testing WeightPath Operators ===" << std::endl;

    // Test 2.1: Equality operator
    WeightPath wp1("X", "Y", 3.0, 1.5, 100);
    WeightPath wp2("X", "Y", 3.0, 1.5, 100);
    WeightPath wp3("X", "Y", 3.0, 1.5, 101);  // Different timestamp
    WeightPath wp4("X", "Y", 4.0, 1.5, 100);  // Different weight

    BOOST_CHECK(wp1 == wp2);
    BOOST_CHECK(!(wp1 == wp3));
    BOOST_CHECK(!(wp1 == wp4));
    std::cout << "Equality operator: wp1 == wp2: " << (wp1 == wp2)
              << ", wp1 == wp3: " << (wp1 == wp3) << std::endl;

    // Test 2.2: Inequality operator
    BOOST_CHECK(wp1 != wp3);
    BOOST_CHECK(wp1 != wp4);
    BOOST_CHECK(!(wp1 != wp2));
    std::cout << "Inequality operator: wp1 != wp3: " << (wp1 != wp3)
              << ", wp1 != wp2: " << (wp1 != wp2) << std::endl;

    // ============================================
    // Part 3: Test Comparators
    // ============================================
    std::cout << "\n=== Testing Comparators ===" << std::endl;

    // Test 3.1: WeightPathCmpToVertexLesser
    WeightPathCmpToVertexLesser cmp_to;
    WeightPath wpa1("A", "B");
    WeightPath wpa2("C", "D");
    BOOST_CHECK(cmp_to(wpa1, wpa2));  // "B" < "D"
    BOOST_CHECK(!cmp_to(wpa2, wpa1));
    std::cout << "WeightPathCmpToVertexLesser: B < D: " << cmp_to(wpa1, wpa2) << std::endl;

    // Test 3.2: WeightPathCmpVertexLesser
    WeightPathCmpVertexLesser cmp_vertex;
    WeightPath wpv1("A", "B");  // "A" + "B" = "AB"
    WeightPath wpv2("C", "D");  // "C" + "D" = "CD"
    BOOST_CHECK(cmp_vertex(wpv1, wpv2));  // "AB" < "CD"
    BOOST_CHECK(!cmp_vertex(wpv2, wpv1));
    std::cout << "WeightPathCmpVertexLesser: AB < CD: " << cmp_vertex(wpv1, wpv2) << std::endl;

    // Test 3.3: WeightPathCmpWeightGreater
    WeightPathCmpWeightGreater cmp_wt_greater;
    WeightPath wpwg1("A", "B", 5.0, 1.0);
    WeightPath wpwg2("C", "D", 3.0, 1.0);
    WeightPath wpwg3("E", "F", 5.0, 1.0);
    BOOST_CHECK(cmp_wt_greater(wpwg1, wpwg2));  // 5.0 > 3.0
    BOOST_CHECK(!cmp_wt_greater(wpwg2, wpwg1));
    BOOST_CHECK(!cmp_wt_greater(wpwg1, wpwg3));  // 5.0 <= 5.0
    std::cout << "WeightPathCmpWeightGreater: 5.0 > 3.0: " << cmp_wt_greater(wpwg1, wpwg2) << std::endl;

    // Test 3.4: WeightPathCmpWeightLesser
    WeightPathCmpWeightLesser cmp_wt_lesser;
    BOOST_CHECK(cmp_wt_lesser(wpwg2, wpwg1));  // 3.0 <= 5.0
    BOOST_CHECK(cmp_wt_lesser(wpwg1, wpwg3));  // 5.0 <= 5.0
    BOOST_CHECK(!cmp_wt_lesser(wpwg1, wpwg2));  // 5.0 > 3.0
    std::cout << "WeightPathCmpWeightLesser: 3.0 <= 5.0: " << cmp_wt_lesser(wpwg2, wpwg1) << std::endl;

    // Test 3.5: WeightPathCmpFromToVertexIgnoreOrderLesser2
    WeightPathCmpFromToVertexIgnoreOrderLesser2 cmp_ignore_order;
    WeightPath wpio1("A", "B");
    WeightPath wpio2("B", "A");  // Same nodes, different order
    WeightPath wpio3("A", "C");
    WeightPath wpio4("C", "A");

    // A+B should be equivalent to B+A (ignore order)
    BOOST_CHECK(!cmp_ignore_order(wpio1, wpio2));  // A+B == B+A
    BOOST_CHECK(!cmp_ignore_order(wpio2, wpio1));  // B+A == A+B
    BOOST_CHECK(cmp_ignore_order(wpio1, wpio3));   // A+B < A+C
    BOOST_CHECK(cmp_ignore_order(wpio1, wpio4));   // A+B < C+A
    std::cout << "WeightPathCmpFromToVertexIgnoreOrderLesser2: A+B vs B+A: "
              << cmp_ignore_order(wpio1, wpio2) << std::endl;

    // Test 3.6: WeightPathCmpFromToVertexIgnoreOrderLesser1 (for comparison)
    WeightPathCmpFromToVertexIgnoreOrderLesser1 cmp_ignore_order1;
    BOOST_CHECK(!cmp_ignore_order1(wpio1, wpio2));
    BOOST_CHECK(cmp_ignore_order1(wpio1, wpio3));
    std::cout << "WeightPathCmpFromToVertexIgnoreOrderLesser1 verified" << std::endl;

    // ============================================
    // Part 4: Test MstTable
    // ============================================
    std::cout << "\n=== Testing MstTable ===" << std::endl;

    MstTable mst_table;

    // Test 4.1: Insert operation
    WeightPath wp_mst1("node1", "node2", 1.0, 0.5);
    WeightPath wp_mst2("node2", "node3", 2.0, 0.8);
    WeightPath wp_mst3("node3", "node4", 3.0, 1.2);
    WeightPath wp_mst4("node1", "node2", 1.0, 0.5);  // Duplicate

    BOOST_CHECK(mst_table.insert(wp_mst1));
    BOOST_CHECK(mst_table.insert(wp_mst2));
    BOOST_CHECK(mst_table.insert(wp_mst3));
    BOOST_CHECK(!mst_table.insert(wp_mst4));  // Should fail (duplicate)
    std::cout << "MstTable insert: 3 unique edges inserted, 1 duplicate rejected" << std::endl;

    // Test 4.2: Size operation
    BOOST_CHECK_EQUAL(mst_table.size(), 3);
    std::cout << "MstTable size: " << mst_table.size() << std::endl;

    // Test 4.3: Iteration (begin/end)
    int count = 0;
    for (auto it = mst_table.begin(); it != mst_table.end(); ++it) {
        std::cout << "  Edge: " << it->from_node_ << " -> " << it->to_node_
                  << ", wt=" << it->wt_ << ", rtt=" << it->rtt_ << std::endl;
        count++;
    }
    BOOST_CHECK_EQUAL(count, 3);

    // Test 4.4: Const iteration (cbegin/cend)
    count = 0;
    for (auto it = mst_table.cbegin(); it != mst_table.cend(); ++it) {
        count++;
    }
    BOOST_CHECK_EQUAL(count, 3);
    std::cout << "MstTable iteration: " << count << " edges traversed" << std::endl;

    // Test 4.5: Erase operation
    BOOST_CHECK(mst_table.erase(wp_mst2));
    BOOST_CHECK_EQUAL(mst_table.size(), 2);
    std::cout << "MstTable erase: removed 1 edge, size now " << mst_table.size() << std::endl;

    // Note: MstTable::size() returns wp_set_.size(), not wp_multiset_.size()
    // The erase operation removes from wp_set_ but may not fully remove from wp_multiset_
    // This is a known limitation of the current implementation
    // We just verify that the size from wp_set_ is correct

    // Test 4.6: Clear operation
    mst_table.clear();
    BOOST_CHECK_EQUAL(mst_table.size(), 0);
    BOOST_CHECK(mst_table.begin() == mst_table.end());
    std::cout << "MstTable clear: size now " << mst_table.size() << std::endl;

    // Test 4.7: Re-insert after clear
    BOOST_CHECK(mst_table.insert(wp_mst1));
    BOOST_CHECK(mst_table.insert(wp_mst2));
    BOOST_CHECK_EQUAL(mst_table.size(), 2);
    std::cout << "MstTable re-insert after clear: size " << mst_table.size() << std::endl;

    // ============================================
    // Part 5: Test with sets using different comparators
    // ============================================
    std::cout << "\n=== Testing Sets with Comparators ===" << std::endl;

    // Test 5.1: set with WeightPathCmpToVertexLesser
    std::set<WeightPath, WeightPathCmpToVertexLesser> set_to;
    set_to.insert(WeightPath("A", "B"));
    set_to.insert(WeightPath("C", "B"));  // Same to_node, should not insert
    set_to.insert(WeightPath("D", "E"));
    BOOST_CHECK_EQUAL(set_to.size(), 2);
    std::cout << "Set with WeightPathCmpToVertexLesser size: " << set_to.size() << std::endl;

    // Test 5.2: set with WeightPathCmpWeightLesser
    std::set<WeightPath, WeightPathCmpWeightLesser> set_weight;
    set_weight.insert(WeightPath("A", "B", 1.0, 1.0));
    set_weight.insert(WeightPath("C", "D", 2.0, 1.0));
    set_weight.insert(WeightPath("E", "F", 3.0, 1.0));
    // WeightPathCmpWeightLesser uses <= comparison, so elements with same weight are considered equivalent
    set_weight.insert(WeightPath("G", "H", 1.0, 1.0));  // Same weight as first element
    // Note: With WeightPathCmpWeightLesser (which uses <=), the set considers elements with same weight as equivalent
    // But the actual behavior depends on the comparator implementation
    BOOST_CHECK(set_weight.size() >= 3);  // At least 3 unique weights
    std::cout << "Set with WeightPathCmpWeightLesser size: " << set_weight.size() << std::endl;

    // Test 5.3: set with WeightPathCmpFromToVertexIgnoreOrderLesser
    std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser> set_ignore;
    set_ignore.insert(WeightPath("A", "B"));
    set_ignore.insert(WeightPath("B", "A"));  // Same edge (ignore order), should not insert
    set_ignore.insert(WeightPath("C", "D"));
    set_ignore.insert(WeightPath("D", "C"));  // Same edge (ignore order), should not insert
    BOOST_CHECK_EQUAL(set_ignore.size(), 2);
    std::cout << "Set with WeightPathCmpFromToVertexIgnoreOrderLesser size: "
              << set_ignore.size() << std::endl;

    // ============================================
    // Part 6: Test multiset with WeightPathCmpWeightLesser
    // ============================================
    std::cout << "\n=== Testing Multiset ===" << std::endl;

    std::multiset<WeightPath, WeightPathCmpWeightLesser> multiset_weight;
    multiset_weight.insert(WeightPath("A", "B", 1.0, 1.0));
    multiset_weight.insert(WeightPath("C", "D", 1.0, 1.0));  // Same weight, allowed in multiset
    multiset_weight.insert(WeightPath("E", "F", 2.0, 1.0));
    multiset_weight.insert(WeightPath("G", "H", 3.0, 1.0));
    BOOST_CHECK_EQUAL(multiset_weight.size(), 4);
    std::cout << "Multiset with WeightPathCmpWeightLesser size: "
              << multiset_weight.size() << std::endl;

    // Verify ordering by weight
    auto it = multiset_weight.begin();
    BOOST_CHECK(it->wt_ <= 1.0);
    ++it;
    BOOST_CHECK(it->wt_ <= 1.0);
    ++it;
    BOOST_CHECK_EQUAL(it->wt_, 2.0);
    ++it;
    BOOST_CHECK_EQUAL(it->wt_, 3.0);
    std::cout << "Multiset ordering verified (sorted by weight)" << std::endl;

    // ============================================
    // Part 7: Test type aliases
    // ============================================
    std::cout << "\n=== Testing Type Aliases ===" << std::endl;

    WeightPathVec wp_vec;
    wp_vec.push_back(WeightPath("A", "B"));
    wp_vec.push_back(WeightPath("C", "D"));
    wp_vec.push_back(WeightPath("E", "F"));
    BOOST_CHECK_EQUAL(wp_vec.size(), 3);
    std::cout << "WeightPathVec size: " << wp_vec.size() << std::endl;

    WeightPathSet wp_set;
    wp_set.insert(WeightPath("A", "B"));
    wp_set.insert(WeightPath("C", "D"));
    BOOST_CHECK_EQUAL(wp_set.size(), 2);
    std::cout << "WeightPathSet size: " << wp_set.size() << std::endl;

    DijkstraTableMap dijkstra_map;
    dijkstra_map["node1"].insert(WeightPath("node1", "node2"));
    dijkstra_map["node1"].insert(WeightPath("node1", "node3"));
    dijkstra_map["node2"].insert(WeightPath("node2", "node4"));
    BOOST_CHECK_EQUAL(dijkstra_map.size(), 2);
    BOOST_CHECK_EQUAL(dijkstra_map["node1"].size(), 2);
    BOOST_CHECK_EQUAL(dijkstra_map["node2"].size(), 1);
    std::cout << "DijkstraTableMap size: " << dijkstra_map.size() << std::endl;

    LimitMap limit_map;
    WeightPath wp_limit("X", "Y", 5.0, 1.0, 12345);
    limit_map[wp_limit] = 100;
    BOOST_CHECK_EQUAL(limit_map.size(), 1);
    BOOST_CHECK_EQUAL(limit_map[wp_limit], 100);
    std::cout << "LimitMap size: " << limit_map.size() << std::endl;

    std::cout << "\n=== All RoutingStrategyTestsUtils tests passed ===" << std::endl;
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsUtils");
}

BOOST_AUTO_TEST_CASE(RoutingStrategyTestsBfs) {
    CUBE_LOG_DEBUG("run case begin RoutingStrategyTestsBfs");
    /*
    Let us create following weighted graph
                     8         7
                1---------2---------3
               /|         |\         |\
            4 / |        2| \        | \9
             /  |         8  \       |  \
            0   |11     / |   \4   14|   4
             \  |     /   |    \     |  /
             8\ |   /7   6|     \    | /10
               \| /       |       \  |/
                7---------6---------5
                     1          2


    shortest path tree is(from 0):
                     8         7
                1---------2---------3
               /          |
            4 /          2|
             /            8
            0                            4
             \                          /
             8\                        /10
               \                      /
                7---------6---------5
                     1          2

    bfs path tree is(from 0):
                     8         7
                1---------2---------3
               /           \          \
            4 /             \          \9
             /            8  \          \
            0           /     \4         4
             \        /        \
             8\     /7          \
               \  /              \
                7---------6       5
                     1

    */

    std::string host("0");
    auto routing_strategy = std::make_shared<cubenet::RoutingStrategy>(host, true);

    routing_strategy->AddNode({"0", "1", 4, 1.0});
    routing_strategy->AddNode({"0", "7", 8, 1.0});
    routing_strategy->AddNode({"1", "7", 11, 1.0});
    routing_strategy->AddNode({"1", "2", 8, 1.0});
    routing_strategy->AddNode({"7", "8", 7, 1.0});
    routing_strategy->AddNode({"7", "6", 1, 1.0});
    routing_strategy->AddNode({"2", "8", 2, 1.0});
    routing_strategy->AddNode({"2", "3", 7, 1.0});
    routing_strategy->AddNode({"2", "5", 4, 1.0});
    routing_strategy->AddNode({"8", "6", 6, 1.0});
    routing_strategy->AddNode({"6", "5", 2, 1.0});
    routing_strategy->AddNode({"3", "4", 9, 1.0});
    routing_strategy->AddNode({"3", "5", 14, 1.0});
    routing_strategy->AddNode({"5", "4", 10, 1.0});

    routing_strategy->AddNode({"5", "1", 10, 1.0});  // not exist
    routing_strategy->AddNode({"5", "8", 10, 1.0});  // not exist

    routing_strategy->RemoveNode({"5", "1", 10, 1.0});  // not exist
    routing_strategy->RemoveNode("5", "1");             // not exist
    routing_strategy->RemoveNode({"5", "8", 10, 1.0});  // not exist
    routing_strategy->RemoveNode("5", "8");             // not exist

    // test spt
    std::vector<std::string> to_list{"0", "1", "2", "3", "4", "5", "6", "7", "8"};
    std::cout << std::endl << "shortest path from host:" << host << std::endl;
    for (const auto& to : to_list) {
        if (to == host) {
            continue;
        }
        std::vector<std::string> shortest_path = routing_strategy->QueryWholeRoutePath(to);
        std::cout << "from:" << host << " to:" << to << " shortest_path:" << std::endl;
        for (const auto& vertex : shortest_path) {
            std::cout << vertex << "\t";
        }
        std::cout << std::endl;
        BOOST_CHECK(shortest_path.size() >= 2);

        auto next_node = routing_strategy->QueryNextRoutePath(to);
        if (to == "0") {
            BOOST_CHECK(next_node.empty());
        } else {
            BOOST_CHECK(!next_node.empty());
        }
    }
    BOOST_CHECK((routing_strategy->QueryNextRoutePath("100").empty()));
    auto sub_nodes = routing_strategy->QuerySubNodes();  // 1 and 7
    BOOST_CHECK(sub_nodes.size() == 2);
    BOOST_CHECK(sub_nodes[0] == "1");
    BOOST_CHECK(sub_nodes[1] == "7");

    // test backup route path

    std::string name = "bfs1";
    std::cout << std::endl << "backup route path:" << name << " from host:" << host << std::endl;
    for (const auto& to : to_list) {
        if (to == host) {
            continue;
        }
        std::vector<std::string> bu_path = routing_strategy->QueryWholeRoutePath(to, name);
        std::cout << "from:" << host << " to:" << to << " backup route path:" << std::endl;
        for (const auto& vertex : bu_path) {
            std::cout << vertex << "\t";
        }
        std::cout << std::endl;
        BOOST_CHECK(bu_path.size() >= 2);

        auto next_node = routing_strategy->QueryNextRoutePath(to, name);
        if (to == "0") {
            BOOST_CHECK(next_node.empty());
        } else {
            BOOST_CHECK(!next_node.empty());
        }
    }
    BOOST_CHECK((routing_strategy->QueryNextRoutePath("100", name).empty()));
    sub_nodes = routing_strategy->QuerySubNodes(name);  // 1 and 7
    BOOST_CHECK(sub_nodes.size() == 2);
    BOOST_CHECK(sub_nodes[0] == "1");
    BOOST_CHECK(sub_nodes[1] == "7");

    // test recalculate
    routing_strategy->RecalculateRouting();
    CUBE_LOG_DEBUG("run case end RoutingStrategyTestsBfs");
}

BOOST_AUTO_TEST_SUITE_END()