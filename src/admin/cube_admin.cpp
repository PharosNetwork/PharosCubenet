// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/admin/cube_admin.h"

#include <algorithm>
#include <sstream>

#include "include/cubenet/http_proxy/cube_http_module.h"
#include "include/cubenet/http_proxy/cube_http_module_config.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

CubeAdminImpl::CubeAdminImpl() : inited_(false) {
    cube_firewall_ = std::make_shared<CubeFirewall>();
    cube_alarm_ = std::make_shared<CubeAlarmCenter>();
    cube_query_ = std::make_shared<CubeQuery>(cube_alarm_);
    cube_command_ = std::make_shared<CubeCommand>();
    cube_http_ = std::make_shared<CubeHttpModule>();
    node_graph_ = std::make_shared<NodeGraph>();
}

CubeAdminImpl::~CubeAdminImpl() {
    if (cube_firewall_) {
        cube_firewall_.reset();
    }

    if (cube_query_) {
        cube_query_.reset();
    }

    if (cube_command_) {
        cube_command_.reset();
    }

    if (cube_alarm_) {
        cube_alarm_.reset();
    }

    if (node_graph_) {
        node_graph_.reset();
    }

    if (cube_http_) {
        cube_http_->Stop();
        cube_http_.reset();
    }
}

bool CubeAdminImpl::IsInited() {
    return inited_.load();
}

bool CubeAdminImpl::Initialize(const AdminOptions& admin_options, const P2pNetworkImplPtr& p2p_net) {
    if (inited_.load()) {
        // usually happens when unittest
        return true;
    }
    admin_options_ = admin_options;

    cube_http_->RegisterHandler(std::bind(&CubeAdminImpl::HandleHttpRequest, this,
                                          std::placeholders::_1, std::placeholders::_2),
                                std::bind(&CubeAdminImpl::HandleHttpsRequest, this,
                                          std::placeholders::_1, std::placeholders::_2));

    cube_command_->SetPermitRemoteDebug(admin_options_.permit_remote_debug_);
    CUBE_LOG_INFO("permit_remote_debug: %s", admin_options_.permit_remote_debug_ ? "true" : "false");

    cube_command_->SetPermitRemoteQuery(admin_options_.permit_remote_query_);
    CUBE_LOG_INFO("permit_remote_query: %s", admin_options_.permit_remote_query_ ? "true" : "false");

    HttpProxyServerInfos proxy_servers_conf;
    for (const auto& item : admin_options_.http_server_) {
        HttpProxyServerInfo http_server_info_conf;
        if (!item.status_) {
            continue;
        }
        http_server_info_conf.server_ip_ = item.server_ip_;
        http_server_info_conf.server_port_ = item.server_port_;
        http_server_info_conf.server_cert_ = item.server_cert_;
        http_server_info_conf.protocol_ = item.protocol_;
        http_server_info_conf.server_key_ = item.server_key_;
        // add to vector
        proxy_servers_conf.proxy_servers_.push_back(http_server_info_conf);

        CUBE_LOG_INFO(
            "parse http_servers config ok, add http_server server_ip:%s "
            "server_port:%u server_cert:%s server_key:%s",
            http_server_info_conf.server_ip_.c_str(), http_server_info_conf.server_port_,
            http_server_info_conf.server_cert_.c_str(), http_server_info_conf.server_key_.c_str());
    } // end for (const auto& item : admin_options_.http_server_)

    do {
        // cube_data_server
        if (!admin_options_.cube_data_server_.status_) {
            break;
        }
        auto ip = admin_options_.cube_data_server_.server_ip_;
        uint16_t port = admin_options_.cube_data_server_.server_port_;
        SetCubeDataEndpoint(ip.append(":").append(std::to_string(port)));
        cube_data_thread_group_ = std::make_shared<IoCtxThreadGroup>();
        if (!cube_data_thread_group_->Initialize("cube_data", 1)) {
            CUBE_LOG_ERROR(
                "cube admin cube_data initialize failed cause thread group init failed.");
            return false;
        }
        // init cube data http client
        cube_data_client_ = std::make_shared<HttpClient>(GetCubeDataEndpoint());
        cube_data_client_->io_service = cube_data_thread_group_->GetIoContext();
    } while (0);

    if (proxy_servers_conf.proxy_servers_.size() > 0) {
        cube_http_->Initialize(proxy_servers_conf);
        if (!cube_http_->Start()) {
            CUBE_LOG_ERROR("cube_http_ start error!");
            return false;
        }
    }

    p2p_net_ = p2p_net;
    cube_query_->Initialize(p2p_net);
    cube_command_->Initialize(p2p_net);
    CUBE_LOG_INFO("CubeAdminImpl Initialize successfully");
    inited_.store(true);
    return true;
}

