// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/routing/routing_strategy.h"
#include "include/cubenet/routing/routing_utils.h"

using namespace cubenet;

// Minimum Spanning Tree algorithm integrated in Dijkstra's shortest path algorithm

void dijkstra() {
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


        turn to tree:
        Assuming 0 is the root node, left subtree and right subtree are selected arbitrarily:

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
    auto routing_strategy = std::make_shared<cubenet::RoutingStrategy>(host);


    routing_strategy->AddNode({"0", "1", 4});
    routing_strategy->AddNode({"0", "7", 8});
    routing_strategy->AddNode({"1", "7", 11});
    routing_strategy->AddNode({"1", "2", 8});
    routing_strategy->AddNode({"7", "8", 7});
    routing_strategy->AddNode({"7", "6", 1});
    routing_strategy->AddNode({"2", "8", 2});
    routing_strategy->AddNode({"2", "3", 7});
    routing_strategy->AddNode({"2", "5", 4});
    routing_strategy->AddNode({"8", "6", 6});
    routing_strategy->AddNode({"6", "5", 2});
    routing_strategy->AddNode({"3", "4", 9});
    routing_strategy->AddNode({"3", "5", 14});
    routing_strategy->AddNode({"5", "4", 10});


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




void dijkstra2() {
    // Prepare network innovation animation, create a 16-node non-fully connected network
    std::vector<std::vector<uint32_t>> weight_path_list;

    for (uint32_t i = 0; i < 16; ++i) {
        for (uint32_t j = 0; j < 4; ++j) {
            /*
            i, i+1
            i, i+7
            i, i+9
            i, i+15
            */
            uint32_t from = i;
            uint32_t to = i;
            switch (j)
            {
            case 0:
                {
                    from = i;
                    to = (i+1) % 16;
                    break;
                }
            case 1:
                {
                    from = i;
                    to = (i+7) % 16;
                    break;
                }
            case 2:
                {
                    from = i;
                    to = (i+9) % 16;
                    break;
                }
            case 3:
                {
                    from = i;
                    to = (i+15) % 16;
                    break;
                }
            }

            bool exist_flag = false;
            for (const auto& item : weight_path_list) {
                if ( ((item[0] == from) && (item[1] == to)) || ((item[0] == to ) && (item[1] == from)) ) {
                    exist_flag = true;
                    break;
                }
            }
            if (!exist_flag) {
                weight_path_list.push_back({from, to, (i+j) % 5 + 1});
            }
        } // end for (uint32_t j = 0)
    } // end for (uint32_t i = 0)


    std::string host("0");
    auto routing_strategy = std::make_shared<cubenet::RoutingStrategy>(host);

    for (const auto& item : weight_path_list) {
        //std::cout << item[0] << "  " << item[1] << "  " << item[2] << std::endl;
        routing_strategy->AddNode({std::to_string(item[0]), std::to_string(item[1]), item[2]});
    }

    std::vector<std::string> to_list;
    for (uint32_t i = 0; i < 16; ++i) {
        to_list.push_back(std::to_string(i));
    }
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
    dijkstra2();

    return 0;
}