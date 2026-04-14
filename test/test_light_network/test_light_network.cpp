// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <unistd.h>

#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <unordered_map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
// #include <boost/stacktrace.hpp>

#include "include/cubenet/light_network/light_network.h"
#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_utils/test_utils.h"
#include "include/cubenet/common/const_define.h"
#include "include/cubenet/transport/deliver_session.h"
#include "src/crypto/mycrypto.h"
#include "test/test_light_network/test_http_client.h"
#include "test/test_light_network/test_http_server.h"
#include "test/test_light_network/test_ws_client.h"

using namespace cubenet;
using namespace cubenet::lightnet;

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

struct test_light_network_fixture {
    test_light_network_fixture() {
        std::cout << "call test_light_network_fixture() ..." << std::endl;
    }

    ~test_light_network_fixture() {
        stop();
        std::cout << "call ~test_light_network_fixture() ..." << std::endl;
    }

  public:
    bool Init(UtParams utparams) {
        std::string node_config = UpdateConfig(utparams);
        if (node_config.empty()) {
            std::cerr << "node_config empty for index:" << utparams.index << " first_port:" << utparams.first_port
                      << std::endl;
            return false;
        }

        std::cout << "node_config:" << node_config << std::endl;

        light_net_ = std::make_shared<TestLightNet>();
        return light_net_->Startup(node_config);
    }

    void stop() {
        std::cout << "call stop() ..." << std::endl;
        if (light_net_) {
            light_net_->Shutdown();
            light_net_.reset();
        }
    }

  public:
    std::shared_ptr<TestLightNet> light_net_;
};

BOOST_FIXTURE_TEST_SUITE(LightNetworkTests, test_light_network_fixture)

BOOST_AUTO_TEST_CASE(LightNetworkTestsExceptions) {
    CUBE_LOG_DEBUG("run case begin LightNetworkTestsExceptions");

    std::cout << "run case begin LightNetworkTestsExceptions" << std::endl;

    std::shared_ptr<TestLightNet> tmp_light_net1 = std::make_shared<TestLightNet>();
    BOOST_CHECK(!tmp_light_net1->Startup(""));

    std::shared_ptr<TestLightNet> tmp_light_net2 = std::make_shared<TestLightNet>();
    BOOST_CHECK(!tmp_light_net2->Startup("invalid json config"));

    std::cout << "run case end LightNetworkTestsExceptions" << std::endl;

    CUBE_LOG_DEBUG("run case end LightNetworkTestsExceptions");
}

BOOST_AUTO_TEST_CASE(LightNetworkTestsHello) {
    CUBE_LOG_DEBUG("run case begin LightNetworkTestsHello");

    std::cout << "run case begin LightNetworkTestsHello" << std::endl;
    UtParams utparams{};
    utparams.index = 0;
    Init(utparams);

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    TestHttpClient http_client("127.0.0.1", 48080);
    BOOST_CHECK(http_client.Hello());

    std::cout << "run case end LightNetworkTestsHello" << std::endl;

    CUBE_LOG_DEBUG("run case end LightNetworkTestsHello");
}

BOOST_AUTO_TEST_CASE(LightNetworkTestsEcho) {
    CUBE_LOG_DEBUG("run case begin LightNetworkTestsEcho");

    std::cout << "run case begin LightNetworkTestsEcho" << std::endl;
    UtParams utparams{};
    utparams.index = 0;
    Init(utparams);

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    TestHttpClient http_client("127.0.0.1", 48080);

    std::string echo_str = cubenet::HexEncode(cubenet::RandomString(512));
    BOOST_CHECK(http_client.Echo(echo_str) == echo_str);

    for (uint32_t i = 0; i < 100; ++i) {
        BOOST_CHECK(http_client.Echo(echo_str) == echo_str);
    }

    std::cout << "run case end LightNetworkTestsEcho" << std::endl;

    CUBE_LOG_DEBUG("run case end LightNetworkTestsEcho");
}

BOOST_AUTO_TEST_CASE(LightNetworkTestsAdminHello) {
    CUBE_LOG_DEBUG("run case begin LightNetworkTestsAdminHello");

    std::cout << "run case begin LightNetworkTestsAdminHello" << std::endl;
    UtParams utparams{};
    utparams.index = 0;
    Init(utparams);

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    TestHttpClient http_client("127.0.0.1", 48080);

    auto res_body = http_client.AdminAction("hello");

    bp::ptree res_root;
    std::stringstream ss;
    ss << res_body;
    bp::read_json<boost::property_tree::ptree>(ss, res_root);

    auto status = res_root.get_child("response").get<std::string>("status");
    BOOST_CHECK(status == "ok");

    std::cout << "run case end LightNetworkTestsAdminHello" << std::endl;

    CUBE_LOG_DEBUG("run case end LightNetworkTestsAdminHello");
}