bool CubeAdminImpl::Startup() {
    if (!inited_.load()) {
        CUBE_LOG_WARN("inited_ is false!");
        return false;
    }

    cube_query_->Startup();
    cube_command_->Startup();
    if (cube_data_thread_group_) {
        if (!cube_data_thread_group_->Startup()) {
            CUBE_LOG_WARN("CubeAdmin cube_data start up failed");
            return false;
        }
    }
    return true;
}

bool CubeAdminImpl::Shutdown() {
    CUBE_LOG_INFO("CubeAdmin Shutdown ~~~");
    if (!inited_.load()) {
        CUBE_LOG_INFO("inited_ is false.");
        return false;
    }
    inited_.store(false);

    if (cube_query_) {
        cube_query_->Shutdown();
    }
    if (cube_command_) {
        cube_command_->Shutdown();
    }
    if (cube_data_thread_group_) {
        cube_data_thread_group_->Shutdown();
    }


    if (cube_http_) {
        CUBE_LOG_INFO("cube_http_ stop ...");
        cube_http_->Stop();
        cube_http_.reset();
    } else {
        CUBE_LOG_INFO("cube_http_ is not initialized.");
    }

    return true;
}

CubeFirewallPtr CubeAdminImpl::GetCubeFirewall() const { return cube_firewall_; }

CubeQueryPtr CubeAdminImpl::GetCubeQuery() const { return cube_query_; }

CubeCommandPtr CubeAdminImpl::GetCubeCommand() const { return cube_command_; }

CubeAlarmCenterPtr CubeAdminImpl::GetCubeAlarmCenter() const { return cube_alarm_; }

NodeGraphPtr CubeAdminImpl::GetNodeGraphPtr() const { return node_graph_; }

