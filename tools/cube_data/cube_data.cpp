// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <regex>
#include "tools/cube_data/cube_data.h"
#include "tools/cube_data/log/logging.h"

using namespace cube_data;
namespace cubenet {
CubeData::CubeData() {
    cube_http_ = std::make_shared<CubeHttpModule>();
    node_graph_ = std::make_shared<NodeGraph>();
}

CubeData::~CubeData() {
    if (node_graph_) {
        node_graph_.reset();
        node_graph_ = nullptr;
    }
    if (cube_http_) {
        cube_http_->Stop();
        cube_http_.reset();
        cube_http_ = nullptr;
    }
}

bool CubeData::Initialize(bp::ptree& root) {
    cube_http_->RegisterHandler(std::bind(&CubeData::HandleHttpRequest, this,
                                          std::placeholders::_1, std::placeholders::_2),
                                nullptr);

    // parse http_server config
    auto op_http_servers_root = root.get_child_optional("http_server");
    if (!op_http_servers_root) {
        LOG_ERROR("parse config failed. invalid http_server");
        return true;
    }
    auto http_server_item_root = op_http_servers_root.get();

    HttpProxyServerInfo http_server_info_conf;

    // required
    auto op_server_ip = http_server_item_root.get_optional<std::string>("server_ip");
    if (!op_server_ip) {
        LOG_ERROR("parse config failed, invalid server_ip");
        return false;
    }
    http_server_info_conf.server_ip_ = op_server_ip.get();

    // required
    auto op_server_port = http_server_item_root.get_optional<uint16_t>("server_port");
    if (!op_server_port) {
        LOG_ERROR("parse config faileds, invalid server_port");
        return false;
    }
    http_server_info_conf.server_port_ = op_server_port.get();

    // add to vector
    http_proxy_server_infos_.proxy_servers_.push_back(http_server_info_conf);
    LOG_INFO("parse http_servers config ok. add http_server : %s", http_server_info_conf.ToString().c_str());

    LOG_INFO("CubeData Initialize successfully");
    return true;
}

bool CubeData::StartUp() {
    LOG_INFO("CubeData StartUp");
    if (http_proxy_server_infos_.proxy_servers_.size() > 0) {
        cube_http_->Initialize(http_proxy_server_infos_);
        if (!cube_http_->Start()) {
            LOG_ERROR("CubeData StartUp failed");
            return false;
        }
    }
    return true;
}

void CubeData::Stop() {
    LOG_INFO("CubeData stop...");
    if (node_graph_) {
        node_graph_.reset();
        node_graph_ = nullptr;
    }
    if (cube_http_) {
        cube_http_->Stop();
        cube_http_.reset();
        cube_http_ = nullptr;
    }
}

bool CubeData::HandleHttpRequest(SvrResponsePtr res, SvrRequestPtr req) {
    LOG_INFO("http request come, http:%s path:%s method:%s query_string:%s\n content_size:%u",
             req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
             req->query_string.c_str(), req->content.size());
    LOG_INFO("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& item : req_headers) {
        LOG_INFO("%s:%s", item.first.c_str(), item.second.c_str());
    }
    if (req->content.size() > 256) {
        LOG_DEBUG("http request body:%s", req->content.string().substr(0, 256).c_str());
    } else {
        LOG_DEBUG("http request body:%s", req->content.string().c_str());
    }
    if (std::regex_match(req->path, std::regex("^/api/cubedata/.*"))) {
        return ProcessCubeDataRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/graph/.*"))) {
        return ProcessGraphRequest(req, res);
    } else {
        std::string res_data;
        LOG_DEBUG("default res data:%s", res_data.c_str());
        SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
        CaseInsensitiveMultimap header;
        header.insert(std::make_pair("Content-Type", "application/json"));
        res->write(status_code, res_data, header);
    }
    return true;
}

bool CubeData::ProcessCubeDataRequest(SvrRequestPtr req, SvrResponsePtr res) {
    LOG_INFO("http request come, http:%s path:%s method:%s query_string:%s\n content_size:%u",
             req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
             req->query_string.c_str(), req->content.size());
    auto query_params = parse_query_string(req->query_string);
    std::string res_data;
    do {
        if (req->method == "POST") {
            bp::ptree res_root;
            if (req->path == "/api/cubedata/nodegraph") {
                // parse query string
                // -- parse nodegraph type
                auto it = query_params.find("type");
                if (it == query_params.end()) {
                    LOG_ERROR("invalid api type");
                    HttpPostRes res(-1, "invalid type");
                    res_root = res.ToJson();
                    break;
                }
                NGType type = NGType::NGInvalid;
                try {
                    type = (NGType)std::stoi(it->second);
                } catch (...) {
                    HttpPostRes res(-1, "invalid type overlimit");
                    res_root = res.ToJson();
                    break;
                }
                // -- parse operation type
                auto it2 = query_params.find("op");
                if (it2 == query_params.end()) {
                    LOG_ERROR("invalid api op");
                    HttpPostRes res(-1, "invalid op");
                    res_root = res.ToJson();
                    break;
                }
                std::string op = it2->second;
                // -- parse job_name
                std::string job_name;
                auto it3 = query_params.find("job_name");
                if (it3 != query_params.end()) {
                    job_name = it3->second;
                }

                // parse content
                std::stringstream ss(req->content.string());
                bp::ptree root;
                bp::read_json<boost::property_tree::ptree>(ss, root);
                if (op == "addnodes") {
                    try {
                        for (boost::property_tree::ptree::value_type& e : root.get_child("nodes")) {
                            NGNode node;
                            node.FromJson(e.second);
                            node_graph_->AddNGNode(type, node);
                        }
                    } catch (const std::exception& e) {
                        HttpPostRes res(-1, e.what());
                        res_root = res.ToJson();
                        break;
                    }
                } else if (op == "delnodes") {
                    auto nodes_root_op = root.get_child_optional("nodes");
                    if (!nodes_root_op) {
                        LOG_WARN("content json has no 'nodes'");
                        HttpPostRes res(-1, "content json has no 'nodes'");
                        res_root = res.ToJson();
                        break;
                    }
                    for (auto &e_id : nodes_root_op.get()) {
                        std::string id = e_id.second.get<std::string>("");
                        node_graph_->RemoveNGNode(type, id);
                    }
                } else if (op == "addedges") {
                    try {
                        for (boost::property_tree::ptree::value_type& e : root.get_child("edges")) {
                            NGEdge edge;
                            edge.FromJson(e.second);
                            node_graph_->AddNGEdge(type, edge);
                        }
                    } catch (const std::exception& e) {
                        HttpPostRes res(-1, e.what());
                        res_root = res.ToJson();
                        break;
                    }
                } else if (op == "deledges") {
                    auto edges_root_op = root.get_child_optional("edges");
                    if (!edges_root_op) {
                        LOG_WARN("content json has no 'edges'");
                        HttpPostRes res(-1, "content json has no 'edges'");
                        res_root = res.ToJson();
                        break;
                    }
                    for (auto& e_id : edges_root_op.get()) {
                        auto id = e_id.second.get<std::string>("");
                        node_graph_->RemoveNGEdge(type, id);
                    }
                } else if (op == "clearnodes") {
                    // unsupport
                } else if (op == "clearedges") {
                    // unsupport
                } else {
                    LOG_ERROR("unkown op:%s", op.c_str());
                    HttpPostRes res(-1, "unknown op");
                    res_root = res.ToJson();
                    break;
                }
                HttpPostRes res(0, "success");
                res_root = res.ToJson();
            } else {
                // other query path. such as "api/cubedata/routetable", etc
            }
            std::ostringstream os;
            boost::property_tree::write_json(os, res_root, false);
            res_data = os.str();
        } else if (req->method == "GET") {
            break;
        }
    } while (0);
    // return result
    LOG_DEBUG("res data: %s", res_data.c_str());
    SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
    CaseInsensitiveMultimap header;
    header.insert(std::make_pair("Content-Type", "application/json"));
    res->write(status_code, res_data, header);
    return true;
}

bool CubeData::ProcessGraphRequest(SvrRequestPtr req, SvrResponsePtr res) {
    LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
             req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
             req->query_string.c_str(), req->content.size());
    LOG_INFO("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& item : req_headers) {
        LOG_INFO("%s:%s", item.first.c_str(), item.second.c_str());
    }

