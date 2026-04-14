// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <bits/stdc++.h>
using namespace std;
// DSU data structure
// path compression + rank by union

// Minimum Spanning Tree algorithm


// Disjoint Set Union, determines if given points belong to a set; merges two sets
class DSU {
    int* parent;
    int* rank;
    uint32_t n_;

public:
    DSU(int n) {
        n_ = n;
        parent = new int[n];
        rank = new int[n];

        for (int i = 0; i < n; i++) {
            parent[i] = -1;
            rank[i] = 1;
        }
        print_parent_rank();
    }

    // Find: determines if the given point is in the set
    int find(int i) {
        // If i's ancestor is -1, it means i is not in the current set
        if (parent[i] == -1) return i;
        // Otherwise, i is in the current set, recursively find to get the ancestor node
        return parent[i] = find(parent[i]);
    }

    void print_parent_rank() {
        std::cout << "vertices: ";
        for (uint32_t i = 0; i < n_; ++i) {
            std::cout << i << "\t" << std::flush;
        }
        std::cout << std::endl;
        std::cout << "parent: ";
        for (uint32_t i = 0; i < n_; ++i) {
            std::cout << parent[i] << "\t" << std::flush;
        }
        std::cout << std::endl;

        std::cout << "  rank: ";
        for (uint32_t i = 0; i < n_; ++i) {
            std::cout << rank[i] << "\t" << std::flush;
        }
        std::cout << std::endl;
    }

    // union: merges two sets (essentially making the ancestors of both sets the same)
    void unite(int x, int y) {
        int s1 = find(x);
        int s2 = find(y);

        // If s1 and s2 are not equal, it means x and y are in different sets, so merge them
        if (s1 != s2) {
            if (rank[s1] < rank[s2]) {
                // If the rank value of x's parent s1 is less than the rank value of y's parent s2
                // Then set s1's parent to s2, i.e., make s1 a subtree of s2
                parent[s1] = s2;
                rank[s2] += rank[s1];
            } else {
                // The vice versa is true; essentially rank represents the number of direct subtrees
                // of a node. To make the constructed tree as short and wide as possible (i.e., small depth)
                // for higher search efficiency, choose the node with a higher rank (more direct subtrees)
                // when inserting as a subtree
                parent[s2] = s1;
                rank[s1] += rank[s2];
            }
        }
        print_parent_rank();
    }
};

class Graph {
    vector<vector<int>> edgelist;
    int V;

public:
    Graph(int V) { this->V = V; }

    void addEdge(int x, int y, int w) { edgelist.push_back({w, x, y}); }

    void print_edgelist() {
        std::cout << "edgelist:" << std::endl;
        for (auto& edge : edgelist) {
            int w = edge[0];
            int x = edge[1];
            int y = edge[2];
            std::cout << x << "-----" << y << "   " << w << std::endl;
        }
        std::cout << std::endl;
    }

    void kruskals_mst() {
        print_edgelist();

        // 1. Sort all edges
        sort(edgelist.begin(), edgelist.end());
        print_edgelist();

        // Initialize the DSU
        DSU s(V);
        int ans = 0;
        cout << "Following are the edges in the "
                "constructed MST"
             << endl;
        std::vector<std::vector<int>> mini_span_tree;
        for (auto edge : edgelist) {
            int w = edge[0];
            int x = edge[1];
            int y = edge[2];

            // take that edge in MST if it does form a cycle
            if (s.find(x) != s.find(y)) {
                s.unite(x, y);
                ans += w;
                mini_span_tree.push_back(edge);
            }
        }

        cout << "Minimum Cost Spanning Tree:" << std::endl;
        for (const auto& edge : mini_span_tree) {
            int w = edge[0];
            int x = edge[1];
            int y = edge[2];
            std::cout << x << "------" << y << "   ----" << w << std::endl;
        }
        cout << "Minimum Cost Spanning Tree: " << ans << std::endl;
    }
};

int main() {
    /* Let us create following weighted graph
                     8         7
                1---------2---------3
               /|         |\         |\
            4 / |        2| \        | \9
             /  |         8  \       |  \
            0   |11     / |   \4   14|   4
             \  |     /   |    \     |  /
             8\ |   /7    |     \    | /10
               \| /       |       \  |/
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
        Assuming 0 is the root node, the id of subtrees increases from left to right. If there is only one subtree, compare it with parent: if less than parent, put it in left subtree; if greater than parent, put it in right subtree

	                             0
								/  \
							   /    \
						      1      7
							        /
								   /
                                  6
                                /
                               /
                              5
                             /
                            /
                           2
                          / \
                         /   \
                        3     8
                         \
                          \
                           4


	Assuming 2 is the root node, the id of subtrees increases from left to right. If there is only one subtree, compare it with parent: if less than parent, put it in left subtree; if greater than parent, put it in right subtree
                                  2
                               /  |  \
                              /   |   \
                             3    5    8
                              \    \
                               \    \
                                4    6
                                      \
                                       \
                                        7
                                        / 
                                       / 
                                      0
                                       \
                                        \
                                         1
                       
    */

    Graph g(9);
    g.addEdge(0, 1, 4);
    g.addEdge(0, 7, 8);
    g.addEdge(1, 7, 11);
    g.addEdge(1, 2, 8);
    g.addEdge(7, 8, 7);
    g.addEdge(7, 6, 1);
    g.addEdge(2, 8, 2);
    g.addEdge(2, 3, 7);
    g.addEdge(2, 5, 4);
    g.addEdge(8, 6, 6);
    g.addEdge(6, 5, 2);
    g.addEdge(3, 4, 9);
    g.addEdge(3, 5, 10);
    g.addEdge(5, 4, 10);


    g.kruskals_mst();
    return 0;
}
