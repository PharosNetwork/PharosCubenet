// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include "include/cubenet/http_proxy/cube_http_module.h"

#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/http_proxy/cube_http_server.h"
#include "include/cubenet/http_proxy/cube_https_server.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

namespace cubenet {

CubeHttpModule::CubeHttpModule() {}

CubeHttpModule::~CubeHttpModule() { Stop(); }

bool CubeHttpModule::RegisterHandler(AdminHandlerHttpFunc http_handler,
                                 AdminHandlerHttpsFunc https_handler) {
    http_handler_ = http_handler;
    https_handler_ = https_handler;
    return true;
}

bool CubeHttpModule::Initialize(std::string config_path) {
    try {
        bp::ptree config_root;
        bfs::path cfg_path = config_path;
        if (!cfg_path.is_absolute()) {
            config_path = GetCurrentWorkingDir() + config_path;
        }

        if (!boost::filesystem::exists(config_path)) {
            std::cerr << "config file:" << config_path << " not exist" << std::endl;
            return false;
        }
        bp::read_json<boost::property_tree::ptree>(config_path, config_root);

        auto op_cube_config_root = config_root.get_child_optional("cubenet");
        if (!op_cube_config_root) {
            std::cerr << "parse config failed:" << config_path << " no cubenet found" << std::endl;
            return false;
        }
        auto cube_config_root = op_cube_config_root.get();

        auto op_admin_root = cube_config_root.get_child_optional("admin");
        if (!op_admin_root) {
            return true;
        }

        auto admin_root = op_admin_root.get();

        // parse http_server config
        auto op_http_servers_root = admin_root.get_child_optional("http_server");
        if (!op_http_servers_root) {
            return true;
        }

        auto http_servers_root = op_http_servers_root.get();
        for (auto it = http_servers_root.begin(); it != http_servers_root.end(); ++it) {
            auto http_server_item_root = it->second;
            HttpProxyServerInfo http_server_info_conf;

            // required
            auto op_server_ip = http_server_item_root.get_optional<std::string>("server_ip");
            if (!op_server_ip) {
                CUBE_LOG_ERROR("parse config failed %s, invalid server_ip", config_path.c_str());
                return false;
            }
            http_server_info_conf.server_ip_ = op_server_ip.get();

            // required
            auto op_server_port = http_server_item_root.get_optional<uint16_t>("server_port");
            if (!op_server_port) {
                CUBE_LOG_ERROR("parse config failed %s, invalid server_port", config_path.c_str());
                return false;
            }
            http_server_info_conf.server_port_ = op_server_port.get();

            // optional for http; required for https
            auto op_server_cert = http_server_item_root.get_optional<std::string>("server_cert");
            if (op_server_cert) {
                http_server_info_conf.server_cert_ = op_server_cert.get();
                http_server_info_conf.protocol_ = HTTPS_PROTOCOL;
            }

            // optional for http; required for https
            auto op_server_key = http_server_item_root.get_optional<std::string>("server_key");
            if (op_server_key) {
                http_server_info_conf.server_key_ = op_server_key.get();
            }

            // add to vector
            proxy_servers_conf_.proxy_servers_.push_back(http_server_info_conf);

            CUBE_LOG_INFO(
                "parse http_servers config ok, add http_server server_ip:%s "
                "server_port:%u server_cert:%s server_key:%s",
                http_server_info_conf.server_ip_.c_str(), http_server_info_conf.server_port_,
                http_server_info_conf.server_cert_.c_str(),
                http_server_info_conf.server_key_.c_str());
        }  // end if (auto it = http_servers_root.begin()...)

    } catch (...) {
        std::cerr << "parse config file failed, path:" << config_path << std::endl;
        CUBE_LOG_ERROR("parse config file failed, path : %s", config_path.c_str());
        return false;
    }

    CUBE_LOG_INFO("CubeHttpModule Initialize successfully");
    return true;
}

bool CubeHttpModule::Initialize(const HttpProxyServerInfos& proxy_servers_conf) {
    proxy_servers_conf_ = proxy_servers_conf;
    return true;
}

bool CubeHttpModule::Start() {
    for (const auto& item : proxy_servers_conf_.proxy_servers_) {
        const auto& server_cert = item.server_cert_;
        const auto& server_key = item.server_key_;
        if (!server_cert.empty() && !server_key.empty()) {
            // https server
            auto https_handler = std::make_shared<AdminHttpsHandler>();
            https_handler->RegisterHandler(https_handler_);
            auto https_server = std::make_shared<CubeHttpsServer>(
                server_cert, server_key, item.server_ip_, item.server_port_, https_handler);
            if (!https_server->Start()) {
                CUBE_LOG_WARN(
                    "https_server->GetLocalAddr() = %s, https_server->GetLocalPort() = %u, "
                    "https_server "
                    "start failed",
                    https_server->GetLocalAddr().c_str(), https_server->GetLocalPort());
                return false;
            } else {
                CUBE_LOG_INFO(
                    "https_server->GetLocalAddr() = %s, https_server->GetLocalPort() = %u, "
                    "https_server "
                    "start ok",
                    https_server->GetLocalAddr().c_str(), https_server->GetLocalPort());
                https_server_vec_.push_back(https_server);
            }
        } else {
            // http server
            auto http_handler = std::make_shared<AdminHttpHandler>();
            http_handler->RegisterHandler(http_handler_);
            auto http_server =
                std::make_shared<CubeHttpServer>(item.server_ip_, item.server_port_, http_handler);
            if (!http_server->Start()) {
                CUBE_LOG_WARN(
                    "http_server->GetLocalAddr() = %s, http_server->GetLocalPort() = %u, "
                    "http_server "
                    "start "
                    "failed",
                    http_server->GetLocalAddr().c_str(), http_server->GetLocalPort());
                return false;
            } else {
                CUBE_LOG_INFO(
                    "http_server->GetLocalAddr() = %s, http_server->GetLocalPort() = %u, "
                    "http_server "
                    "start "
                    "ok",
                    http_server->GetLocalAddr().c_str(), http_server->GetLocalPort());
                http_server_vec_.push_back(http_server);
            }
        }
    }

    return true;
}

bool CubeHttpModule::Stop() {
    for (auto& http_server : http_server_vec_) {
        CUBE_LOG_INFO(
            "http_server->GetLocalAddr() = %s, http_server->GetLocalPort() = %u, http_server "
            "stop"
            "ok",
            http_server->GetLocalAddr().c_str(), http_server->GetLocalPort());
        http_server->Stop();
        http_server = nullptr;
    }
    http_server_vec_.clear();

    for (auto& https_server : https_server_vec_) {
        CUBE_LOG_INFO(
            "https_server->GetLocalAddr() = %s, https_server->GetLocalPort() = %u, https_server "
            "stop"
            "ok",
            https_server->GetLocalAddr().c_str(), https_server->GetLocalPort());

        https_server->Stop();
        https_server = nullptr;
    }
    https_server_vec_.clear();

    return true;
}

}  // namespace cubenet