void CubeAdminImpl::HandleHttpRequest(SvrResponsePtr res, SvrRequestPtr req) {
    CUBE_LOG_INFO("http request come, http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());
    CUBE_LOG_INFO("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& item : req_headers) {
        CUBE_LOG_INFO("%s:%s", item.first.c_str(), item.second.c_str());
    }
    if (req->content.size() > 256) {
        CUBE_LOG_DEBUG("http request body:%s", req->content.string().substr(0, 256).c_str());
    } else {
        CUBE_LOG_DEBUG("http request body:%s", req->content.string().c_str());
    }

    if (std::regex_match(req->path, std::regex("^/api/ping"))) {
        ProcessPingRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/admin"))) {
        ProcessAdminRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/query"))) {
        ProcessQueryRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/command"))) {
        ProcessCommandRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/graph/.*"))) {
        ProcessGraphRequest(req, res);
    }
    return;
}

void CubeAdminImpl::HandleHttpsRequest(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_INFO(
        "https request come, https:%s path:%s method:%s query_string:%s\n content_size:%u",
        req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
        req->query_string.c_str(), req->content.size());
    CUBE_LOG_INFO("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& item : req_headers) {
        CUBE_LOG_INFO("%s:%s", item.first.c_str(), item.second.c_str());
    }
    if (req->content.size() > 256) {
        CUBE_LOG_DEBUG("https request body:%s", req->content.string().substr(0, 256).c_str());
    } else {
        CUBE_LOG_DEBUG("https request body:%s", req->content.string().c_str());
    }
    if (std::regex_match(req->path, std::regex("^/api/ping"))) {
        SProcessPingRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/admin"))) {
        SProcessAdminRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/query"))) {
        SProcessQueryRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/command"))) {
        SProcessCommandRequest(req, res);
    } else if (std::regex_match(req->path, std::regex("^/api/graph/.*"))) {
        SProcessGraphRequest(req, res);
    }

    return;
}

bool CubeAdminImpl::ProcessPingRequest(SvrRequestPtr req, SvrResponsePtr res) {
    auto ping1 = cube_query_->TestWorkingOk();
    auto ping2 = cube_command_->TestWorkingOk();
    auto ping = ping1 && ping2;

    bp::ptree res_root;
    bp::ptree response_root;
    if (ping) {
        response_root.put("status", "ok");
        response_root.put("info", "");
    } else {
        response_root.put("status", "error");
        response_root.put("info", "something goes wrong, cube admin not ready");
    }
    res_root.put_child("response", response_root);

    std::stringstream ss_res;
    try {
        bp::write_json<bp::ptree>(ss_res, res_root);
    } catch (const std::exception& e) {
        CUBE_LOG_WARN("write_json exception, error:%s", e.what());
        res->write(SimpleWeb::StatusCode::server_error_internal_server_error);
        return false;
    }

    CaseInsensitiveMultimap header;
    header.insert(std::make_pair("Content-Type", "application/json"));

    SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
    res->write(status_code, ss_res.str(), header);
    return true;
}

bool CubeAdminImpl::SProcessPingRequest(SvrsRequestPtr req, SvrsResponsePtr res) {
    auto ping1 = cube_query_->TestWorkingOk();
    auto ping2 = cube_command_->TestWorkingOk();
    auto ping = ping1 && ping2;

    bp::ptree res_root;
    bp::ptree response_root;
    if (ping) {
        response_root.put("status", "ok");
        response_root.put("info", "");
    } else {
        response_root.put("status", "error");
        response_root.put("info", "something goes wrong, cube admin not ready");
    }
    res_root.put_child("response", response_root);

    std::stringstream ss_res;
    try {
        bp::write_json<bp::ptree>(ss_res, res_root);
    } catch (const std::exception& e) {
        CUBE_LOG_WARN("write_json exception, error:%s", e.what());
        res->write(SimpleWeb::StatusCode::server_error_internal_server_error);
        return false;
    }

    CaseInsensitiveMultimap header;
    header.insert(std::make_pair("Content-Type", "application/json"));

    SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
    res->write(status_code, ss_res.str(), header);
    return true;
}

/*
// request
{
  "request": {
    "command": "ModifyConfig",
    "args": {
      "arga": "xxx",
      "argb": "xxx"
    },
    "argsobj": {}
  }
}

// response
{
    "response": {
        "status": "ok/error",
        "info": None
    }
}
*/
bool CubeAdminImpl::ProcessAdminRequest(SvrRequestPtr req, SvrResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());

    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req->content.string();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);

        bp::ptree res_root;
        bool status = RunCommand(req_root, res_root);
        if (!status) {
            CUBE_LOG_ERROR("RunCommand Error!");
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

bool CubeAdminImpl::SProcessAdminRequest(SvrsRequestPtr req, SvrsResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());

    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req->content.string();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);

        bp::ptree res_root;
        bool status = RunCommand(req_root, res_root);
        if (!status) {
            CUBE_LOG_WARN("RunCommand Error!");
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

bool CubeAdminImpl::ProcessQueryRequest(SvrRequestPtr req, SvrResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());
    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req->content.string();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);

        bp::ptree res_root;
        bool status = cube_query_->RunCommand(req_root, res_root);
        if (!status) {
            CUBE_LOG_WARN("RunCommand Error!");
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

bool CubeAdminImpl::SProcessQueryRequest(SvrsRequestPtr req, SvrsResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());
    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req->content.string();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);

        bp::ptree res_root;
        bool status = cube_query_->RunCommand(req_root, res_root);
        if (!status) {
            CUBE_LOG_WARN("RunCommand Error!");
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

/*
// request
{
  "request": {
    "command": "TestUnicastBandwithSync",
    "args": {
      "arga": "xxx",
      "argb": "xxx"
    }
  }
}

// response
{
    "response": {
        "status": "ok/error",
        "info": None
    }
}
*/
bool CubeAdminImpl::ProcessCommandRequest(SvrRequestPtr req, SvrResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());
    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req->content.string();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);

        bp::ptree res_root;
        bool status = cube_command_->RunCommand(req_root, res_root);
        if (!status) {
            CUBE_LOG_WARN("RunCommand Error!");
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

bool CubeAdminImpl::SProcessCommandRequest(SvrsRequestPtr req, SvrsResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());
    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req->content.string();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);

        bp::ptree res_root;
        bool status = cube_command_->RunCommand(req_root, res_root);
        if (!status) {
            CUBE_LOG_WARN("RunCommand Error!");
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

bool CubeAdminImpl::ProcessGraphRequest(SvrRequestPtr req, SvrResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());
    CUBE_LOG_INFO("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;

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
    }

    CUBE_LOG_DEBUG("cube_alarm data:%s", res_data.c_str());

    SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
    CaseInsensitiveMultimap header;
    header.insert(std::make_pair("Content-Type", "application/json"));
    res->write(status_code, res_data, header);

    return true;
}