BOOST_AUTO_TEST_CASE(LightNetworkTestsAdminEcho) {
    CUBE_LOG_DEBUG("run case begin LightNetworkTestsAdminEcho");

    std::cout << "run case begin LightNetworkTestsAdminEcho" << std::endl;
    UtParams utparams{};
    utparams.index = 0;
    Init(utparams);

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    TestHttpClient http_client("127.0.0.1", 48080);
    auto res_body = http_client.AdminAction("echo");

    bp::ptree res_root;
    std::stringstream ss;
    ss << res_body;
    bp::read_json<boost::property_tree::ptree>(ss, res_root);

    auto status = res_root.get_child("response").get<std::string>("status");
    BOOST_CHECK(status == "ok");

    std::cout << "run case end LightNetworkTestsAdminEcho" << std::endl;

    CUBE_LOG_DEBUG("run case end LightNetworkTestsAdminEcho");
}

BOOST_AUTO_TEST_CASE(LightNetworkTestsWsHello) {
    CUBE_LOG_DEBUG("run case begin LightNetworkTestsWsHello");

    std::cout << "run case begin LightNetworkTestsWsHello" << std::endl;
    UtParams utparams{};
    utparams.index = 0;
    Init(utparams);

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    TestWsClient ws_client("127.0.0.1", 48081);
    BOOST_CHECK(ws_client.Hello());

    std::cout << "run case end LightNetworkTestsWsHello" << std::endl;

    CUBE_LOG_DEBUG("run case end LightNetworkTestsWsHello");
}

BOOST_AUTO_TEST_CASE(LightNetworkTestsWsEcho) {
    CUBE_LOG_DEBUG("run case begin LightNetworkTestsWsEcho");

    std::cout << "run case begin LightNetworkTestsWsEcho" << std::endl;
    UtParams utparams{};
    utparams.index = 0;
    Init(utparams);

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    TestWsClient ws_client("127.0.0.1", 48081);

    std::string echo_str = cubenet::HexEncode(cubenet::RandomString(512));
    BOOST_CHECK(ws_client.Echo(echo_str) == echo_str);

    std::cout << "run case end LightNetworkTestsWsEcho" << std::endl;

    CUBE_LOG_DEBUG("run case end LightNetworkTestsWsEcho");
}

BOOST_AUTO_TEST_CASE(LightNetworkTestsAsyncWsHello) {
    CUBE_LOG_DEBUG("run case begin LightNetworkTestsAsyncWsHello");

    std::cout << "run case begin LightNetworkTestsAsyncWsHello" << std::endl;
    UtParams utparams{};
    utparams.index = 0;
    Init(utparams);

    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // Use condition variable to wait for async operation completion
    std::mutex mtx;
    std::condition_variable cv;
    bool test_done = false;
    bool test_success = false;
    std::string test_response;
    boost::system::error_code test_ec;

    // Create io_context and client
    boost::asio::io_context ioc;
    TestWsClientAsync ws_client(ioc, "127.0.0.1", 48081);

    // Use new API with on_error callback
    ws_client.hello(
        [&mtx, &cv, &test_done, &test_success, &test_response, &test_ec](bool success,
                                                                         const std::string& response,
                                                                         const boost::system::error_code& ec) {
            test_success = success;
            test_response = response;
            test_ec = ec;
            test_done = true;
            if (success) {
                std::cout << "Async WS Hello: OK, response: " << response << std::endl;
            } else {
                std::cout << "Async WS Hello: FAIL, response: " << response << ", ec: " << ec.message() << std::endl;
            }
            cv.notify_one();
        },
        // on_error callback: handle underlying async errors
        [&mtx, &cv, &test_done, &test_success](const boost::system::error_code& ec) {
            std::cerr << "Async WS Hello underlying error: " << ec.message() << std::endl;
            {
                std::unique_lock<std::mutex> lock(mtx);
                test_success = false;
                test_done = true;
            }
            cv.notify_one();
        });

    // Run event loop in a separate thread
    std::thread io_thread([&ioc]() {
        ioc.run();
    });

    // Use condition variable to wait for async operation completion
    {
        std::unique_lock<std::mutex> lock(mtx);
        cv.wait(lock, [&test_done] {
            return test_done;
        });
    }

    // Stop io_context and wait for thread to finish
    ioc.stop();
    io_thread.join();

    BOOST_CHECK(test_success);
    if (!test_success) {
        std::cout << "Error details: " << test_response << ", ec: " << test_ec.message() << std::endl;
    }

    std::cout << "run case end LightNetworkTestsAsyncWsHello" << std::endl;

    CUBE_LOG_DEBUG("run case end LightNetworkTestsAsyncWsHello");
}

BOOST_AUTO_TEST_SUITE_END()