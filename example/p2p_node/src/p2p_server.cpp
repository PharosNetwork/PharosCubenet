// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "example/p2p_node/include/p2p_server.h"

#include <algorithm>
#include <sstream>
#include <nlohmann/json.hpp>

#include "include/cubenet/http_proxy/cube_http_module.h"
#include "include/cubenet/http_proxy/cube_http_module_config.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "include/cubenet/light_network/light_network.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

ServerImpl::ServerImpl() : inited_(false) {
    p2p_command_ = std::make_shared<P2PCommand>(cmd_callbacks_, network_map_, lightnet_map_);
    cube_performance_ = std::make_shared<CubePerformance>(cmd_callbacks_, network_map_);
    p2p_http_ = std::make_shared<CubeHttpModule>();
}

ServerImpl::~ServerImpl() {
    if (p2p_command_) {
        p2p_command_.reset();
    }

    if (cube_performance_) {
        cube_performance_.reset();
    }

    if (p2p_http_) {
        p2p_http_->Stop();
        p2p_http_.reset();
    }
}

bool ServerImpl::IsInited() {
    return inited_.load();
}

bool ServerImpl::Initialize(bp::ptree& admin_root) {
    p2p_http_->RegisterHandler(
        std::bind(&ServerImpl::HandleHttpRequest, this, std::placeholders::_1, std::placeholders::_2),
        std::bind(&ServerImpl::HandleHttpsRequest, this, std::placeholders::_1, std::placeholders::_2));

    // parse http_server config
    auto op_http_servers_root = admin_root.get_child_optional("http_server");
    if (!op_http_servers_root) {
        return true;
    }
    auto http_servers_root = op_http_servers_root.get();
    CUBE_LOG_DEBUG("get http_servers_root success.");
    HttpProxyServerInfos proxy_servers_conf;
    for (auto it = http_servers_root.begin(); it != http_servers_root.end(); ++it) {
        auto http_server_item_root = it->second;
        HttpProxyServerInfo http_server_info_conf;
        auto op_status = http_server_item_root.get_optional<bool>("status");
        if (!op_status || !op_status.get()) {
            // not exist status or status==false
            continue;
        }
        // required
        auto op_server_ip = http_server_item_root.get_optional<std::string>("server_ip");
        if (!op_server_ip) {
            CUBE_LOG_ERROR("parse config failed, invalid server_ip");
            return false;
        }
        http_server_info_conf.server_ip_ = op_server_ip.get();
        // required
        auto op_server_port = http_server_item_root.get_optional<uint16_t>("framework_server_port");
        if (!op_server_port) {
            CUBE_LOG_ERROR("parse config faileds, invalid framework_server_port");
            return false;
        }
        http_server_info_conf.server_port_ = op_server_port.get();

        // optional for http; required for https
        auto op_server_cert = http_server_item_root.get_optional<std::string>("server_cert");
        if (op_server_cert) {
            http_server_info_conf.server_cert_ = op_server_cert.get();
            http_server_info_conf.protocol_ = HTTPS_PROTOCOL;
        }

        CUBE_LOG_DEBUG("get server_cert success.");

        // optional for http; required for https
        auto op_server_key = http_server_item_root.get_optional<std::string>("server_key");
        if (op_server_key) {
            http_server_info_conf.server_key_ = op_server_key.get();
        }

        CUBE_LOG_DEBUG("get server_key success.");

        // add to vector
        proxy_servers_conf.proxy_servers_.push_back(http_server_info_conf);
        CUBE_LOG_INFO(
            "parse http_servers config ok, add http_server server_ip:%s "
            "server_port:%u server_cert:%s server_key:%s",
            http_server_info_conf.server_ip_.c_str(),
            http_server_info_conf.server_port_,
            http_server_info_conf.server_cert_.c_str(),
            http_server_info_conf.server_key_.c_str());
    }  // end if (auto it = http_servers_root.begin()...)

    auto op_cube_data_root = admin_root.get_child_optional("cube_data_server");
    do {
        if (!op_cube_data_root) {
            break;
        }
        auto cube_data_root = op_cube_data_root.get();
        bool cube_data_status = false;
        if (cube_data_root.get_optional<bool>("status")) {
            cube_data_status = cube_data_root.get<bool>("status");
        }
        if (!cube_data_status) {
            break;
        }
        if (!cube_data_root.get_optional<std::string>("ip")) {
            break;
        }
        std::string ip = cube_data_root.get<std::string>("ip");

        if (!cube_data_root.get_optional<uint16_t>("port")) {
            break;
        }

        uint16_t port = cube_data_root.get<uint16_t>("port");
        SetCubeDataEndpoint(ip.append(":").append(std::to_string(port)));
        cube_data_thread_group_ = std::make_shared<IoCtxThreadGroup>();
        if (!cube_data_thread_group_->Initialize("cube_data", 1)) {
            CUBE_LOG_ERROR("cube admin cube_data initialize failed cause thread group init failed.");
            return false;
        }
        // init cube data http client
        cube_data_client_ = std::make_shared<HttpClient>(GetCubeDataEndpoint());
        cube_data_client_->io_service = cube_data_thread_group_->GetIoContext();

    } while (0);

    if (proxy_servers_conf.proxy_servers_.size() > 0) {
        p2p_http_->Initialize(proxy_servers_conf);
        if (!p2p_http_->Start()) {
            CUBE_LOG_ERROR("p2p http start error.");
            return false;
        }
    }
    p2p_command_->Initialize();
    cube_performance_->Initialize();
    CUBE_LOG_INFO("ServerImpl Initialize successfully");
    inited_.store(true);

    return true;
}