bool CubeAdminImpl::SProcessGraphRequest(SvrsRequestPtr req, SvrsResponsePtr res) {
    CUBE_LOG_INFO("http:%s path:%s method:%s query_string:%s\n content_size:%u",
                  req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
                  req->query_string.c_str(), req->content.size());
    CUBE_LOG_INFO("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;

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
    CUBE_LOG_DEBUG("cube_alarm data:%s", res_data.c_str());

    SimpleWeb::StatusCode status_code = SimpleWeb::StatusCode::success_ok;
    CaseInsensitiveMultimap header;
    header.insert(std::make_pair("Content-Type", "application/json"));
    res->write(status_code, res_data, header);

    return true;
}
std::map<std::string, std::string> CubeAdminImpl::parse_query_string(const std::string& query) {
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

void CubeAdminImpl::SetJobName(const std::string& job_name) { job_name_ = job_name; }

std::string CubeAdminImpl::GetJobName() const { return job_name_; }

void CubeAdminImpl::SetCubeDataEndpoint(const std::string& ep) {
    cube_data_endpoint_ = ep;
    CUBE_LOG_INFO("set CubeData endpoint:%s", ep.c_str());
}

std::string CubeAdminImpl::GetCubeDataEndpoint() const { return cube_data_endpoint_; }

void CubeAdminImpl::AddNGNode(NGType type, const NGNode& node) {
    if (!cube_data_client_) {
        return;
    }

    CUBE_LOG_DEBUG("add NG node, type %u id %s", type, node.id_.c_str());
    node_graph_->AddNGNode(type, node);
    // async post to CubeData
    {
        // HttpClient client(GetCubeDataEndpoint());
        auto client = cube_data_client_;
        // construct content
        bp::ptree root, nodes_ele, node_ele;
        auto n = node;
        n.ToJson(node_ele);
        nodes_ele.push_back(std::make_pair("", node_ele));
        root.add_child("nodes", nodes_ele);
        std::ostringstream os;
        boost::property_tree::write_json(os, root, false);
        std::string json_string = os.str();
        std::string query_string =
            "type=" + std::to_string(type) + "&job_name=" + GetJobName() + "&op=addnodes";
        client->request(
            "POST", "/api/cubedata/nodegraph?" + query_string, json_string,
            [](std::shared_ptr<HttpClient::Response> response, const SimpleWeb::error_code& ec) {
                if (!ec) {
                    CUBE_LOG_INFO("Response content: %s", response->content.string());
                }
            });
        // client.io_service->run();
    }
}

void CubeAdminImpl::AddNGEdge(NGType type, const NGEdge& edge) {
    if (!cube_data_client_) {
        return;
    }

    // CUBE_LOG_DEBUG("add NG edge, type %u id %s", type, edge.id_.c_str());
    node_graph_->AddNGEdge(type, edge);
    // post to CubeData
    {
        // HttpClient client(GetCubeDataEndpoint());
        auto client = cube_data_client_;
        // construct content
        bp::ptree root, edges_ele, edge_ele;
        auto e = edge;
        e.ToJson(edge_ele);
        edges_ele.push_back(std::make_pair("", edge_ele));
        root.add_child("edges", edges_ele);
        std::ostringstream os;
        boost::property_tree::write_json(os, root, false);
        std::string json_string = os.str();
        std::string query_string =
            "type=" + std::to_string(type) + "&job_name=" + GetJobName() + "&op=addedges";
        client->request(
            "POST", "/api/cubedata/nodegraph?" + query_string, json_string,
            [](std::shared_ptr<HttpClient::Response> response, const SimpleWeb::error_code& ec) {
                if (!ec) {
                    CUBE_LOG_INFO("Response content: %s", response->content.string());
                }
            });
        // client.io_service->run();
    }
}

void CubeAdminImpl::ClearNGNodes(NGType type) {
    if (!cube_data_client_) {
        return;
    }

    CUBE_LOG_DEBUG("clear NG nodes. type %u", type);
    node_graph_->ClearNGNodes(type);
    // post to CubeData
    {
        // HttpClient client(GetCubeDataEndpoint());
        auto client = cube_data_client_;
        // construct content
        std::string json_string;
        std::string query_string =
            "type=" + std::to_string(type) + "&job_name=" + GetJobName() + "&op=clearnodes";
        client->request(
            "POST", "/api/cubedata/nodegraph?" + query_string, json_string,
            [](std::shared_ptr<HttpClient::Response> response, const SimpleWeb::error_code& ec) {
                if (!ec) {
                    CUBE_LOG_INFO("Response content: %s", response->content.string());
                }
            });
        // client.io_service->run();
    }
}

void CubeAdminImpl::ClearNGEdges(NGType type) {
    if (!cube_data_client_) {
        return;
    }

    CUBE_LOG_DEBUG("clear NG edges, type %u", type);
    node_graph_->ClearNGEdges(type);
    // post to CubeData
    {
        // HttpClient client(GetCubeDataEndpoint());
        auto client = cube_data_client_;
        // construct content
        std::string json_string;
        std::string query_string =
            "type=" + std::to_string(type) + "&job_name=" + GetJobName() + "&op=clearedges";
        client->request(
            "POST", "/api/cubedata/nodegraph?" + query_string, json_string,
            [](std::shared_ptr<HttpClient::Response> response, const SimpleWeb::error_code& ec) {
                if (!ec) {
                    CUBE_LOG_INFO("Response content: %s", response->content.string());
                }
            });
        // client.io_service->run();
    }
}

bool CubeAdminImpl::GetPermitRemoteQuery() {
    return cube_command_->GetPermitRemoteQuery();
}


bool CubeAdminImpl::GetPermitRemoteDebug() {
    return cube_command_->GetPermitRemoteDebug();
}

void CubeAdminImpl::RemoveNGNode(NGType type, const std::string& node_id) {
    if (!cube_data_client_) {
        return;
    }

    CUBE_LOG_DEBUG("remove NG node, type %u id %s", type, node_id.c_str());
    node_graph_->RemoveNGNode(type, node_id);
    // post to CubeData
    {
        // HttpClient client(GetCubeDataEndpoint());
        auto client = cube_data_client_;
        // construct content
        bp::ptree root, nodes_ele, id_ele;
        id_ele.put("", node_id);
        nodes_ele.push_back(std::make_pair("", id_ele));
        root.add_child("nodes", nodes_ele);

        std::ostringstream os;
        boost::property_tree::write_json(os, root, false);
        std::string json_string = os.str();
        std::string query_string =
            "type=" + std::to_string(type) + "&job_name=" + GetJobName() + "&op=removenodes";
        client->request(
            "POST", "/api/cubedata/nodegraph?" + query_string, json_string,
            [](std::shared_ptr<HttpClient::Response> response, const SimpleWeb::error_code& ec) {
                if (!ec) {
                    CUBE_LOG_INFO("Response content: %s", response->content.string());
                }
            });
        // client.io_service->run();
    }
}

void CubeAdminImpl::RemoveNGEdge(NGType type, const std::string& edge_id) {
    if (!cube_data_client_) {
        return;
    }

    CUBE_LOG_DEBUG("remove NG edge, type %u id %s", type, edge_id.c_str());
    node_graph_->RemoveNGEdge(type, edge_id);
    // post to CubeData
    {
        // HttpClient client(GetCubeDataEndpoint());
        auto client = cube_data_client_;
        // construct content
        bp::ptree root, edges_ele, id_ele;
        id_ele.put("", edge_id);
        edges_ele.push_back(std::make_pair("", id_ele));
        root.add_child("edges", edges_ele);

        std::ostringstream os;
        boost::property_tree::write_json(os, root, false);
        std::string json_string = os.str();
        std::string query_string =
            "type=" + std::to_string(type) + "&job_name=" + GetJobName() + "&op=removeedges";
        client->request(
            "POST", "/api/cubedata/nodegraph?" + query_string, json_string,
            [](std::shared_ptr<HttpClient::Response> response, const SimpleWeb::error_code& ec) {
                if (!ec) {
                    CUBE_LOG_INFO("Response content: %s", response->content.string());
                }
            });
        // client.io_service->run();
    }
}

// cubenet.p2p.connection_options.heartbeat_interval: 6000
// cubenet.p2p.connection_options.heartbeat_lost_count: 3
// cubenet.p2p.connection_options.connection_check_interval: 5000
// cubenet.p2p.connection_options.srtt_policy: 0
// cubenet.p2p.routing_options.findnode_interval: 3000
// cubenet.p2p.routing_options.pingnode_interval: 5000
// cubenet.p2p.routing_options.max_in_degree_nodes: 100
// cubenet.p2p.routing_options.max_out_degree_nodes: 100
// cubenet.p2p.broadcast_options.strategy: spt
bool CubeAdminImpl::ModifyConfig(const std::map<std::string, std::string>& new_config_map) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }
    auto cm_vec = p2p_net->connection_manager_wrapper_->GetAllConnectionManager();
    for (const auto& cm : cm_vec) {
        if (!cm->ModifyConfig(new_config_map)) {
            CUBE_LOG_ERROR("connection_manager modifyconfig failed");
            return false;
        }
    }

    auto transport_impl = p2p_net->connection_manager_wrapper_->GetTransport();
    if (!transport_impl->ModifyConfig(new_config_map)) {
        CUBE_LOG_ERROR("transport_impl modifyconfig failed");
        return false;
    }

    if (!p2p_net->gossip_->ModifyConfig(new_config_map)) {
        CUBE_LOG_ERROR("gossip modifyconfig failed");
        return false;
    }

    if (!cube_command_->ModifyConfig(new_config_map)) {
        CUBE_LOG_ERROR("cube command modifyconfig failed");
        return false;
    }

    if (auto p2p_net = p2p_net_.lock()) {
        if (!p2p_net->ModifyConfig(new_config_map)) {
            CUBE_LOG_ERROR("Failed to modify P2P network config");
            return false;
        }
    } else {
        CUBE_LOG_ERROR("P2P network is not available or has been destroyed");
        return false;
    }

    return true;
}

