// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "tools/cube_data/node_graph.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {

NodeGraph::NodeGraph() {
}

NodeGraph::~NodeGraph() {
}

void NodeGraph::AddNGNode(NGType type, const NGNode& node) {
    CUBE_LOG_DEBUG("save NGNode. type:%u, id:%s", type, node.id_.c_str());
    std::lock_guard<std::mutex> lock(node_graph_mutex_);
    auto it = node_graph_nodes_.find(type);
    if (it == node_graph_nodes_.end()) {
        node_graph_nodes_[type] = {};
        it = node_graph_nodes_.find(type);
    }
    if (it == node_graph_nodes_.end()) {
        CUBE_LOG_WARN("can not find type %u in node_graph_nodes_", type);
        return;
    }
    it->second.insert(std::make_pair(node.id_, node));
}

void NodeGraph::AddNGEdge(NGType type, const NGEdge& edge) {
    CUBE_LOG_DEBUG("save NGEdge. type:%u, id:%s", type, edge.id_);
    std::lock_guard<std::mutex> lock(node_graph_mutex_);
    auto it = node_graph_edges_.find(type);
    if (it == node_graph_edges_.end()) {
        node_graph_edges_[type] = {};
        it = node_graph_edges_.find(type);
    }
    if (it == node_graph_edges_.end()) {
        CUBE_LOG_WARN("can not find type %u in node_graph_edges_", type);
        return;
    }
    it->second.insert(std::make_pair(edge.id_, edge));
}

void NodeGraph::ClearNGNodes(NGType type) {
    CUBE_LOG_DEBUG("clear NGNodes type:%u", type);
    std::lock_guard<std::mutex> lock(node_graph_mutex_);
    auto it = node_graph_nodes_.find(type);
    if (it != node_graph_nodes_.end()) {
        it->second.clear();
        node_graph_nodes_.erase(type);
    }
}

void NodeGraph::ClearNGEdges(NGType type) {
    CUBE_LOG_DEBUG("clear NGEdges type:%u", type);
    std::lock_guard<std::mutex> lock(node_graph_mutex_);
    auto it = node_graph_edges_.find(type);
    if (it != node_graph_edges_.end()) {
        it->second.clear();
        node_graph_edges_.erase(type);
    }
}

void NodeGraph::RemoveNGNode(NGType type, const std::string& node_id) {
    CUBE_LOG_DEBUG("remove NGNode type:%u, id:%s", type, node_id.c_str());
    std::lock_guard<std::mutex> lock(node_graph_mutex_);
    auto it = node_graph_nodes_.find(type);
    if (it != node_graph_nodes_.end()) {
        it->second.erase(node_id);
    }
}

void NodeGraph::RemoveNGEdge(NGType type, const std::string& edge_id) {
    CUBE_LOG_DEBUG("remove NGNode type:%u, id:%s", type, edge_id.c_str());
    std::lock_guard<std::mutex> lock(node_graph_mutex_);
    auto it = node_graph_edges_.find(type);
    if (it != node_graph_edges_.end()) {
        it->second.erase(edge_id);
    }

}

std::string NodeGraph::GetNodeGraphFieldsJsonStr() {
    return R"({
    "edges_fields": [
        {
        "field_name": "id",
        "type": "string"
        },
        {
        "field_name": "source",
        "type": "string"
        },
        {
        "field_name": "target",
        "type": "string"
        },
        {
        "field_name": "mainStat",
        "type": "number"
        }
    ],
    "nodes_fields": [
        {
        "field_name": "id",
        "type": "string"
        },
        {
        "field_name": "title",
        "type": "string"
        },
        {
        "field_name": "mainStat",
        "type": "string"
        },
        {
        "field_name": "secondaryStat",
        "type": "number"
        },
        {
        "color": "red",
        "field_name": "arc__failed",
        "type": "number"
        },
        {
        "color": "green",
        "field_name": "arc__passed",
        "type": "number"
        },
        {
        "displayName": "Role",
        "field_name": "detail__role",
        "type": "string"
        }
    ]
    })";
}

boost::property_tree::ptree NodeGraph::GetNodeGraphData(NGType type) {
    CUBE_LOG_DEBUG("get node graph data. type:%u", type);
    boost::property_tree::ptree root;
    root.add_child("nodes", GetNGNodesByType(type));
    root.add_child("edges", GetNGEdgesByType(type));
    return root;
}

boost::property_tree::ptree NodeGraph::GetNGNodesByType(NGType type) {
    CUBE_LOG_DEBUG("get nodes data. type:%u", type);
    std::lock_guard<std::mutex> lock(node_graph_mutex_);
    boost::property_tree::ptree root;
    auto it = node_graph_nodes_.find(type);
    if (it == node_graph_nodes_.end()) {
        CUBE_LOG_DEBUG("return nodes num: 0");
        boost::property_tree::ptree node;
        root.push_back(std::make_pair("", node));
        return root;
    }
    CUBE_LOG_DEBUG("return nodes num:%u", it->second.size());
    for (auto& o : it->second) {
        boost::property_tree::ptree node;
        try {
            o.second.ToJson(node);
            root.push_back(std::make_pair("", node));
        } catch (const std::exception& e) {
            CUBE_LOG_WARN("NGNode ToJson exception:%s", e.what());
        }
    }
    return root;
}

boost::property_tree::ptree NodeGraph::GetNGEdgesByType(NGType type) {
    CUBE_LOG_DEBUG("get edges data. type:%u", type);
    std::lock_guard<std::mutex> lock(node_graph_mutex_);
    boost::property_tree::ptree root;
    auto it = node_graph_edges_.find(type);
    if (it == node_graph_edges_.end()) {
        CUBE_LOG_DEBUG("return edges num: 0");
        boost::property_tree::ptree edge;
        root.push_back(std::make_pair("", edge));
        return root;
    }
    CUBE_LOG_DEBUG("return edges num:%u", it->second.size());
    for (auto& o : it->second) {
        try {
            boost::property_tree::ptree edge;
            o.second.ToJson(edge);
            root.push_back(std::make_pair("", edge));
        } catch (const std::exception& e) {
            CUBE_LOG_WARN("NGEdge ToJson exception:%s", e.what());
        }
    }
    return root;
}

}  // namespace cubenet