    std::string res_data;
    if (req->path == "/api/graph/fields") {
        res_data = node_graph_->GetNodeGraphFieldsJsonStr();
    } else if (req->path == "/api/graph/data") {
        NGType t = NGType::NGInvalid;
        // parse query_string to get data type
        auto query_params = parse_query_string(req->query_string);
        auto it = query_params.find("type");
        if (it != query_params.end()) {
            try {
                t = (NGType)std::stoi(it->second);
            } catch (...) {
            }
        }
        auto root_data = node_graph_->GetNodeGraphData(t);
        std::ostringstream os;
        boost::property_tree::write_json(os, root_data, false);
        res_data = os.str();
    } else if (req->path == "/api/health") {
        res_data = "";
    }
    LOG_DEBUG("res data:%s", res_data.c_str());

    SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
    CaseInsensitiveMultimap header;
    header.insert(std::make_pair("Content-Type", "application/json"));
    res->write(status_code, res_data, header);

    return true;
}

std::map<std::string, std::string> CubeData::parse_query_string(const std::string& query) {
    std::map<std::string, std::string> params;
    std::string key, value;
    std::stringstream ss(query);
    while (getline(ss, key, '&')) {
        auto pos = key.find('=');
        if (pos != std::string::npos) {
            value = key.substr(pos + 1);
            key = key.substr(0, pos);
            params[key] = value;
        }
    }
    return params;
}

}  // namespace cubenet