bool ServerImpl::Startup() {
    if (!inited_.load()) {
        return false;
    }

    p2p_command_->Startup();
    if (cube_data_thread_group_) {
        if (!cube_data_thread_group_->Startup()) {
            CUBE_LOG_WARN("P2P server start up failed");
            return false;
        }
    }
    cube_performance_->Startup();

    auto node_info_path = std::string("../conf/chain_data.json");
    if (FileExists(node_info_path)) {
        const std::string default_file_path = "../conf/default.conf";
        auto p2p_network_name = std::string(DEFAULT_P2P_NETWORK_NAME);
        p2p_command_->TestInitializeWithContentLikeChain(p2p_network_name, default_file_path, std::string(""));
        p2p_command_->TestStartUpLikeChain(p2p_network_name);
    }

    return true;
}

bool ServerImpl::Shutdown() {
    if (!inited_.load()) {
        return false;
    }

    p2p_command_->Shutdown();
    if (cube_data_thread_group_) {
        cube_data_thread_group_->Shutdown();
    }
    cube_performance_->Shutdown();
    return true;
}

CubePerformancePtr ServerImpl::GetCubePerformance() const {
    return cube_performance_;
}

P2PCommandPtr ServerImpl::GetP2PCommand() const {
    return p2p_command_;
}

void ServerImpl::HandleHttpRequest(SvrResponsePtr res, SvrRequestPtr req) {
    CUBE_LOG_INFO("http request come, http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(),
                  req->path.c_str(),
                  req->method.c_str(),
                  req->query_string.c_str(),
                  req->content.size());
    CUBE_LOG_INFO("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& item : req_headers) {
        CUBE_LOG_INFO("%s:%s", item.first.c_str(), item.second.c_str());
    }
    if (req->content.size() > 256) {
        CUBE_LOG_DEBUG("http request body:%s", req->content.string().c_str());
    } else {
        CUBE_LOG_DEBUG("http request body:%s", req->content.string().c_str());
    }

    if (std::regex_match(req->path, std::regex("^/api/command"))) {
        ProcessCommandRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/performance"))) {
        PerformanceRequest(req, res);
    } else {
        std::string res_data;
        CUBE_LOG_DEBUG("defalt res data:%s", res_data.c_str());
        SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
        CaseInsensitiveMultimap header;
        header.insert(std::make_pair("Content-Type", "application/json"));
        res->write(status_code, res_data, header);
    }
    return;
}

void ServerImpl::HandleHttpsRequest(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_INFO("https request come, https:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(),
                  req->path.c_str(),
                  req->method.c_str(),
                  req->query_string.c_str(),
                  req->content.size());
    CUBE_LOG_INFO("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& item : req_headers) {
        CUBE_LOG_INFO("%s:%s", item.first.c_str(), item.second.c_str());
    }
    if (req->content.size() > 256) {
        CUBE_LOG_DEBUG("https request body:%s", req->content.string().c_str());
    } else {
        CUBE_LOG_DEBUG("https request body:%s", req->content.string().c_str());
    }
    if (std::regex_match(req->path, std::regex("^/api/command"))) {
        SProcessCommandRequest(req, res);
    } else {
        std::string res_data;
        CUBE_LOG_DEBUG("defalt res data:%s", res_data.c_str());
        SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
        CaseInsensitiveMultimap header;
        header.insert(std::make_pair("Content-Type", "application/json"));
        res->write(status_code, res_data, header);
    }
    return;
}

