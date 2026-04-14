// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/transport/connection_selector.h"

#include <algorithm>
#include <cmath>
#include <queue>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/transport/deliver.h"


namespace cubenet {

float ConnectionSelector::GenNewSRtt(float srtt, float rtt) {
    if (srtt < 0) {
        srtt = 1.0;
    }
    if (rtt < 0) {
        rtt = 1.0;
    }
    return srtt * DEFAULT_SRTT_FACTOR + rtt * (1 - DEFAULT_SRTT_FACTOR);
    // note : add relay duration?
}

std::vector<NodeInfoPtr> ConnectionSelector::GetBestOutNodesV0(
    const std::vector<NodeInfoPtr>& all_connections) {
    std::vector<NodeInfoPtr> ret;
    for (const auto& n : all_connections) {
        ret.emplace_back(n);
    }
    // for log
    if (1) {
        std::string str_best;
        for (const auto& n : ret) {
            str_best.append(n->GetHexShortNid());
            str_best.append("-");
            str_best.append(std::to_string(n->srtt_));
            str_best.append(";");
        }
        CUBE_LOG_DEBUG("get best out nodes: %s size:%u", str_best.c_str(), ret.size());
    }
    return ret;
}

std::vector<NodeInfoPtr> ConnectionSelector::GetBestOutNodesV1(
    const std::vector<NodeInfoPtr>& all_connections,
    uint32_t max_out_degree) {
    std::vector<NodeInfoPtr> ret;
    SortNodeInfosBySRtt_HeapSort(all_connections, ret, max_out_degree);
    // for log
    if (1) {
        std::string str_best;
        for (const auto& n : ret) {
            str_best.append(n->GetHexShortNid());
            str_best.append("-");
            str_best.append(std::to_string(n->srtt_));
            str_best.append(";");
        }
        CUBE_LOG_DEBUG("get best out nodes: %s size:%u", str_best.c_str(), ret.size());
    }
    return ret;
}

std::vector<NodeInfoPtr> ConnectionSelector::GetBestOutNodesV2(
    const std::vector<NodeInfoPtr>& all_connections,
    uint32_t max_out_degree) {
    CUBE_LOG_DEBUG("all_connections.size()=%u, max_out_degree:%u", all_connections.size(), max_out_degree);
    std::vector<NodeInfoPtr> ret;
    std::vector<std::vector<NodeInfoPtr>> parts;

    if (!SplitOutNodes(max_out_degree, all_connections, parts)) {
        CUBE_LOG_ERROR("split all_connections array failed");
        parts.emplace_back(all_connections);
    }
    CUBE_LOG_DEBUG("split node out to %u parts", parts.size());
    int tmp_add = 0;
    for (size_t i = 2; i <= parts.size(); ++i) {
        tmp_add += static_cast<int>(std::pow(2, (parts.size() - i)));
    }
    auto first_part_pick_num = max_out_degree - tmp_add;

    for (size_t i = 0; i < parts.size(); ++i) {
        auto nv = parts[i];
        if (i + 1 == 1) {
            size_t cnt = 0;
            for (auto& n : nv) {
                ret.emplace_back(n);
                ++cnt;
                if (cnt >= first_part_pick_num) {
                    break;
                }
            }
        } else {
            size_t cnt = 0;
            for (auto& n : nv) {
                ret.emplace_back(n);
                ++cnt;
                if (cnt >= std::pow(2, (parts.size() - i - 1))) {
                    break;
                }
            }
        }
    }
    if (1) {
        std::string str_best;
        for (const auto& n : ret) {
            str_best.append(n->GetHexShortNid());
            str_best.append("-");
            str_best.append(std::to_string(n->srtt_));
            str_best.append(";");
        }
        CUBE_LOG_DEBUG("get best out nodes: %s size:%u", str_best.c_str(), ret.size());
    }
    return ret;
}

bool ConnectionSelector::GetDiffOutNodes(uint8_t srtt_policy, uint32_t max_out_degree,
                                        const std::vector<NodeInfoPtr>& origin,
                                        const std::vector<NodeInfoPtr>& latest,
                                        std::vector<NodeInfoPtr>& will_up,
                                        std::vector<NodeInfoPtr>& will_down) {
    if (origin.size() != 0 && (origin == latest)) {
        CUBE_LOG_WARN("orgin out nodes == latest out nodes");
        return false;
    }
    if (srtt_policy == SRttPolicy::kSRttPolicyCluster) {
        GetDiffOutNodesV2(max_out_degree, origin, latest, will_up, will_down);
    } else if (srtt_policy == SRttPolicy::kSRttPolicyOrder) {
        GetDiffOutNodesV1(max_out_degree, origin, latest, will_up, will_down);
    } else {  // close
        GetDiffOutNodesV0(origin, latest, will_up, will_down);
    }

    // for log
    if (1) {
        std::string str_will_up;
        std::string str_will_down;
        for (auto& n : will_up) {
            str_will_up.append(n->GetHexShortNid());
            str_will_up.append(",");
        }
        for (auto& n : will_down) {
            str_will_down.append(n->GetHexShortNid());
            str_will_down.append(",");
        }
        CUBE_LOG_INFO("will_up: [%s] size:%u, will_down: [%s] size:%u", str_will_up.c_str(), will_up.size(), str_will_down.c_str(), will_down.size());
    }
    return true;
}

bool ConnectionSelector::GetDiffOutNodesV0(const std::vector<NodeInfoPtr>& origin,
                                        const std::vector<NodeInfoPtr>& latest,
                                        std::vector<NodeInfoPtr>& will_up,
                                        std::vector<NodeInfoPtr>& will_down) {
    if (origin == latest) {
        CUBE_LOG_WARN("orgin out nodes == latest out nodes");
        return false;
    }
    // get intersection
    std::vector<NodeInfoPtr> intersection;
    GetNodeIntersection(origin, latest, intersection);
    // get new good nodes. will up
    GetNodeSubtract(latest, intersection, will_up);
    return true;
}

bool ConnectionSelector::GetDiffOutNodesV1(uint32_t max_out_degree,
                                        const std::vector<NodeInfoPtr>& origin,
                                        const std::vector<NodeInfoPtr>& latest,
                                        std::vector<NodeInfoPtr>& will_up,
                                        std::vector<NodeInfoPtr>& will_down) {
    if (origin == latest) {
        CUBE_LOG_WARN("orgin out nodes == latest out nodes");
        return false;
    }
    std::vector<NodeInfoPtr> tmp_up;
    std::vector<NodeInfoPtr> tmp_down;
    // get intersection
    std::vector<NodeInfoPtr> intersection;
    GetNodeIntersection(origin, latest, intersection);
    // get new good nodes. will up
    GetNodeSubtract(latest, intersection, tmp_up);
    // get old good nodes. will down
    GetNodeSubtract(origin, intersection, tmp_down);
    if (tmp_down.size() > tmp_up.size()) {
        size_t remain = tmp_down.size() - tmp_up.size();
        while (remain > 0) {
            --remain;
            tmp_down.pop_back();
        }
    }
    // remain only 1
    while (tmp_down.size() > 1) {
        tmp_down.pop_back();
    }
    // compare delta
    if (tmp_down.size() > 0) {
        auto n_down = tmp_down[0];
        bool can_change = false;
        for (auto& n_up : tmp_up) {
            if (n_down->GetSRtt() > n_up->GetSRtt()
                && n_down->GetSRtt() - n_up->GetSRtt() > 20) {
                can_change = true;
            }
        }
        if (can_change == false) {
            tmp_down.pop_back();
            tmp_up.pop_back();
        }
    }
    will_up = tmp_up;
    if (origin.size() >= max_out_degree) {
        will_down = tmp_down;
    } else {
        CUBE_LOG_DEBUG("origin out list not full. do not down nodes");
    }
    return true;
}

bool ConnectionSelector::GetDiffOutNodesV2(uint32_t max_out_degree,
                                        const std::vector<NodeInfoPtr>& origin_v,
                                        const std::vector<NodeInfoPtr>& latest_v,
                                        std::vector<NodeInfoPtr>& will_up,
                                        std::vector<NodeInfoPtr>& will_down) {
    if (origin_v == latest_v) {
        CUBE_LOG_WARN("orgin out nodes == latest out nodes");
        return false;
    }
    // order
    std::vector<NodeInfoPtr> origin;
    std::vector<NodeInfoPtr> latest;
    SortNodeInfosBySRtt(origin_v, origin);
    SortNodeInfosBySRtt(latest_v, latest);

    // compare one by one
    std::vector<NodeInfoPtr> tmp_up;
    std::vector<NodeInfoPtr> tmp_down;
    size_t o_size = origin.size();
    size_t l_size = latest.size();
    CUBE_LOG_DEBUG("origin size:%u latest size:%u", o_size, l_size);
    if (o_size < l_size) {
        auto left_size = max_out_degree - o_size;
        // o_size < l_size meaning out_degree is not enough, so up directlly, no need down
        for (const auto& item : latest) {
            auto it = std::find(origin.begin(), origin.end(), item);
            if (it == origin.end() && (tmp_up.size() < left_size)) {
                tmp_up.emplace_back(item);
            }
        }
    } else {
        size_t idx = 0;
        while (idx < o_size && idx < l_size) {
            auto delta = 0;
            if (origin[idx]->srtt_ > latest[idx]->srtt_) {
                delta = origin[idx]->srtt_ - latest[idx]->srtt_;
            }
            if (delta > 20 && delta <= 100) {
                if (delta >= origin[idx]->srtt_ * 0.5) {
                    tmp_up.emplace_back(latest[idx]);
                    tmp_down.emplace_back(origin[idx]);
                }
            } else if (delta > 100) {
                if (delta >= origin[idx]->srtt_ * 0.3) {
                    tmp_up.emplace_back(latest[idx]);
                    tmp_down.emplace_back(origin[idx]);
                }
            }
            ++idx;
        }
    }
    CUBE_LOG_INFO("tmp_down.size()=%u, tmp_up.size()=%u", tmp_down.size(), tmp_up.size());
    // check & log
    std::string tmp_down_str("tmp_down: ");
    std::string tmp_up_str("tmp_up: ");
    for (auto& n : tmp_down) {
        auto it = std::find(latest.begin(), latest.end(), n);
        if (it == latest.end()) {
            will_down.emplace_back(n);
        }
        // for log
        tmp_down_str += n->GetHexShortNid();
        tmp_down_str += ", ";
    }
    for (auto& n : tmp_up) {
        auto it = std::find(origin.begin(), origin.end(), n);
        if (it == origin.end()) {
            will_up.emplace_back(n);
        }
        // for log
        tmp_up_str += n->GetHexShortNid();
        tmp_up_str += ", ";
    }
    if (origin_v.size() < max_out_degree) {
        will_down.clear();
        CUBE_LOG_DEBUG("origin out list not full. do not down nodes");
    }
    CUBE_LOG_INFO("%s", tmp_up_str);
    CUBE_LOG_INFO("%s", tmp_down_str);
    return true;
}

bool ConnectionSelector::SplitOutNodes(uint32_t max_out_degree,
                                    const std::vector<NodeInfoPtr>& all_connections,
                                    std::vector<std::vector<NodeInfoPtr>>& parts) {
    CUBE_LOG_DEBUG("max_out_degree %u, all_connection.size()=%u", max_out_degree, all_connections.size());
    if (max_out_degree <= 0) {
        max_out_degree = 2;
    }
    // sort
    std::vector<NodeInfoPtr> ordered_nodes;
    SortNodeInfosBySRtt(all_connections, ordered_nodes);

    // calculate x by max_out_degree
    double xx = log(max_out_degree)/log(2);
    int x = static_cast<int>(xx);
    if (xx > x) {
        ++x;
    }
    if (x <= 0) {
        x = 1;
    }
    // split
    auto avg_part_nodes_num = static_cast<uint32_t>(ordered_nodes.size()/x);
    auto last_part_nodes_num = 0;
    if (x == 1) {
        last_part_nodes_num = avg_part_nodes_num;
    } else {
        last_part_nodes_num = ordered_nodes.size() - avg_part_nodes_num * (x - 1);
    }
    CUBE_LOG_DEBUG("avg_part_nodes_num %u, last_part_nodes_num %u", avg_part_nodes_num, last_part_nodes_num);
    for (auto i = 1; i <= x; ++i) {
        if (i != x) {
            auto first = ordered_nodes.begin() + avg_part_nodes_num * (i - 1);
            auto last = ordered_nodes.begin() + avg_part_nodes_num * i;
            std::vector<NodeInfoPtr> tmp(first, last);
            parts.emplace_back(std::move(tmp));
        } else {  // last part
            auto first = ordered_nodes.begin() + avg_part_nodes_num * (i - 1);
            auto last = ordered_nodes.end();
            std::vector<NodeInfoPtr> tmp(first, last);
            parts.emplace_back(std::move(tmp));
        }
    }
    CUBE_LOG_INFO("split nodes array to %u parts:", x);
    // for log
    if (1) {
        for (const auto& nv : parts) {
            std::string str_part("[");
            for (const auto& n : nv) {
                str_part.append(n->GetHexShortNid());
                str_part.append(",");
            }
            str_part.append("]");
            CUBE_LOG_DEBUG("%s", str_part.c_str());
        }
    }
    return true;
}

bool ConnectionSelector::GetNodeIntersection(const std::vector<NodeInfoPtr>& nodes1,
                                             const std::vector<NodeInfoPtr>& nodes2,
                                             std::vector<NodeInfoPtr>& nodes_intersection) {
    for (const auto& n : nodes1) {
        if (nodes2.end() != std::find(nodes2.begin(), nodes2.end(), n)) {
            nodes_intersection.emplace_back(n);
        }
    }
    for (const auto& n : nodes2) {
        if (nodes1.end() != std::find(nodes1.begin(), nodes1.end(), n)) {
            if (nodes_intersection.end() ==
                std::find(nodes_intersection.begin(), nodes_intersection.end(), n)) {
                nodes_intersection.emplace_back(n);
            }
        }
    }
    CUBE_LOG_DEBUG("nodes1.size=%u, nodes2.size=%u, nodes_intersection.size=%u", nodes1.size(),
                   nodes2.size(), nodes_intersection.size());
    return true;
}

bool ConnectionSelector::GetNodeSubtract(const std::vector<NodeInfoPtr>& nodes,
                                         const std::vector<NodeInfoPtr>& sub_nodes,
                                         std::vector<NodeInfoPtr>& nodes_subtract) {
    for (const auto& n : sub_nodes) {
        if (nodes.end() == std::find(nodes.begin(), nodes.end(), n)) {
            nodes_subtract.emplace_back(n);
        }
    }
    for (const auto& n : nodes) {
        if (sub_nodes.end() == std::find(sub_nodes.begin(), sub_nodes.end(), n)) {
            nodes_subtract.emplace_back(n);
        }
    }
    CUBE_LOG_DEBUG("nodes.size=%u, sub_nodes.size=%u, nodes_subtract.size=%u", nodes.size(),
                   sub_nodes.size(), nodes_subtract.size());
    return true;
}

bool ConnectionSelector::SortNodeInfosBySRtt(const std::vector<NodeInfoPtr>& raw, std::vector<NodeInfoPtr>& ordered, uint32_t out_num) {
    ordered.clear();
    // std::set<NodeInfoPtr, NodeInfoSRttCmpLess> ordered_connections;
    std::multiset<NodeInfoPtr, NodeInfoSRttCmpLessV2> ordered_connections;
    for (const auto& obj : raw) {
        /*
        // why? because all is out
        if (obj->degree_ == InOutDegree::kOutDegree) {
            ordered_connections.insert(obj);
        } else {
            CUBE_LOG_DEBUG("---nid:%s, degree type:%u", obj->GetHexShortNid().c_str(), obj->degree_);
        }
        */
        ordered_connections.insert(obj);
    }
    CUBE_LOG_DEBUG("---ordered connections.size=%u", ordered_connections.size());
    for (const auto& n : ordered_connections) {
        ordered.emplace_back(n);
        if (ordered.size() >= out_num) {
            break;
        }
    }
    return true;
}

bool ConnectionSelector::SortNodeInfosBySRtt_HeapSort(const std::vector<NodeInfoPtr>& raw, std::vector<NodeInfoPtr>& ordered, uint32_t out_num) {
    ordered.clear();
    std::priority_queue<NodeInfoPtr, std::vector<NodeInfoPtr>, NodeInfoSRttCmpGreater> pq(raw.begin(), raw.end());
    while (!pq.empty()) {
        auto n = pq.top();
        /*
        // why? because all is out
        if (n->degree_ == InOutDegree::kOutDegree) {
            ordered.emplace_back(pq.top());
        }
        */
        ordered.emplace_back(pq.top());

        pq.pop();
        if (ordered.size() >= out_num) {
            break;
        }
    }

    if (1) {
        std::string ordered_str;
        for (auto& n : ordered) {
            ordered_str += n->GetHexShortNid();
            ordered_str += "(";
            ordered_str += std::to_string(n->GetSRtt());
            ordered_str += "), ";
        }
        CUBE_LOG_DEBUG("---ordered size=%u", ordered.size());
        CUBE_LOG_DEBUG("orderd nodes:%s", ordered_str.c_str());
    }
    return true;
}
}  // namespace cubenet
