// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>
#include <vector>
#include <map>
#include <mutex>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/common/struct_define.h"

namespace cubenet {

using NGNodes = std::map<std::string, NGNode>;
using NGEdges = std::map<std::string, NGEdge>;

class NodeGraph {
public:
    NodeGraph();
    virtual ~NodeGraph();

    void AddNGNode(NGType type, const NGNode& node);
    void AddNGEdge(NGType type, const NGEdge& edge);
    void ClearNGNodes(NGType type);
    void ClearNGEdges(NGType type);
    void RemoveNGNode(NGType type, const std::string& node_id);
    void RemoveNGEdge(NGType type, const std::string& edge_id);
    std::string GetNodeGraphFieldsJsonStr();
    boost::property_tree::ptree GetNodeGraphData(NGType type);
    boost::property_tree::ptree GetNGNodesByType(NGType type);
    boost::property_tree::ptree GetNGEdgesByType(NGType type);

private:
    std::map<NGType, NGNodes> node_graph_nodes_;
    std::map<NGType, NGEdges> node_graph_edges_;
    std::mutex node_graph_mutex_;
};

using NodeGraphPtr = std::shared_ptr<NodeGraph>;

// fields api format:
// "{
//     "edges_fields": [
//         {
//         "field_name": "id",
//         "type": "string"
//         },
//         {
//         "field_name": "source",
//         "type": "string"
//         },
//         {
//         "field_name": "target",
//         "type": "string"
//         },
//         {
//         "field_name": "mainStat",
//         "type": "number"
//         }
//     ],
//     "nodes_fields": [
//         {
//         "field_name": "id",
//         "type": "string"
//         },
//         {
//         "field_name": "title",
//         "type": "string"
//         },
//         {
//         "field_name": "mainStat",
//         "type": "string"
//         },
//         {
//         "field_name": "secondaryStat",
//         "type": "number"
//         },
//         {
//         "color": "red",
//         "field_name": "arc__failed",
//         "type": "number"
//         },
//         {
//         "color": "green",
//         "field_name": "arc__passed",
//         "type": "number"
//         },
//         {
//         "displayName": "Role",
//         "field_name": "detail__role",
//         "type": "string"
//         }
//     ]
// }";

// node graph data api format:
// "{
//     "edges": [
//         {
//             "id": "1",
//             "mainStat": "srtt:53/s",
//             "source": "1",
//             "target": "2"
//         },
//         {
//             "id": "2",
//             "mainStat": "srtt:20/s",
//             "source": "3",
//             "target": "2"
//         },
//         {
//             "id": "3",
//             "mainStat": "srtt:15/s",
//             "source": "1",
//             "target": "3"
//         }
//     ],
//     "nodes": [
//         {
//             "arc__failed": 0.7,
//             "arc__passed": 0.3,
//             "detail__zone": "load",
//             "id": "1",
//             "subTitle": "instance:#2",
//             "title": "node1",
//             "mainState":"Running",
//             "secondaryStat":2
//         },
//         {
//             "arc__failed": 0.5,
//             "arc__passed": 0.5,
//             "detail__zone": "transform",
//             "id": "2",
//             "subTitle": "instance:#3",
//             "title": "node2",
//             "mainState":"Running",
//             "secondaryStat":0
//         },
//         {
//             "arc__failed": 0.4,
//             "arc__passed": 0.6,
//             "detail__zone": "load",
//             "id": "3",
//             "subTitle": "instance:#4",
//             "title": "node3",
//             "mainState":"Running",
//             "secondaryStat":1
//         }
//     ]
// }"

} // namespace cubenet
