// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <memory>
#include <atomic>
#include <thread>

#include <boost/test/unit_test.hpp>

#include "include/cubenet/lightnet/session_manager.h"
#include "include/cubenet/lightnet/light_admin.h"
#include "include/cubenet/lightnet/light_context.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/common/const_define.h"
#include "test/log/logging.h"

using namespace cubenet;
using namespace cubenet::lightnet;

/**
 * @brief Test fixture for SessionManager tests
 */
struct session_manager_fixture {
    session_manager_fixture() {
        std::cout << "call session_manager_fixture() ..." << std::endl;
    }

    ~session_manager_fixture() {
        std::cout << "call ~session_manager_fixture() ..." << std::endl;
    }

    /**
     * @brief Initialize LightNetOptions with default test values
     */
    LightNetOptions InitLightNetOptions() {
        LightNetOptions options;
        options.acceptor_thread_cnt_ = DEFAULT_LIGHTNET_ACCEPTOR_THREAD_CNT;
        options.handler_thread_cnt_ = DEFAULT_LIGHTNET_HANDLER_THREAD_CNT;
        options.worker_thread_cnt_ = DEFAULT_LIGHTNET_WORKER_THREAD_CNT;
        options.idle_timeout_ = DEFAULT_LIGHTNET_IDLE_TIMEOUT;
        options.max_session_count_ = DEFAULT_LIGHTNET_MAX_SESSION_COUNT;
        options.client_max_size_ = DEFAULT_LIGHTNET_CLIENT_MAX_SIZE;
        options.max_buffer_capacity_ = DEFAULT_LIGHTNET_MAX_BUFFER_CAPACITY;
        options.keepalive_timeout_ = DEFAULT_LIGHTNET_KEEPALIVE_TIMEOUT;
        options.send_timeout_ = DEFAULT_LIGHTNET_SEND_TIMEOUT;
        options.request_timeout_ = DEFAULT_LIGHTNET_REQUEST_TIMEOUT;
        return options;
    }

    /**
     * @brief Create a LightAdminImpl for testing
     */
    LightAdminImplPtr CreateLightAdmin() {
        LightNetOptions options = InitLightNetOptions();
        auto light_admin = std::make_shared<LightAdminImpl>();
        light_admin->Initialize(options, nullptr);
        return light_admin;
    }
};

BOOST_FIXTURE_TEST_SUITE(SessionManagerTests, session_manager_fixture)