/*
// request
{
    "request": {
        "command": "AddBlackLists",
        "argsobj": {
            "blacklists": [
                "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
            ]
        }
    }
}

// response
{
    "response": {
        "status": "ok/error",
        "info": None
    }
}
*/

bool CubeAdminImpl::AddBlackLists(const bp::ptree& argsobj) {
    const auto& op_blacklists_root = argsobj.get_child_optional("blacklists");
    if (!op_blacklists_root) {
        CUBE_LOG_ERROR("AddBlackLists failed, invalid request, not found blacklists");
        return false;
    }
    auto blacklists_root = op_blacklists_root.get();

    std::set<std::string> blacklists_set;
    for (const auto& item : blacklists_root) {
        // Array element is ptree node, key is empty (""), value is string
        std::string hex_nid = item.second.get_value<std::string>();
        auto nid = HexDecode(hex_nid);
        if (nid.empty()) {
            CUBE_LOG_ERROR("AddBlackLists failed, invalid  nid:%s", hex_nid.c_str());
            continue;
        }
        blacklists_set.insert(nid);
    }

    if (blacklists_set.empty()) {
        CUBE_LOG_ERROR("AddBlackLists failed, blacklists empty");
        return false;
    }

    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }
    auto cm_vec = p2p_net->connection_manager_wrapper_->GetAllConnectionManager();
    for (const auto& cm : cm_vec) {
        cm->AddBlackLists(blacklists_set);
    }

    return true;
}

