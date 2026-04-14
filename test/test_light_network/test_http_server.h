// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <functional>
#include <memory>
#include <iostream>

#include "include/cubenet/light_network/light_network.h"
#include "include/cubenet/lightnet/light_context.h"

using namespace cubenet;
using namespace cubenet::lightnet;

class TestRouter {
  public:
    using Handler = std::function<void(std::shared_ptr<cubenet::lightnet::HttpLightContext>)>;

    void GET(std::string_view path, Handler h) {
        Register("GET", path, std::move(h));
    }

    void POST(std::string_view path, Handler h) {
        Register("POST", path, std::move(h));
    }

    // void PUT(std::string_view path, Handler h) { Register("PUT", path, std::move(h)); }

    void Handle(std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
        auto& req = ctx->Req();
        std::string key = std::string(req.Method()) + ":" + std::string(req.Path());
        std::cout << "Handle router key:" << key << std::endl;

        auto it = routes_.find(key);
        if (it != routes_.end()) {
            it->second(ctx);
            return;
        }

        // ==================== 404 handler ====================
        ctx->Resp().SetHeader("Content-Type", "text/html; charset=utf-8");
        ctx->Resp().Body(
            "<h1 style=\"color:red;\">404 Not Found</h1>"
            "<p>route <b>" + std::string(req.Path()) + "</b> not exist</p>"
            "<a href=\"/hello\">return Hello World</a>"
        );
        ctx->WriteResponse();
    }

  private:
    void Register(std::string_view method, std::string_view path, Handler handler) {
        std::string key = std::string(method) + ":" + std::string(path);
        std::cout << "Register router key:" << key << std::endl;
        routes_[std::move(key)] = std::move(handler);
    }

    std::unordered_map<std::string, Handler> routes_;
};

using TestRouterPtr = std::shared_ptr<TestRouter>;

class TestLightNet {
  public:
    using LightNetPtr = std::shared_ptr<cubenet::lightnet::LightNetwork>;

  public:
    TestLightNet() {
        light_net_ = std::make_shared<cubenet::lightnet::LightNetwork>();
        router_ = std::make_shared<TestRouter>();
    }

    void Stop() {
        stop_.store(true);
        light_net_->Shutdown();
    }

  private:
    LightNetPtr light_net_;
    std::atomic<bool> stop_{false};
    TestRouterPtr router_;

  public:
    void Hello(std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
        auto& req = ctx->Req();

        std::string name = req.GetQuery("name");
        std::string html = R"(
<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Hello CubeNet</title></head>
<body>
<h1 style="color:green;">Hello, )"
                           + name + R"( ! 👋</h1>
<p>current query param name = <b>)"
                           + name + R"(</b></p>
<p>try accessing: <a href="/hello?name=smaug">/hello?name=smaug</a></p>
</body></html>)";

        ctx->Resp().SetHeader("Content-Type", "text/html; charset=utf-8");
        ctx->Resp().SetHeader("Server", "CubeNet-Router");
        ctx->Resp().Body(std::move(html));
        ctx->WriteResponse();
    }

    void Echo(std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
        auto& req = ctx->Req();
        std::string response = req.Body();
        std::cout << "recv post " << response.size() << " size:" << response << std::endl;

        ctx->Resp().SetHeader("Content-Type", "text/plain; charset=utf-8");
        ctx->Resp().Body(std::move(response));
        ctx->WriteResponse();
    }

    void Default(std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
        ctx->Resp().SetHeader("Content-Type", "text/html; charset=utf-8");
        ctx->Resp().Body(R"(
<!DOCTYPE html>
<html><body>
<h1>Welcome to CubeNet Router example!</h1>
<ul>
    <li><a href="/hello">GET /hello (supports ?name=smaug)</a></li>
    <li><a href="/hello?name=smaug">GET /hello?name=david</a></li>
    <li>POST /echo (use curl to test)</li>
</ul>
</body></html>)");
        ctx->WriteResponse();
    }

    void HandleHttpMessage(std::shared_ptr<cubenet::lightnet::HttpLightContext> http_light_context) {
        auto& req = http_light_context->Req();

        std::cout << "=== HandleHttpMessage ===" << std::endl;
        std::cout << "Method : " << std::string(req.Method()) << std::endl;
        std::cout << "Path   : " << std::string(req.Path()) << std::endl;
        std::cout << "Host   : " << req.Host() << std::endl;
        std::cout << "BodySize: " << req.BodySize() << std::endl;
        router_->Handle(http_light_context);
    }

    void HandleHttpOpen(std::shared_ptr<cubenet::lightnet::HttpLightContext> http_light_context) {
        std::cout << "HandleHttpOpen" << std::endl;
        // do nothing here
        return;
    }

    void HandleHttpClose(std::shared_ptr<cubenet::lightnet::HttpLightContext> http_light_context) {
        std::cout << "HandleHttpClose" << std::endl;
        // do nothing here
        return;
    }

    void HandleWsMessage(std::shared_ptr<cubenet::lightnet::WsLightContext> ws_light_context) {
        std::cout << "=== HandleWsMessage ===" << std::endl;
        std::cout << "is_text:" << ws_light_context->is_text_ << std::endl;
        std::cout << "is_final:" << ws_light_context->is_final_ << std::endl;
        std::string data = ws_light_context->current_message_;
        std::cout << "data:" << data << std::endl;

        if (data == "hello") {
            std::string response = "hello world";
            ws_light_context->SendBinary(response);
        } else {
            ws_light_context->SendBinary(data);
        }
    }

    bool Startup(const std::string& config_content) {
        router_->GET("/", std::bind(&TestLightNet::Default, this, std::placeholders::_1));
        router_->GET("/hello", std::bind(&TestLightNet::Hello, this, std::placeholders::_1));
        router_->GET("/hello?name=smaug", std::bind(&TestLightNet::Hello, this, std::placeholders::_1));
        router_->POST("/echo", std::bind(&TestLightNet::Echo, this, std::placeholders::_1));

        if (!light_net_->InitializeWithContent(config_content)) {
            std::cerr << "init failed" << std::endl;
            return false;
        }

        light_net_->RegisterHttpOpenHandler(
            std::bind(&TestLightNet::HandleHttpOpen, this, std::placeholders::_1));
        light_net_->RegisterHttpCloseHandler(
            std::bind(&TestLightNet::HandleHttpClose, this, std::placeholders::_1));

        light_net_->RegisterHttpMessageHandler(
            std::bind(&TestLightNet::HandleHttpMessage, this, std::placeholders::_1));

        light_net_->RegisterWsMessageHandler(std::bind(&TestLightNet::HandleWsMessage, this, std::placeholders::_1));

        if (!light_net_->Startup()) {
            std::cerr << "lightnet start failed" << std::endl;
            return false;
        }

        std::cout << "lightnet start ok" << std::endl;
        return true;
    }

    bool Shutdown() {
        std::cout << "lightnet shutdown" << std::endl;
        if (light_net_) {
            return light_net_->Shutdown();
        }

        return false;
    }
};
