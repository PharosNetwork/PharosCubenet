// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/routing/routing_strategy.h"
#include "include/cubenet/routing/routing_utils.h"
#include "include/cubenet/utils/utils.h"

using namespace cubenet;

// Minimum Spanning Tree algorithm integrated in Dijkstra's shortest path algorithm
// Simulates a full-mesh network (or close to full-mesh)

void dijkstra() {
    std::string host("0");
    auto routing_strategy = std::make_shared<cubenet::RoutingStrategy>(host);


    auto random_wt = []() -> uint32_t {
        // set weight randomly
        return cubenet::RandomUint32() % 20;

        // set weight 1 or same
        //return 1;
    };

    routing_strategy->AddNode({"0", "1", random_wt() });
    routing_strategy->AddNode({"0", "2", random_wt() });
    routing_strategy->AddNode({"0", "3", random_wt() });
    routing_strategy->AddNode({"0", "4", random_wt() });
    routing_strategy->AddNode({"0", "5", random_wt() });
    routing_strategy->AddNode({"0", "6", random_wt() });
    routing_strategy->AddNode({"0", "7", random_wt() });
    routing_strategy->AddNode({"0", "8", random_wt() });
    routing_strategy->AddNode({"1", "2", random_wt() });
    routing_strategy->AddNode({"1", "3", random_wt() });
    routing_strategy->AddNode({"1", "4", random_wt() });
    routing_strategy->AddNode({"1", "5", random_wt() });
    routing_strategy->AddNode({"1", "6", random_wt() });
    routing_strategy->AddNode({"1", "7", random_wt() });
    routing_strategy->AddNode({"1", "8", random_wt() });
    routing_strategy->AddNode({"2", "3", random_wt() });
    routing_strategy->AddNode({"2", "4", random_wt() });
    routing_strategy->AddNode({"2", "5", random_wt() });
    routing_strategy->AddNode({"2", "6", random_wt() });
    routing_strategy->AddNode({"2", "7", random_wt() });
    routing_strategy->AddNode({"2", "8", random_wt() });
    routing_strategy->AddNode({"3", "4", random_wt() });
    routing_strategy->AddNode({"3", "5", random_wt() });
    routing_strategy->AddNode({"3", "6", random_wt() });
    routing_strategy->AddNode({"3", "7", random_wt() });
    routing_strategy->AddNode({"3", "8", random_wt() });
    routing_strategy->AddNode({"4", "5", random_wt() });
    routing_strategy->AddNode({"4", "6", random_wt() });
    routing_strategy->AddNode({"4", "7", random_wt() });
    routing_strategy->AddNode({"4", "8", random_wt() });
    routing_strategy->AddNode({"5", "6", random_wt() });
    routing_strategy->AddNode({"5", "7", random_wt() });
    routing_strategy->AddNode({"5", "8", random_wt() });
    routing_strategy->AddNode({"6", "7", random_wt() });
    routing_strategy->AddNode({"6", "8", random_wt() });
    routing_strategy->AddNode({"7", "8", random_wt() });

    std::vector<std::string> to_list{"0", "1", "2", "3", "4", "5", "6", "7", "8"};
    std::cout << std::endl << "shortest path from host:" << host << std::endl;
    for (const auto& to : to_list) {
        std::vector<std::string> shortest_path = routing_strategy->QueryWholeRoutePath(to);
        std::cout << "from:" << host << " to:" << to << " shortest_path:" << std::endl;
        for (const auto& vertex : shortest_path) {
            std::cout << vertex << "\t";
        }
        std::cout << std::endl;
    }

    auto mini_span_tree = routing_strategy->KruskalsMst();
    std::cout << "Minimum Cost Spanning Tree:" << std::endl;
    for (const auto& edge : mini_span_tree) {
        auto w = edge.wt_;
        auto x = edge.from_node_;
        auto y = edge.to_node_;
        std::cout << x << "------" << y << "   ----" << w << std::endl;
    }

    auto mst_sub_nodes = routing_strategy->MstSubNodes();
    // meaning which nodes connected with host in mst
    std::cout << "Minimum Sub Tree Nodes from host:" << host << std::endl;
    for (const auto& sub_node : mst_sub_nodes) {
        std::cout << sub_node << "\t";
    }
    std::cout << std::endl;

}

int main(int argc, char* argv[]) {
    dijkstra();

    return 0;
}