bool CubeAdminImpl::RemoveBlackLists(const bp::ptree& argsobj) {
    const auto& op_blacklists_root = argsobj.get_child_optional("blacklists");
    if (!op_blacklists_root) {
        CUBE_LOG_ERROR("RemoveBlackLists failed, invalid request, not found blacklists");
        return false;
    }
    auto blacklists_root = op_blacklists_root.get();

    std::set<std::string> blacklists_set;
    for (const auto& item : blacklists_root) {
        // Array element is ptree node, key is empty (""), value is string
        std::string hex_nid = item.second.get_value<std::string>();
        auto nid = HexDecode(hex_nid);
        if (nid.empty()) {
            CUBE_LOG_ERROR("AddBlackLists failed, invalid  nid:%s", hex_nid.c_str());
            continue;
        }
        blacklists_set.insert(nid);
    }
    if (blacklists_set.empty()) {
        CUBE_LOG_ERROR("RemoveBlackLists failed, empty blacklists");
        return false;
    }

    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }
    auto cm_vec = p2p_net->connection_manager_wrapper_->GetAllConnectionManager();
    for (const auto& cm : cm_vec) {
        cm->RemoveBlackLists(blacklists_set);
    }

    return true;
}

/*
// request
{
    "request": {
        "command": "ResetConnections",
        "argsobj": {
            "node": [
                "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
            ]
        }
    }
}

// response
{
    "response": {
        "status": "ok/error",
        "info": None
    }
}
*/
    bool CubeAdminImpl::ResetConnections(const bp::ptree& argsobj) {
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("p2p_net is not found!");
        return false;
    }

    auto transport = p2p_net->connection_manager_wrapper_->GetTransport();
    if (!transport) {
        return false;
    }

    const auto& op_node_root = argsobj.get_child_optional("node");
    std::set<std::string> reset_node_set;

    if (op_node_root) {
        auto node_root = op_node_root.get();

        for (const auto& item : node_root) {
            // Array element is a ptree node, key is empty (""), value is a string
            std::string hex_nid = item.second.get_value<std::string>();
            auto nid = HexDecode(hex_nid);
            if (nid.empty()) {
                CUBE_LOG_ERROR("ResetConnections failed, invalid  nid:%s", hex_nid.c_str());
                continue;
            }
            reset_node_set.insert(nid);
        }
    }

    if (reset_node_set.empty()) {
        CUBE_LOG_WARN("ResetConnections for all nids");
        auto dmap = transport->GetAllDelivers();

        for (const auto& item : dmap) {
            auto nid = item.first;
            transport->DestroyDeliver(nid);
        }

        return true;
    }


    for (const auto& nid : reset_node_set) {
        CUBE_LOG_INFO("ResetConnections of nid:%s", HexSubstr(nid));
        transport->DestroyDeliver(nid);
    }

    return true;
}


