// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/light_network/light_network.h"

#include <boost/filesystem.hpp>

#include "include/cubenet/lightnet/light_transport_impl.h"
#include "include/cubenet/lightnet/session_manager.h"
#include "include/cubenet/utils/config_parser.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

namespace lightnet {

LightNetwork::LightNetwork() {
    light_admin_ = std::make_shared<LightAdminImpl>();
}

LightNetwork::~LightNetwork() {}

bool LightNetwork::RegisterHttpOpenHandler(HttpOpenHandler handler) {
    return session_manager_for_snet_->RegisterHttpOpenHandler(handler);
}

bool LightNetwork::RegisterHttpMessageHandler(HttpMessageHandler handler) {
    return session_manager_for_snet_->RegisterHttpMessageHandler(handler);
}

bool LightNetwork::RegisterHttpCloseHandler(HttpCloseHandler handler) {
    return session_manager_for_snet_->RegisterHttpCloseHandler(handler);
}

bool LightNetwork::RegisterWsOpenHandler(WsOpenHandler handler) {
    return session_manager_for_snet_->RegisterWsOpenHandler(handler);
}

bool LightNetwork::RegisterWsMessageHandler(WsMessageHandler handler) {
    return session_manager_for_snet_->RegisterWsMessageHandler(handler);
}

bool LightNetwork::RegisterWsCloseHandler(WsCloseHandler handler) {
    return session_manager_for_snet_->RegisterWsCloseHandler(handler);
}

bool LightNetwork::Initialize(const std::string& config_file, uint16_t http_port, uint16_t ws_port) {
    std::string config_path = config_file;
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

        return Initialize(config_root, http_port, ws_port);

    } catch (std::exception& e) {
        std::cerr << "parse config file failed, exception: " << e.what() << " path:" << config_path << std::endl;
        CUBE_LOG_ERROR("parse config file failed. exception: %s,  path : %s", e.what(), config_path.c_str());
        DUMP_CALL_STACK(true, "%s", "LightNetwork::Initialize");
        return false;
    }

    return false;
}

bool LightNetwork::InitializeWithContent(const std::string& config_str, uint16_t http_port, uint16_t ws_port) {
    try {
        bp::ptree config_root;

        if (config_str.empty()) {
            std::cerr << "InitializeWithContent config str is empty, will use default config" << std::endl;
        }

        std::istringstream ss(config_str);
        bp::read_json<boost::property_tree::ptree>(ss, config_root);

        return Initialize(config_root, http_port, ws_port);

    } catch (std::exception& e) {
        std::cerr << "parse config file failed, config:" << std::endl
                  << config_str << std::endl
                  << "exception: " << e.what() << std::endl;
        CUBE_LOG_ERROR("LightNetwork::InitializeWithContent parse config file failed, exception: %s", e.what());
        CUBE_LOG_ERROR("LightNetwork::InitializeWithContent config:%s", config_str.c_str());
        DUMP_CALL_STACK(true, "%s exception:%s", "LightNetwork::InitializeWithContent", e.what());
        return false;
    }

    return false;
}

bool LightNetwork::Initialize(bp::ptree config_root, uint16_t http_port, uint16_t ws_port) {
    ConfigParserGivenFields given_fields;
    given_fields.http_port_ = http_port;
    given_fields.ws_port_ = ws_port;

    if (!ConfigParser::ParseCubeNetLightNetOptions(config_root, cubenet_options_, given_fields)) {
        CUBE_LOG_ERROR("LightNetwork initialize failed cause: ParseCubeNetLightNetOptions failed");
        return false;
    }
    CUBE_LOG_INFO("%s", cubenet_options_.lightnet_options_.ToPrintString().c_str());

    auto self(shared_from_this());
    if (!light_admin_->Initialize(cubenet_options_.lightnet_options_, self)) {
        CUBE_LOG_ERROR("LightNetwork initialize failed cause: light_admin init failed");
        return false;
    }

    session_manager_for_snet_ =
        std::make_shared<lightnet::SessionManager>(cubenet_options_.lightnet_options_, light_admin_);
    if (!session_manager_for_snet_->Start()) {
        CUBE_LOG_ERROR("LightNetwork initialize failed cause: SessionManager start failed");
        return false;
    }
    // for lightnet end

    CUBE_LOG_INFO("initializing LightNetwork");
    for (const auto& host_endpoint : cubenet_options_.lightnet_options_.addresses_) {
        auto server = std::make_shared<LightTransportImpl>();
        if (!server->Initialize(host_endpoint, cubenet_options_.lightnet_options_, session_manager_for_snet_.get())) {
            CUBE_LOG_ERROR("failed to init LightTransportImpl");
            return false;
        }
        servers_.push_back(server);
    }

    return true;
}

bool LightNetwork::Startup() {
    auto servers(servers_);
    for (auto& server : servers) {
        if (!server->Run()) {
            CUBE_LOG_ERROR("failed to run LightTransportImpl");
            return false;
        }
    }

    CUBE_LOG_INFO("LightNetwork Startup successfully");
    return true;
}

bool LightNetwork::Shutdown() {
    for (auto& server : servers_) {
        server->ShutDown();
    }

    if (session_manager_for_snet_) {
        session_manager_for_snet_->Stop();
    }
    // for lightnet end

    session_manager_for_snet_.reset();
    servers_.clear();
    CUBE_LOG_INFO("LightNetwork Shutdown successfully");
    return true;
}

}  //  namespace lightnet

}  // end namespace cubenet