bool ServerImpl::PerformanceRequest(SvrRequestPtr req, SvrResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(),
                  req->path.c_str(),
                  req->method.c_str(),
                  req->query_string.c_str(),
                  req->content.size());
    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req->content.string();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);
        bp::ptree res_root;
        bool status = cube_performance_->RunCommand(req_root, res_root);
        if (!status) {
            res->write(SimpleWeb::StatusCode::client_error_bad_request);
            return false;
        }

        std::stringstream ss_res;
        try {
            bp::write_json<bp::ptree>(ss_res, res_root);
        } catch (const std::exception& e) {
            CUBE_LOG_WARN("write_json exception, error:%s", e.what());
            res->write(SimpleWeb::StatusCode::server_error_internal_server_error);
            return false;
        }
        SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
        CaseInsensitiveMultimap header;
        header.insert(std::make_pair("Content-Type", "application/json"));
        res->write(status_code, ss_res.str(), header);
        return true;
    } catch (...) {
        CUBE_LOG_ERROR("http request failed, parse http body failed");
        res->write(SimpleWeb::StatusCode::client_error_bad_request);
        return false;
    }
}

bool ServerImpl::ProcessCommandRequest(SvrRequestPtr req, SvrResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(),
                  req->path.c_str(),
                  req->method.c_str(),
                  req->query_string.c_str(),
                  req->content.size());
    try {
        bp::ptree req_root;
        std::stringstream ss;
        CUBE_LOG_INFO("000");
        ss << req->content.string();
        CUBE_LOG_INFO("111");
        bp::read_json<boost::property_tree::ptree>(ss, req_root);
        CUBE_LOG_INFO("222");

        bp::ptree res_root;
        for (const auto& pair : network_map_) {
            std::cout << pair.first << std::endl;
        }
        bool status = p2p_command_->RunCommand(req_root, res_root);
        for (const auto& pair : network_map_) {
            std::cout << pair.first << std::endl;
        }
        if (!status) {
            res->write(SimpleWeb::StatusCode::client_error_bad_request);
            return false;
        }

        std::stringstream ss_res;
        try {
            bp::write_json<bp::ptree>(ss_res, res_root);
        } catch (const std::exception& e) {
            CUBE_LOG_WARN("write_json exception, error:%s", e.what());
            res->write(SimpleWeb::StatusCode::server_error_internal_server_error);
            return false;
        }

        SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
        CaseInsensitiveMultimap header;
        header.insert(std::make_pair("Content-Type", "application/json"));
        res->write(status_code, ss_res.str(), header);
        return true;
    } catch (...) {
        CUBE_LOG_ERROR("http request failed, parse http body failed");
        res->write(SimpleWeb::StatusCode::client_error_bad_request);
        return false;
    }
}

bool ServerImpl::SProcessCommandRequest(SvrsRequestPtr req, SvrsResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(),
                  req->path.c_str(),
                  req->method.c_str(),
                  req->query_string.c_str(),
                  req->content.size());
    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req->content.string();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);

        bp::ptree res_root;
        bool status = p2p_command_->RunCommand(req_root, res_root);
        if (!status) {
            res->write(SimpleWeb::StatusCode::client_error_bad_request);
            return false;
        }

        std::stringstream ss_res;
        try {
            bp::write_json<bp::ptree>(ss_res, res_root);
        } catch (const std::exception& e) {
            CUBE_LOG_WARN("write_json exception, error:%s", e.what());
            res->write(SimpleWeb::StatusCode::server_error_internal_server_error);
            return false;
        }

        SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
        CaseInsensitiveMultimap header;
        header.insert(std::make_pair("Content-Type", "application/json"));
        res->write(status_code, ss_res.str(), header);
        return true;
    } catch (...) {
        CUBE_LOG_ERROR("http request failed, parse http body failed");
        res->write(SimpleWeb::StatusCode::client_error_bad_request);
        return false;
    }
}

std::map<std::string, std::string> ServerImpl::parse_query_string(const std::string& query) {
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

void ServerImpl::SetJobName(const std::string& job_name) {
    job_name_ = job_name;
}

std::string ServerImpl::GetJobName() const {
    return job_name_;
}

void ServerImpl::SetCubeDataEndpoint(const std::string& ep) {
    cube_data_endpoint_ = ep;
    CUBE_LOG_INFO("set CubeData endpoint:%s", ep.c_str());
}

std::string ServerImpl::GetCubeDataEndpoint() const {
    return cube_data_endpoint_;
}

}  // namespace cubenet