bool CubeAdminImpl::RemoveDijkstraTableNid(const bp::ptree& argsobj) {
    CUBE_LOG_INFO("start RemoveDijkstraTableNid");
    auto p2p_net = p2p_net_.lock();
    if (!p2p_net) {
        CUBE_LOG_ERROR("Not find p2p_net!");
        return false;
    }

    auto xnetwork_id = argsobj.get<uint8_t>("xnetwork_id");
    cubenet::KadKeyPrefix kad_prefix = KadKeyPrefix{};
    kad_prefix.xnetwork_id_ = xnetwork_id;

    auto root_rt =
    p2p_net->network_manager_->GetNeighborTable(KadKeyPrefixToString(kad_prefix));

    if (!root_rt) {
        CUBE_LOG_ERROR("Not find root_rt!");
        return false;
    }

    auto rsg = root_rt->GetRoutingStrategy();

    const auto& op_node_root = argsobj.get_child_optional("node");

    if (op_node_root) {
        auto node_root = op_node_root.get();
        for (const auto& item : node_root) {
            std::string hex_nid = item.second.get_value<std::string>();
            CUBE_LOG_INFO("xnetwork_id: %u, RemoveDijkstraTableNid of nid:%s", xnetwork_id,HexSubstr(hex_nid).c_str());
            auto nid = HexDecode(hex_nid);
            auto dest_kad_key = std::make_shared<KadKey>();
	    dest_kad_key->xprefix_ = kad_prefix;
            std::copy(nid.begin(), nid.end(), dest_kad_key->nid_.nid_);
            auto dest_xid = dest_kad_key->Get();
            rsg->RemoveDijkstraTableNid(dest_xid);

        }
    } else {
        CUBE_LOG_ERROR("Not find op_node_root!");
    }

    return true;
}

