// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <deque>
#include <functional>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <thread>

#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "example/log/cubenet_log.h"
#include "example/log/logging.h"
#include "include/cubenet/application/application.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/light_network/light_network.h"
#include "include/cubenet/utils/cube_setproctitle.h"
#include "include/cubenet/utils/utils.h"
#include "generated/version.h"

#ifdef ENABLE_GPERF_CPU
#include <gperftools/profiler.h>
#endif

#ifdef ENABLE_GPERF_HEAP
#include <gperftools/heap-profiler.h>
#endif

namespace po = boost::program_options;
namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

char** cube_os_argv;
int cube_os_argc;

static std::string HEX_NID_PREFIX = "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e3";  // 56 bytes

struct CubeCommandOption {
    void Print() {
        std::cout << "cube_option:" << std::endl;
        std::cout << " config_path_       " << config_path_ << std::endl;
        std::cout << " log_path_       " << log_path_ << std::endl;
    }

    std::string config_path_;
    std::string log_path_;
};

class Router {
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

using RouterPtr = std::shared_ptr<Router>;

class TestLightNet {
  public:
    using LightNetPtr = std::shared_ptr<cubenet::lightnet::LightNetwork>;

  public:
    explicit TestLightNet(CubeCommandOption cube_option) {
        cube_option_ = cube_option;
        cube_option_.Print();
        light_net_ = std::make_shared<cubenet::lightnet::LightNetwork>();
        router_ = std::make_shared<Router>();
    }

    void Stop() {
        stop_.store(true);
        light_net_->Shutdown();
    }

  private:
    CubeCommandOption cube_option_;
    LightNetPtr light_net_;
    std::atomic<bool> stop_{false};
    RouterPtr router_;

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

    bool Startup() {
        std::shared_ptr<cubenet::Logger> logger = std::make_shared<cubenet::CubeLogger>();
        cubenet::LogUtil::SetLogger(logger);

        // update log file
        demo::CUBENET_INIT_LOG(cube_option_.log_path_);

        router_->GET("/", std::bind(&TestLightNet::Default, this, std::placeholders::_1));
        router_->GET("/hello", std::bind(&TestLightNet::Hello, this, std::placeholders::_1));
        router_->GET("/hello?name=smaug", std::bind(&TestLightNet::Hello, this, std::placeholders::_1));
        router_->POST("/echo", std::bind(&TestLightNet::Echo, this, std::placeholders::_1));

        if (!light_net_->Initialize(cube_option_.config_path_)) {
            std::cerr << "init failed" << std::endl;
            return false;
        }

        light_net_->RegisterHttpMessageHandler(
            std::bind(&TestLightNet::HandleHttpMessage, this, std::placeholders::_1));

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

void Run(const po::variables_map& vm) {
    CubeCommandOption cube_option;

    cube_option.config_path_ = vm["conf"].as<std::string>();
    cube_option.log_path_ = vm["log"].as<std::string>();

#ifdef ENABLE_GPERF_CPU
    ProfilerStart("/tmp/lightnet_server_cpu.prof");
#endif

#ifdef ENABLE_GPERF_HEAP
    HeapProfilerStart("/tmp/lightnet_server_heap.log");
#endif

    auto test_cubenet = std::make_shared<TestLightNet>(cube_option);
    if (!test_cubenet->Startup()) {
        std::cout << "start failed" << std::endl;
        return;
    }

    if (!cubenet::App.Startup()) {
        std::cerr << "app start failed" << std::endl;
        cubenet::App.Shutdown();
        return;
    }

    // will block here until signal catch
    cubenet::App.Run();

    // std::this_thread::sleep_for(std::chrono::seconds(6));
    test_cubenet->Stop();
    cubenet::App.Shutdown();

#ifdef ENABLE_GPERF_CPU
    ProfilerStop();
#endif

#ifdef ENABLE_GPERF_HEAP
    HeapProfilerStop();
#endif
}

int main(int argc, char* argv[]) {
    cube_os_argv = argv;
    cube_os_argc = argc;
    cubenet::SetCurrentThreadName("cube_ln_main");
    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help,h", "produce help message")(
        "conf,c",
        po::value<std::string>()->default_value("../conf/cubenet.conf"),
        "config file template")("log,l",
                                po::value<std::string>()->default_value("../conf/log.conf"),
                                "log config file")("version,v", "print version info");

    po::variables_map vm;
    po::store(parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 0;
    }

    if (vm.count("version")) {
        // std::cout << "version:0.1.0" << std::endl;
        cubenet::PrintVersion();
        auto vinfo_full = cubenet::GetCubeVersionFull();
        std::cout << "extra:" << std::endl;
        std::cout << vinfo_full << std::endl;
        return 0;
    }

    Run(vm);

    return 0;
}
