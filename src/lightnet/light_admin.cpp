// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/light_admin.h"

#include <utility>

#include "include/cubenet/lightnet/light_context.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {

namespace lightnet {

Router::Router() {}

Router::~Router() {}

void Router::Register(std::string_view method, std::string_view path, Handler handler) {
    std::string key = std::string(method) + ":" + std::string(path);
    CUBE_LOG_INFO("light_admin Register router key:%s", key.c_str());
    routes_[std::move(key)] = std::move(handler);
}

void Router::GET(std::string_view path, Handler h) {
    Register("GET", path, std::move(h));
}

void Router::POST(std::string_view path, Handler h) {
    Register("POST", path, std::move(h));
}

void Router::Handle(HttpLightContextPtr ctx) {
    auto& req = ctx->Req();
    std::string key = std::string(req.Method()) + ":" + std::string(req.Path());
    CUBE_LOG_INFO("Handle router key:%s", key.c_str());

    auto it = routes_.find(key);
    if (it != routes_.end()) {
        it->second(ctx);
        return;
    }

    // 404 handler
    ctx->Resp().SetHeader("Content-Type", "text/html; charset=utf-8");
    ctx->Resp().Status(400);
    ctx->WriteResponse();
}

LightAdminImpl::LightAdminImpl() {
    router_ = std::make_shared<Router>();
}

LightAdminImpl::~LightAdminImpl() {}

bool LightAdminImpl::Initialize(const LightNetOptions& lightnet_options,
                                const std::shared_ptr<LightNetwork>& light_net) {
    lightnet_options_ = lightnet_options;
    light_net_ = light_net;

    router_->GET(DEFAULT_LIGHTNET_HTTP_ADMIN_PATH,
                 std::bind(&LightAdminImpl::ProcessAdminRequest, this, std::placeholders::_1));
    router_->POST(DEFAULT_LIGHTNET_HTTP_ADMIN_PATH,
                  std::bind(&LightAdminImpl::ProcessAdminRequest, this, std::placeholders::_1));

    CUBE_LOG_INFO("light_admin Initialize ok");
    return true;
}

bool LightAdminImpl::ProcessAdminRequest(HttpLightContextPtr ctx) {
    auto& req = ctx->Req();
    std::string query_str;
    for (const auto& qitem : req.QueryParams()) {
        query_str += qitem.first;
        query_str += "=";
        query_str += qitem.second;
        query_str += "&";
    }
    CUBE_LOG_INFO("light_admin http:%u.%u path:%s method:%s query_string:%s\n content_size:%zu",
                  req.Version().first,
                  req.Version().second,
                  req.Path().c_str(),
                  req.Method().c_str(),
                  query_str.c_str(),
                  req.BodySize());

    if (req.Path() != DEFAULT_LIGHTNET_HTTP_ADMIN_PATH) {
        CUBE_LOG_ERROR("light admin ProcessAdminRequest Error, real path:%s not target path:%s",
                       req.Path().c_str(),
                       DEFAULT_LIGHTNET_HTTP_ADMIN_PATH.c_str());
        ctx->Resp().Status(400);
        ctx->WriteResponse();
        return false;
    }

    try {
        bp::ptree req_root;
        std::stringstream ss;
        ss << req.Body();
        bp::read_json<boost::property_tree::ptree>(ss, req_root);

        bp::ptree res_root;
        bool status = RunCommand(req_root, res_root);
        if (!status) {
            CUBE_LOG_ERROR("RunCommand Error!");
            ctx->Resp().Status(400);
            ctx->WriteResponse();
            return false;
        }

        std::stringstream ss_res;
        try {
            bp::write_json<bp::ptree>(ss_res, res_root);
        } catch (const std::exception& e) {
            CUBE_LOG_WARN("write_json exception, error:%s", e.what());
            ctx->Resp().Status(500);
            ctx->WriteResponse();
            return false;
        }

        ctx->Resp().SetHeader("Content-Type", "application/json");
        ctx->Resp().Body(ss_res.str());
        ctx->Resp().Status(200);
        ctx->WriteResponse();
        return true;
    } catch (...) {
        CUBE_LOG_ERROR("http request failed, parse http body failed");
        ctx->Resp().Status(400);
        ctx->WriteResponse();
        return false;
    }

    return false;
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
bool LightAdminImpl::RunCommand(const bp::ptree& req, bp::ptree& res) {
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
        std::transform(cmd.begin(), cmd.end(), cmd.begin(), [](unsigned char c) {
            return std::tolower(c);
        });

        if (cmd == "hello") {
            CUBE_LOG_INFO("cube admin will run cmd:hello");
            std::map<std::string, std::string> new_config_map;
            const auto& op_args_root = request_root.get_child_optional("args");
            if (op_args_root) {
                const auto& args_root = op_args_root.get();
                for (const auto& kv : args_root) {
                    auto key = kv.first;
                    auto value = kv.second.get_value<std::string>();
                    new_config_map[key] = value;
                    CUBE_LOG_INFO("cmd:hello args %s:%s", key, value);
                }
            }

            bp::ptree response_root;
            response_root.put("status", "ok");
            response_root.put("info", "this is hello response");
            res.put_child("response", response_root);
            CUBE_LOG_INFO("cube admin run cmd:hello ok");
            return true;

        } else if (cmd == "echo") {
            std::stringstream ss_res;
            try {
                bp::write_json<bp::ptree>(ss_res, req);
            } catch (const std::exception& e) {
                CUBE_LOG_WARN("write_json exception, error:%s", e.what());
                return false;
            }

            bp::ptree response_root;
            response_root.put("status", "ok");
            response_root.put("info", ss_res.str());
            res.put_child("response", response_root);
            CUBE_LOG_INFO("cube admin run cmd:echo ok");
            return true;
        }

    } catch (std::exception& error) {
        CUBE_LOG_WARN("light admin failed, catch exception:%s", error.what());
        return false;
    }

    return false;
}

}  // namespace lightnet

}  // namespace cubenet