/**
 * @brief Test SessionManager constructor with valid parameters
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsConstructorTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsConstructorTest");

    std::cout << "run case begin SessionManagerTestsConstructorTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    LightAdminImplPtr light_admin = CreateLightAdmin();

    // Create SessionManager - this should not throw
    SessionManager session_manager(options, light_admin);

    BOOST_CHECK(true);

    std::cout << "run case end SessionManagerTestsConstructorTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsConstructorTest");
}

/**
 * @brief Test SessionManager::RegisterHttpOpenHandler
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsRegisterHttpOpenHandlerTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsRegisterHttpOpenHandlerTest");

    std::cout << "run case begin SessionManagerTestsRegisterHttpOpenHandlerTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    std::atomic<bool> handler_called{false};
    HttpOpenHandler handler = [&handler_called](const std::shared_ptr<HttpLightContext>& ctx) {
        handler_called.store(true);
    };

    // First registration should succeed
    BOOST_CHECK(session_manager.RegisterHttpOpenHandler(handler) == true);

    // Second registration should fail (already registered)
    HttpOpenHandler handler2 = [](const std::shared_ptr<HttpLightContext>& ctx) {
    };
    BOOST_CHECK(session_manager.RegisterHttpOpenHandler(handler2) == false);

    std::cout << "run case end SessionManagerTestsRegisterHttpOpenHandlerTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsRegisterHttpOpenHandlerTest");
}

/**
 * @brief Test SessionManager::RegisterHttpMessageHandler
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsRegisterHttpMessageHandlerTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsRegisterHttpMessageHandlerTest");

    std::cout << "run case begin SessionManagerTestsRegisterHttpMessageHandlerTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    HttpMessageHandler handler = [](const std::shared_ptr<HttpLightContext>& ctx) {
    };

    // First registration should succeed
    BOOST_CHECK(session_manager.RegisterHttpMessageHandler(handler) == true);

    // Second registration should fail (already registered)
    HttpMessageHandler handler2 = [](const std::shared_ptr<HttpLightContext>& ctx) {
    };
    BOOST_CHECK(session_manager.RegisterHttpMessageHandler(handler2) == false);

    std::cout << "run case end SessionManagerTestsRegisterHttpMessageHandlerTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsRegisterHttpMessageHandlerTest");
}

/**
 * @brief Test SessionManager::RegisterHttpCloseHandler
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsRegisterHttpCloseHandlerTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsRegisterHttpCloseHandlerTest");

    std::cout << "run case begin SessionManagerTestsRegisterHttpCloseHandlerTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    HttpCloseHandler handler = [](const std::shared_ptr<HttpLightContext>& ctx) {
    };

    // First registration should succeed
    BOOST_CHECK(session_manager.RegisterHttpCloseHandler(handler) == true);

    // Second registration should fail (already registered)
    HttpCloseHandler handler2 = [](const std::shared_ptr<HttpLightContext>& ctx) {
    };
    BOOST_CHECK(session_manager.RegisterHttpCloseHandler(handler2) == false);

    std::cout << "run case end SessionManagerTestsRegisterHttpCloseHandlerTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsRegisterHttpCloseHandlerTest");
}

/**
 * @brief Test SessionManager::RegisterWsOpenHandler
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsRegisterWsOpenHandlerTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsRegisterWsOpenHandlerTest");

    std::cout << "run case begin SessionManagerTestsRegisterWsOpenHandlerTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    WsOpenHandler handler = [](const std::shared_ptr<WsLightContext>& ctx) {
    };

    // First registration should succeed
    BOOST_CHECK(session_manager.RegisterWsOpenHandler(handler) == true);

    // Second registration should fail (already registered)
    WsOpenHandler handler2 = [](const std::shared_ptr<WsLightContext>& ctx) {
    };
    BOOST_CHECK(session_manager.RegisterWsOpenHandler(handler2) == false);

    std::cout << "run case end SessionManagerTestsRegisterWsOpenHandlerTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsRegisterWsOpenHandlerTest");
}

/**
 * @brief Test SessionManager::RegisterWsMessageHandler
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsRegisterWsMessageHandlerTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsRegisterWsMessageHandlerTest");

    std::cout << "run case begin SessionManagerTestsRegisterWsMessageHandlerTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    WsMessageHandler handler = [](const std::shared_ptr<WsLightContext>& ctx) {
    };

    // First registration should succeed
    BOOST_CHECK(session_manager.RegisterWsMessageHandler(handler) == true);

    // Second registration should fail (already registered)
    WsMessageHandler handler2 = [](const std::shared_ptr<WsLightContext>& ctx) {
    };
    BOOST_CHECK(session_manager.RegisterWsMessageHandler(handler2) == false);

    std::cout << "run case end SessionManagerTestsRegisterWsMessageHandlerTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsRegisterWsMessageHandlerTest");
}

/**
 * @brief Test SessionManager::RegisterWsCloseHandler
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsRegisterWsCloseHandlerTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsRegisterWsCloseHandlerTest");

    std::cout << "run case begin SessionManagerTestsRegisterWsCloseHandlerTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    WsCloseHandler handler = [](const std::shared_ptr<WsLightContext>& ctx, uint16_t code, std::string_view reason) {
    };

    // First registration should succeed
    BOOST_CHECK(session_manager.RegisterWsCloseHandler(handler) == true);

    // Second registration should fail (already registered)
    WsCloseHandler handler2 = [](const std::shared_ptr<WsLightContext>& ctx, uint16_t code, std::string_view reason) {
    };
    BOOST_CHECK(session_manager.RegisterWsCloseHandler(handler2) == false);

    std::cout << "run case end SessionManagerTestsRegisterWsCloseHandlerTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsRegisterWsCloseHandlerTest");
}

/**
 * @brief Test SessionManager::Start and Stop with minimal configuration
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsStartTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsStartTest");

    std::cout << "run case begin SessionManagerTestsStartTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    options.handler_thread_cnt_ = 1;
    options.worker_thread_cnt_ = 0;

    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    BOOST_CHECK(session_manager.Start() == true);
    BOOST_CHECK(session_manager.Stop() == true);

    std::cout << "run case end SessionManagerTestsStartTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsStartTest");
}

/**
 * @brief Test SessionManager::GetIoThreadCount
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsGetIoThreadCountTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsGetIoThreadCountTest");

    std::cout << "run case begin SessionManagerTestsGetIoThreadCountTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    options.handler_thread_cnt_ = 2;

    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    // Before Start, io_thread_count_ is 0
    BOOST_CHECK(session_manager.GetIoThreadCount() == 0);

    BOOST_CHECK(session_manager.Start() == true);

    // After Start, GetIoThreadCount returns the configured value
    BOOST_CHECK(session_manager.GetIoThreadCount() == 2);

    session_manager.Stop();

    std::cout << "run case end SessionManagerTestsGetIoThreadCountTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsGetIoThreadCountTest");
}

/**
 * @brief Test SessionManager with handler_thread_cnt = 0
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsZeroThreadsTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsZeroThreadsTest");

    std::cout << "run case begin SessionManagerTestsZeroThreadsTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    options.handler_thread_cnt_ = 0;
    options.worker_thread_cnt_ = 0;

    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    BOOST_CHECK(session_manager.Start() == true);
    BOOST_CHECK(session_manager.GetIoThreadCount() == 0);

    session_manager.Stop();

    std::cout << "run case end SessionManagerTestsZeroThreadsTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsZeroThreadsTest");
}

/**
 * @brief Test multiple handler registrations (ensure only first is accepted)
 */
BOOST_AUTO_TEST_CASE(SessionManagerTestsMultipleHandlerRegistrationTest) {
    CUBE_LOG_DEBUG("run case begin SessionManagerTestsMultipleHandlerRegistrationTest");

    std::cout << "run case begin SessionManagerTestsMultipleHandlerRegistrationTest" << std::endl;

    LightNetOptions options = InitLightNetOptions();
    options.handler_thread_cnt_ = 1;

    LightAdminImplPtr light_admin = CreateLightAdmin();
    SessionManager session_manager(options, light_admin);

    std::atomic<bool> http_open_called{false};

    HttpOpenHandler http_open_handler = [&http_open_called](const std::shared_ptr<HttpLightContext>& ctx) {
        http_open_called.store(true);
    };

    BOOST_CHECK(session_manager.RegisterHttpOpenHandler(http_open_handler) == true);

    // Try to register again - should fail
    HttpOpenHandler http_open_handler2 = [](const std::shared_ptr<HttpLightContext>& ctx) {
    };
    BOOST_CHECK(session_manager.RegisterHttpOpenHandler(http_open_handler2) == false);

    std::cout << "run case end SessionManagerTestsMultipleHandlerRegistrationTest" << std::endl;
    CUBE_LOG_DEBUG("run case end SessionManagerTestsMultipleHandlerRegistrationTest");
}

BOOST_AUTO_TEST_SUITE_END()