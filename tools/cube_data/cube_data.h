// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <boost/serialization/singleton.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/http_proxy/cube_http_module.h"
#include "tools/cube_data/node_graph.h"

namespace bp = boost::property_tree;

namespace cubenet {

struct HttpPostRes {
    HttpPostRes(int8_t code, const std::string& msg) :
        code_(code), message_(msg) {
    }
    bp::ptree ToJson() {
        bp::ptree root;
        root.put("code", code_);
        root.put("message", message_);
        return root;
    }
    uint8_t code_{0}; // 0:success, -1:failed
    std::string message_;
};
class CubeData : public boost::serialization::singleton<CubeData> {
public:
    CubeData();
    virtual ~CubeData();

public:
    bool Initialize(bp::ptree& admin_root);
    bool StartUp();
    void Stop();
    bool HandleHttpRequest(SvrResponsePtr res, SvrRequestPtr req);
    bool ProcessCubeDataRequest(SvrRequestPtr req, SvrResponsePtr res);
    bool ProcessGraphRequest(SvrRequestPtr req, SvrResponsePtr res);
private:
    std::map<std::string, std::string> parse_query_string(const std::string& query);

private:
    std::shared_ptr<CubeHttpModule> cube_http_{ nullptr };
    std::shared_ptr<NodeGraph> node_graph_{ nullptr };
    HttpProxyServerInfos http_proxy_server_infos_;
};

}  // namespace cubenet
