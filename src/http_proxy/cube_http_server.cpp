// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/http_proxy/cube_http_server.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/log/logging.h"

#include "include/cubenet/utils/utils.h"

namespace bp = boost::property_tree;

namespace cubenet {

// begin for CubeHttpServer

CubeHttpServer::CubeHttpServer() {
    listen_port_ = 0;
    svr_ = std::make_shared<MyHttpServer>();
    svr_->config.address = local_ip_;
    // using random port
    svr_->config.port = listen_port_;
    svr_->config.thread_pool_size = BTN_HTTP_THREAD_POOL_COUNT;
    svr_->config.timeout_request = 5;
    svr_->config.timeout_content = 300;
    svr_->config.max_request_streambuf_size = 50 * 1024 * 1024;  // 50MB

    http_handler_ = nullptr;
}

CubeHttpServer::CubeHttpServer(const std::shared_ptr<AdminHttpHandler>& http_handler) {
    listen_port_ = 0;
    svr_ = std::make_shared<MyHttpServer>();
    svr_->config.address = local_ip_;
    // using random port
    svr_->config.port = listen_port_;
    svr_->config.thread_pool_size = BTN_HTTP_THREAD_POOL_COUNT;
    svr_->config.timeout_request = 5;
    svr_->config.timeout_content = 300;
    svr_->config.max_request_streambuf_size = 50 * 1024 * 1024;  // 50MB

    http_handler_ = http_handler;
}

CubeHttpServer::CubeHttpServer(uint16_t port, const std::shared_ptr<AdminHttpHandler>& http_handler) {
    listen_port_ = port;

    svr_ = std::make_shared<MyHttpServer>();
    svr_->config.address = local_ip_;
    svr_->config.port = listen_port_;
    svr_->config.thread_pool_size = BTN_HTTP_THREAD_POOL_COUNT;
    svr_->config.timeout_request = 5;
    svr_->config.timeout_content = 300;
    svr_->config.max_request_streambuf_size = 50 * 1024 * 1024;  // 50MB

    http_handler_ = http_handler;
}

CubeHttpServer::CubeHttpServer(const std::string& local_ip, uint16_t port,
                             const std::shared_ptr<AdminHttpHandler>& http_handler) {
    local_ip_ = local_ip;
    listen_port_ = port;

    svr_ = std::make_shared<MyHttpServer>();
    svr_->config.address = local_ip_;
    svr_->config.port = listen_port_;
    svr_->config.thread_pool_size = BTN_HTTP_THREAD_POOL_COUNT;
    svr_->config.timeout_request = 5;
    svr_->config.timeout_content = 300;
    svr_->config.max_request_streambuf_size = 50 * 1024 * 1024;  // 50MB

    http_handler_ = http_handler;
}

CubeHttpServer::~CubeHttpServer() { Stop(); }

bool CubeHttpServer::Start() {
    BindRouteCallbackForBtn();
    BindRouteCallback();

    std::promise<uint16_t> server_port;
    auto self(shared_from_this());
    svr_th_ = std::make_shared<std::thread>([self, &server_port]() {
        SetCurrentThreadName("cube_http_server");
        // Start server
        try {
            self->svr_->start([&server_port](unsigned short port) { server_port.set_value(port); });
        } catch (const SimpleWeb::system_error& error) {
            CUBE_LOG_ERROR("CubeHttpServer start failed, catch exception:%s", error.what());
            server_port.set_value(0);
        }
    });

    svr_th_->detach();
    // update local_ip and local_port
    uint16_t real_port = server_port.get_future().get();
    if (real_port == 0) {
        CUBE_LOG_ERROR("CubeHttpServer start with ip:%s port:%u failed", GetLocalAddr(), GetLocalPort());
        return false;
    }
    listen_port_ = real_port;

    CUBE_LOG_INFO("CubeHttpServer start with ip:%s port:%u ok", GetLocalAddr(), GetLocalPort());
    return true;
}

bool CubeHttpServer::Stop() {
    if (svr_) {
        // svr_ = nullptr; // will call stop
        // http_handler_ = nullptr;
        // need stop for release port
        svr_->stop();
        CUBE_LOG_INFO("CubeHttpServer stop");
    }
    return true;
}

void CubeHttpServer::BindRouteCallback() {
    if (!svr_ || !http_handler_) {
        CUBE_LOG_WARN("CubeHttpServer not ready to bind route callbak");
        return;
    }

    svr_->resource["/api/headers"]["GET"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->Headers(res, req);
    };
    CUBE_LOG_INFO("BindRouteCallback route:/headers");

    svr_->resource["/api/get"]["GET"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->Get(res, req);
    };
    CUBE_LOG_INFO("BindRouteCallback route:/get");

    svr_->resource["/api/post"]["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->Post(res, req);
    };
    CUBE_LOG_INFO("BindRouteCallback route:/post");

    svr_->resource["/api/response-headers"]["GET"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->ResponseHeaders(res, req);
    };
    CUBE_LOG_INFO("BindRouteCallback route:/response-headers");

    svr_->resource["/api/cookies"]["GET"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->Cookies(res, req);
    };
    CUBE_LOG_INFO("BindRouteCallback route:/cookies");
    // end for test api

    // bind ping route
    svr_->resource["^/api/ping"]["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };
    svr_->resource["^/api/ping"]["GET"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };
    // bind admin route
    svr_->resource["^/api/admin"]["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };
    // bind command route
    svr_->resource["^/api/command"]["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };
    // bind query route
    svr_->resource["^/api/query"]["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };
    // bind  performance route
    svr_->resource["^/api/performance"]["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };
    // for node graph api
    svr_->resource["^/api/graph/.*"]["GET"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };
    // for cubedata recv data
    svr_->resource["^/api/cubedata/.*"]["GET"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };
    svr_->resource["^/api/cubedata/.*"]["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultHandler(res, req);
    };

    svr_->default_resource["GET"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultNotFound(res, req);
    };

    svr_->default_resource["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->DefaultNotFound(res, req);
    };

    svr_->on_error = [&](SvrRequestPtr req, const SimpleWeb::error_code& ec) {
        // Handle errors here
        // Note that connection timeouts will also call this handle with ec set to
        // SimpleWeb::errc::operation_canceled
        CUBE_LOG_WARN("server on_error called %u:%s", ec.value(), ec.message());
        if (ec.value() == boost::asio::error::operation_aborted) {
            return;
        }
        SvrResponsePtr res;
        http_handler_->DefaultError(res, req, ec);
    };
}

void CubeHttpServer::BindRouteCallbackForBtn() {
    if (!svr_ || !http_handler_) {
        CUBE_LOG_WARN("CubeHttpServer not ready to bind route callbak");
        return;
    }

    RestfulApiTest();
}

// restful /api/task, handle report task result from tasklet
void CubeHttpServer::RestfulApiTest() {
    svr_->resource["/api/test"]["POST"] = [&](SvrResponsePtr res, SvrRequestPtr req) {
        http_handler_->HandleTest(res, req);
    };
    CUBE_LOG_INFO("BindRouteCallback route:/api/test POST");
}

}  // namespace cubenet
