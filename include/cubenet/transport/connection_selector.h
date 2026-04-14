// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <vector>
#include <unordered_map>
#include "include/cubenet/node_info/node_info.h"
#include "include/cubenet/transport/deliver.h"

namespace cubenet {

struct NodeInfoSRttCmpLess {
    bool operator() (NodeInfoPtr lhs, NodeInfoPtr rhs) const {
        if (lhs->srtt_ != rhs->srtt_) {
            return lhs->srtt_ < rhs->srtt_;
        } else {
            return lhs->GetNid() < lhs->GetNid();
        }
    }
};

struct NodeInfoSRttCmpLessV2 {
    bool operator() (NodeInfoPtr lhs, NodeInfoPtr rhs) const {
        return lhs->srtt_ < rhs->srtt_;
    }
};

struct NodeInfoSRttCmpGreater {
    bool operator() (NodeInfoPtr lhs, NodeInfoPtr rhs) const {
        if (lhs->srtt_ != rhs->srtt_) {
            return lhs->srtt_ > rhs->srtt_;
        } else {
            return lhs->GetNid() > lhs->GetNid();
        }
    }
};

struct NodeInfoCmp {
    bool operator() (NodeInfoPtr lhs, NodeInfoPtr rhs) const {
        return lhs->GetNid() < lhs->GetNid();
    }
};

struct NodeInfoPtrFindCmp {
public:
    NodeInfoPtr node_;
    explicit NodeInfoPtrFindCmp(const NodeInfoPtr& node): node_(node) {}
    bool operator()(const NodeInfoPtr& node) {
        return (node_->Xid() == node->Xid());
    }
};

class ConnectionSelector {
public:
    ConnectionSelector() = default;
    virtual ~ConnectionSelector() = default;
    static float GenNewSRtt(float srtt, float rtt);
    // get nodes by nothing
    static std::vector<NodeInfoPtr> GetBestOutNodesV0(const std::vector<NodeInfoPtr>& all_connections);
    // get nodes by srtt order
    static std::vector<NodeInfoPtr> GetBestOutNodesV1(const std::vector<NodeInfoPtr>& all_connections, uint32_t max_out_degree);
    // get nodes by srtt cluster
    static std::vector<NodeInfoPtr> GetBestOutNodesV2(const std::vector<NodeInfoPtr>& all_connections, uint32_t max_out_degree);
    static bool GetDiffOutNodes(uint8_t srtt_policy, uint32_t max_out_degree,
                                const std::vector<NodeInfoPtr>& origin,
                                const std::vector<NodeInfoPtr>& latest,
                                std::vector<NodeInfoPtr>& will_up,
                                std::vector<NodeInfoPtr>& will_down);
    static bool GetNodeIntersection(const std::vector<NodeInfoPtr>& nodes1, const std::vector<NodeInfoPtr>& nodes2, std::vector<NodeInfoPtr>& nodes_intersection);
    static bool GetNodeSubtract(const std::vector<NodeInfoPtr>& nodes, const std::vector<NodeInfoPtr>& sub_nodes, std::vector<NodeInfoPtr>& nodes_subtract);

    // split all out nodes into x cluster
    // 1st: sort all out nodes by srtt
    // 2nd: calculate x by max_out_degree. 2^(x-1) <= max_out_degree < 2^x
    // 3rd: split sorted out nodes list into x cluster, and put it back to std::vector
    static bool SplitOutNodes(uint32_t max_out_degree,
                    const std::vector<NodeInfoPtr>& all_connections,
                    std::vector<std::vector<NodeInfoPtr>>& parts);
    static bool GetDiffOutNodesV0(const std::vector<NodeInfoPtr>& origin,
                                const std::vector<NodeInfoPtr>& latest,
                                std::vector<NodeInfoPtr>& will_up,
                                std::vector<NodeInfoPtr>& will_down);
    static bool GetDiffOutNodesV1(uint32_t max_out_degree,
                                const std::vector<NodeInfoPtr>& origin,
                                const std::vector<NodeInfoPtr>& latest,
                                std::vector<NodeInfoPtr>& will_up,
                                std::vector<NodeInfoPtr>& will_down);
    static bool GetDiffOutNodesV2(uint32_t max_out_degree,
                                const std::vector<NodeInfoPtr>& origin,
                                const std::vector<NodeInfoPtr>& latest,
                                std::vector<NodeInfoPtr>& will_up,
                                std::vector<NodeInfoPtr>& will_down);
    static bool SortNodeInfosBySRtt(const std::vector<NodeInfoPtr>& raw,
                                std::vector<NodeInfoPtr>& ordered,
                                uint32_t out_num = 0xFFFFFFFF);
    static bool SortNodeInfosBySRtt_HeapSort(const std::vector<NodeInfoPtr>& raw,
                                std::vector<NodeInfoPtr>& ordered,
                                uint32_t out_num = 0xFFFFFFFF);
};
} // namespace cubenet