/*
// request
{
  "request": {
    "command": "ModifyConfig",
    "args": {
      "arga": "xxx",
      "argb": "xxx"
    },
    "argsobj": {}
  }
}

// response
{
    "response": {
        "status": "ok/error",
        "info": None
    }
}
*/
bool CubeAdminImpl::RunCommand(const bp::ptree& req, bp::ptree& res) {
    try {
        const auto& op_request_root = req.get_child_optional("request");
        if (!op_request_root) {
            return false;
        }
        const auto& request_root = op_request_root.get();
        auto op_cmd = request_root.get_optional<std::string>("command");
        if (!op_cmd) {
            return false;
        }
        std::string cmd = op_cmd.get();
        std::transform(cmd.begin(), cmd.end(), cmd.begin(),
                       [](unsigned char c) { return std::tolower(c); });

        if (cmd == "modifyconfig") {
            CUBE_LOG_INFO("cube admin will run cmd:modifyconfig");
            const auto& op_args_root = request_root.get_child_optional("args");
            if (!op_args_root) {
                return false;
            }
            const auto& args_root = op_args_root.get();

            std::map<std::string, std::string> new_config_map;
            for (const auto& kv : args_root) {
                auto key = kv.first;
                auto value = kv.second.get_value<std::string>();
                new_config_map[key] = value;
            }

            auto status = ModifyConfig(new_config_map);
            bp::ptree response_root;
            if (!status) {
                CUBE_LOG_ERROR("cube admin run cmd:modifyconfig failed");
                response_root.put("status", "error");
                response_root.put("info", "run admin command failed, please check");
            } else {
                CUBE_LOG_INFO("cube admin run cmd:modifyconfig ok");
                response_root.put("status", "ok");
                response_root.put("info", "admin command triggered, please check");
            }
            res.put_child("response", response_root);
            return true;
        } else if (cmd == "addblacklists") {
            /*
            {
                "request": {
                  "command": "AddBlackLists",
                  "argsobj": {
                      "blacklists": [
                          "3036616166626432383738303036343564643562336530316436356334398017"
                      ]
                    }
                }
            }
            */

            const auto& op_argsobj_root = request_root.get_child_optional("argsobj");
            if (!op_argsobj_root) {
                return false;
            }
            const auto& argsobj_root = op_argsobj_root.get();
            return AddBlackLists(argsobj_root);
        } else if (cmd == "removeblacklists") {
            /*
            {
                "request": {
                  "command": "RemoveBlackLists",
                  "argsobj": {
                      "blacklists": [
                          "3036616166626432383738303036343564643562336530316436356334398017"
                      ]
                    }
                }
            }
            */

            const auto& op_argsobj_root = request_root.get_child_optional("argsobj");
            if (!op_argsobj_root) {
                return false;
            }
            const auto& argsobj_root = op_argsobj_root.get();
            return RemoveBlackLists(argsobj_root);

        } else if (cmd == "resetconnections") {
            /*
                {
                    "request": {
                        "command": "ResetConnections",
                        "argsobj": {
                            "node": [
                                "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
                            ]
                        }
                    }
                }
            */

            const auto& op_argsobj_root = request_root.get_child_optional("argsobj");
            if (!op_argsobj_root) {
                return false;
            }
            const auto& argsobj_root = op_argsobj_root.get();
            return ResetConnections(argsobj_root);
        } else if (cmd == "removedijkstratablenid") {
             /*
                 {
                     "request": {
                         "command": "RemoveDijkstraTableNid",
                         "argsobj": {
                             "node": [
                                 "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
                             ],
                             "xnetworkid": 1
                         }
                     }
                 }
             */

             const auto& op_argsobj_root = request_root.get_child_optional("argsobj");
             if (!op_argsobj_root) {
                 return false;
             }
             const auto& argsobj_root = op_argsobj_root.get();
             return RemoveDijkstraTableNid(argsobj_root);

         } else {
            bp::ptree response_root;
            response_root.put("status", "error");
            response_root.put("info", "run admin command failed, invalid command");
            res.put_child("response", response_root);
            return true;
        }

    } catch (std::exception& error) {
        CUBE_LOG_WARN("cube admin failed, catch exception:%s", error.what());
        return false;
    }

    return false;
}

}  // namespace cubenet
