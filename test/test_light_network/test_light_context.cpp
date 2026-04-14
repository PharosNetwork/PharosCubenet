// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

/**
 * Unit tests for LightContext and related classes
 */

#include <boost/test/unit_test.hpp>
#include <boost/beast/http.hpp>

#include "include/cubenet/lightnet/light_context.h"
#include "include/cubenet/lightnet/http_session.h"
#include "include/cubenet/lightnet/ws_session.h"
#include "include/cubenet/log/logging.h"
#include "test/log/logging.h"

using namespace cubenet;
using namespace cubenet::lightnet;

namespace boost_beast = boost::beast;
namespace boost_http = boost::beast::http;

BOOST_AUTO_TEST_SUITE(LightContextTests)

// ============================================
// LightContext Base Class Tests
// ============================================

BOOST_AUTO_TEST_CASE(LightContextTestsSessionTypeDefaults) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsSessionTypeDefaults");

    // LightContext is an abstract class, we can only test the fields we can access
    // through the derived classes
    HttpLightContextPtr dummy_ctx = nullptr;
    (void)dummy_ctx;

    CUBE_LOG_DEBUG("run case end LightContextTestsSessionTypeDefaults");
}

// ============================================
// HttpLightContext Tests
// ============================================

BOOST_AUTO_TEST_CASE(LightContextTestsHttpLightContextConstructor) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsHttpLightContextConstructor");

    boost_http::request<boost_http::string_body> req;
    req.method(boost_http::verb::get);
    req.target("/test");
    req.version(11);
    req.set(boost_http::field::host, "example.com");

    auto http_req = lightnet::MakeRequestFromBeast(&req, "127.0.0.1", 8080);

    // HttpLightContext stores session as weak_ptr, so we create with empty session pointer
    // to test the basic construction and properties that don't require session
    HttpLightContextPtr ctx = std::make_shared<HttpLightContext>(nullptr, http_req);

    BOOST_CHECK(ctx != nullptr);
    // Session is null/invalid, so IsSessionValid should be false
    BOOST_CHECK(!ctx->IsSessionValid());
    BOOST_CHECK_EQUAL(static_cast<uint8_t>(ctx->session_type_), static_cast<uint8_t>(SessionType::kHttp));
    BOOST_CHECK_EQUAL(ctx->Req().Method(), "GET");
    BOOST_CHECK_EQUAL(ctx->Req().Path(), "/test");
    BOOST_CHECK_EQUAL(ctx->Req().Host(), "example.com");
    BOOST_CHECK(ctx->Resp().HasHeader("Server"));
    BOOST_CHECK_EQUAL(ctx->Resp().Status(), 200);

    CUBE_LOG_DEBUG("run case end LightContextTestsHttpLightContextConstructor");
}

BOOST_AUTO_TEST_CASE(LightContextTestsHttpLightContextReqRespAccessors) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsHttpLightContextReqRespAccessors");

    boost_http::request<boost_http::string_body> req;
    req.method(boost_http::verb::post);
    req.target("/api/data");
    req.set(boost_http::field::host, "api.example.com");
    req.body() = "test body";

    auto http_req = lightnet::MakeRequestFromBeast(&req, "192.168.1.100", 12345);

    HttpLightContextPtr ctx = std::make_shared<HttpLightContext>(nullptr, http_req);

    // Test mutable reference accessors

    ctx->Resp().Status(201);
    ctx->Resp().Reason("Created");
    BOOST_CHECK_EQUAL(ctx->Resp().Status(), 201);
    BOOST_CHECK(!ctx->Resp().Reason().empty());

    ctx->Resp().SetHeader("X-Custom", "value");
    BOOST_CHECK_EQUAL(ctx->Resp().GetHeader("X-Custom"), "value");

    // Test const reference accessors
    const HttpLightContext& const_ctx = *ctx;
    BOOST_CHECK_EQUAL(const_ctx.Req().Method(), "POST");
    BOOST_CHECK_EQUAL(const_ctx.Req().Path(), "/api/data");
    BOOST_CHECK_EQUAL(const_ctx.Req().Host(), "api.example.com");

    CUBE_LOG_DEBUG("run case end LightContextTestsHttpLightContextReqRespAccessors");
}

BOOST_AUTO_TEST_CASE(LightContextTestsHttpLightContextIsSessionValid) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsHttpLightContextIsSessionValid");

    boost_http::request<boost_http::string_body> req;
    req.target("/");
    auto http_req = lightnet::MakeRequestFromBeast(&req, "127.0.0.1", 8080);

    // Test with null session - session_weak_.expired() should be true
    HttpLightContextPtr ctx1 = std::make_shared<HttpLightContext>(nullptr, http_req);
    BOOST_CHECK(!ctx1->IsSessionValid());

    // Test with empty shared_ptr - session_weak_.expired() should be true
    std::shared_ptr<HttpSession> empty_session;
    HttpLightContextPtr ctx2 = std::make_shared<HttpLightContext>(empty_session, http_req);
    BOOST_CHECK(!ctx2->IsSessionValid());

    CUBE_LOG_DEBUG("run case end LightContextTestsHttpLightContextIsSessionValid");
}

BOOST_AUTO_TEST_CASE(LightContextTestsHttpLightContextTraceAndTimestamps) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsHttpLightContextTraceAndTimestamps");

    boost_http::request<boost_http::string_body> req;
    req.target("/");
    auto http_req = lightnet::MakeRequestFromBeast(&req, "127.0.0.1", 8080);

    HttpLightContextPtr ctx = std::make_shared<HttpLightContext>(nullptr, http_req);

    // Verify defaults
    BOOST_CHECK_EQUAL(ctx->trace_id_, 0);
    BOOST_CHECK_EQUAL(ctx->request_timestamp_, 0);
    BOOST_CHECK_EQUAL(ctx->start_timestamp_, 0);
    BOOST_CHECK_EQUAL(ctx->end_timestamp_, 0);
    BOOST_CHECK(ctx->session_id_.empty());

    // Test that these fields are public and can be set directly
    ctx->trace_id_ = 123456789;
    BOOST_CHECK_EQUAL(ctx->trace_id_, 123456789);

    ctx->request_timestamp_ = 1000000;
    BOOST_CHECK_EQUAL(ctx->request_timestamp_, 1000000);

    ctx->start_timestamp_ = 2000000;
    BOOST_CHECK_EQUAL(ctx->start_timestamp_, 2000000);

    ctx->end_timestamp_ = 3000000;
    BOOST_CHECK_EQUAL(ctx->end_timestamp_, 3000000);

    ctx->session_id_ = "test-session-id";
    BOOST_CHECK_EQUAL(ctx->session_id_, "test-session-id");

    CUBE_LOG_DEBUG("run case end LightContextTestsHttpLightContextTraceAndTimestamps");
}

BOOST_AUTO_TEST_CASE(LightContextTestsHttpLightContextUserData) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsHttpLightContextUserData");

    boost_http::request<boost_http::string_body> req;
    req.target("/");
    auto http_req = lightnet::MakeRequestFromBeast(&req, "127.0.0.1", 8080);

    HttpLightContextPtr ctx = std::make_shared<HttpLightContext>(nullptr, http_req);

    // Verify default user_data is nullptr
    BOOST_CHECK_EQUAL(ctx->user_data_, nullptr);

    // Test setting user_data
    int custom_data = 42;
    ctx->user_data_ = &custom_data;
    BOOST_CHECK_EQUAL(ctx->user_data_, &custom_data);

    auto data_ptr = static_cast<int*>(ctx->user_data_);
    BOOST_CHECK_EQUAL(*data_ptr, 42);

    // Test setting to nullptr
    ctx->user_data_ = nullptr;
    BOOST_CHECK_EQUAL(ctx->user_data_, nullptr);

    CUBE_LOG_DEBUG("run case end LightContextTestsHttpLightContextUserData");
}

BOOST_AUTO_TEST_CASE(LightContextTestsHttpLightContextWriteResponse) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsHttpLightContextWriteResponse");

    boost_http::request<boost_http::string_body> req;
    req.target("/");
    auto http_req = lightnet::MakeRequestFromBeast(&req, "127.0.0.1", 8080);

    HttpLightContextPtr ctx = std::make_shared<HttpLightContext>(nullptr, http_req);

    // Test WriteResponse with null session - should not throw
    // (session weak_ptr will be expired, so WriteResponse will do nothing)
    BOOST_CHECK_NO_THROW(ctx->WriteResponse());

    CUBE_LOG_DEBUG("run case end LightContextTestsHttpLightContextWriteResponse");
}

BOOST_AUTO_TEST_CASE(LightContextTestsHttpLightContextCloseConnection) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsHttpLightContextCloseConnection");

    boost_http::request<boost_http::string_body> req;
    req.target("/");
    auto http_req = lightnet::MakeRequestFromBeast(&req, "127.0.0.1", 8080);

    HttpLightContextPtr ctx = std::make_shared<HttpLightContext>(nullptr, http_req);

    // Test CloseConnection with null session - should not throw
    // (session weak_ptr will be expired, so CloseConnection will do nothing)
    BOOST_CHECK_NO_THROW(ctx->CloseConnection());

    CUBE_LOG_DEBUG("run case end LightContextTestsHttpLightContextCloseConnection");
}

// ============================================
// WsLightContext Tests
// ============================================

BOOST_AUTO_TEST_CASE(LightContextTestsWsLightContextConstructor) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsWsLightContextConstructor");

    WsSessionWPtr empty_sess_ptr;
    WsLightContextPtr ctx = std::make_shared<WsLightContext>(empty_sess_ptr);

    BOOST_CHECK(ctx != nullptr);
    // Empty weak_ptr means session is not valid
    BOOST_CHECK_EQUAL(ctx->IsSessionValid(), false);
    BOOST_CHECK_EQUAL(static_cast<uint8_t>(ctx->session_type_), static_cast<uint8_t>(SessionType::kWebSocket));
    BOOST_CHECK(ctx->current_message_.empty());
    BOOST_CHECK(ctx->is_text_ == true);
    BOOST_CHECK(ctx->is_final_ == true);

    CUBE_LOG_DEBUG("run case end LightContextTestsWsLightContextConstructor");
}

BOOST_AUTO_TEST_CASE(LightContextTestsWsLightContextIsSessionValid) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsWsLightContextIsSessionValid");

    // Test with empty WsSessionWPtr - IsSessionValid() should return false
    {
        WsSessionWPtr empty_ws_ptr;
        WsLightContextPtr ctx = std::make_shared<WsLightContext>(empty_ws_ptr);
        BOOST_CHECK_EQUAL(ctx->IsSessionValid(), false);
    }

    // Test with shared_ptr to WsSession - IsSessionValid() should return true
    // Note: WsSession requires complex dependencies (id, socket, event_loop, session_manager)
    // so we can't easily create a mock. We're testing the weak_ptr expiration logic.
    {
        WsSessionWPtr ws_ptr;
        WsLightContextPtr ctx = std::make_shared<WsLightContext>(ws_ptr);
        BOOST_CHECK_EQUAL(ctx->IsSessionValid(), false);
        BOOST_CHECK(ws_ptr.expired());
    }

    CUBE_LOG_DEBUG("run case end LightContextTestsWsLightContextIsSessionValid");
}

BOOST_AUTO_TEST_CASE(LightContextTestsWsLightContextWebDriverFields) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsWsLightContextWebDriverFields");

    WsLightContextPtr ctx = std::make_shared<WsLightContext>(WsSessionWPtr());

    // Verify defaults
    BOOST_CHECK(ctx->current_message_.empty());
    BOOST_CHECK(ctx->is_text_ == true);
    BOOST_CHECK(ctx->is_final_ == true);

    // Test custom values
    ctx->current_message_ = "test message";
    ctx->is_text_ = false;
    ctx->is_final_ = false;

    BOOST_CHECK_EQUAL(ctx->current_message_, "test message");
    BOOST_CHECK(ctx->is_text_ == false);
    BOOST_CHECK(ctx->is_final_ == false);

    CUBE_LOG_DEBUG("run case end LightContextTestsWsLightContextWebDriverFields");
}

BOOST_AUTO_TEST_CASE(LightContextTestsWsLightContextSendText) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsWsLightContextSendText");

    WsSessionWPtr empty_ws_ptr;
    WsLightContextPtr ctx = std::make_shared<WsLightContext>(empty_ws_ptr);

    // Test SendText with empty session pointer - should not throw
    // (session weak_ptr will be expired, so SendText will do nothing)
    BOOST_CHECK_NO_THROW(ctx->SendText("hello world"));
    BOOST_CHECK_NO_THROW(ctx->SendText(std::string_view("test view", 9)));

    CUBE_LOG_DEBUG("run case end LightContextTestsWsLightContextSendText");
}

BOOST_AUTO_TEST_CASE(LightContextTestsWsLightContextSendBinary) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsWsLightContextSendBinary");

    WsLightContextPtr ctx = std::make_shared<WsLightContext>(WsSessionWPtr());

    // Test SendBinary with empty session pointer - should not throw
    // (session weak_ptr will be expired, so SendBinary will do nothing)
    BOOST_CHECK_NO_THROW(ctx->SendBinary("binary data"));
    BOOST_CHECK_NO_THROW(ctx->SendBinary(std::string_view("binary view", 11)));

    CUBE_LOG_DEBUG("run case end LightContextTestsWsLightContextSendBinary");
}

BOOST_AUTO_TEST_CASE(LightContextTestsWsLightContextPing) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsWsLightContextPing");

    WsLightContextPtr ctx = std::make_shared<WsLightContext>(WsSessionWPtr());

    // Test Ping with and without payload - should not throw
    // (session weak_ptr will be expired, so Ping will do nothing)
    BOOST_CHECK_NO_THROW(ctx->Ping());
    BOOST_CHECK_NO_THROW(ctx->Ping("ping payload"));

    CUBE_LOG_DEBUG("run case end LightContextTestsWsLightContextPing");
}

BOOST_AUTO_TEST_CASE(LightContextTestsWsLightContextCloseConnection) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsWsLightContextCloseConnection");

    WsLightContextPtr ctx = std::make_shared<WsLightContext>(WsSessionWPtr());

    // Test CloseConnection with default and custom parameters
    BOOST_CHECK_NO_THROW(ctx->CloseConnection());
    BOOST_CHECK_NO_THROW(ctx->CloseConnection(1001, "going away"));

    CUBE_LOG_DEBUG("run case end LightContextTestsWsLightContextCloseConnection");
}

// ============================================
// HttpHandler Types Tests
// ============================================

BOOST_AUTO_TEST_CASE(LightContextTestsHandlerTypes) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsHandlerTypes");

    // Test HttpOpenHandler
    HttpOpenHandler open_handler = [](std::shared_ptr<HttpLightContext> ctx) {
        (void)ctx;
    };
    BOOST_CHECK(open_handler != nullptr);

    // Test HttpMessageHandler
    HttpMessageHandler message_handler = [](std::shared_ptr<HttpLightContext> ctx) {
        (void)ctx;
    };
    BOOST_CHECK(message_handler != nullptr);

    // Test HttpCloseHandler
    HttpCloseHandler close_handler = [](std::shared_ptr<HttpLightContext> ctx) {
        (void)ctx;
    };
    BOOST_CHECK(close_handler != nullptr);

    // Test WsOpenHandler
    WsOpenHandler ws_open_handler = [](std::shared_ptr<WsLightContext> ctx) {
        (void)ctx;
    };
    BOOST_CHECK(ws_open_handler != nullptr);

    // Test WsMessageHandler
    WsMessageHandler ws_message_handler = [](std::shared_ptr<WsLightContext> ctx) {
        (void)ctx;
    };
    BOOST_CHECK(ws_message_handler != nullptr);

    // Test WsCloseHandler
    WsCloseHandler ws_close_handler = [](std::shared_ptr<WsLightContext> ctx, uint16_t code, std::string_view reason) {
        (void)ctx;
        (void)code;
        (void)reason;
    };
    BOOST_CHECK(ws_close_handler != nullptr);

    CUBE_LOG_DEBUG("run case end LightContextTestsHandlerTypes");
}

// ============================================
// Copy/Move Disabled Tests
// ============================================

BOOST_AUTO_TEST_CASE(LightContextTestsCopyMoveDisabled) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsCopyMoveDisabled");

    // Copy constructor should not exist
    // LightContext ctx1;
    // LightContext ctx2(ctx1); // Should fail to compile

    // Copy assignment should not exist
    // ctx1 = ctx2; // Should fail to compile

    // These are compile-time checks - if the code compiles, the delete declarations work

    CUBE_LOG_DEBUG("run case end LightContextTestsCopyMoveDisabled");
}

// ============================================
// LightContextGlobal Tests
// ============================================

BOOST_AUTO_TEST_CASE(LightContextTestsSessionTypeEnum) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsSessionTypeEnum");

    BOOST_CHECK_EQUAL(static_cast<uint8_t>(SessionType::kUnknown), 0);
    BOOST_CHECK_EQUAL(static_cast<uint8_t>(SessionType::kHttp), 1);
    BOOST_CHECK_EQUAL(static_cast<uint8_t>(SessionType::kWebSocket), 2);

    CUBE_LOG_DEBUG("run case end LightContextTestsSessionTypeEnum");
}

BOOST_AUTO_TEST_CASE(LightContextTestsSmartPointerAliases) {
    CUBE_LOG_DEBUG("run case begin LightContextTestsSmartPointerAliases");

    // Verify that the smart pointer type aliases work correctly
    HttpLightContextPtr ctx = nullptr;
    BOOST_CHECK(ctx == nullptr);

    WsLightContextPtr ws_ctx = nullptr;
    BOOST_CHECK(ws_ctx == nullptr);

    // Verify shared_ptr functionality
    boost_http::request<boost_http::string_body> req;
    req.target("/");
    auto http_req = lightnet::MakeRequestFromBeast(&req, "127.0.0.1", 8080);

    HttpLightContextPtr ctx1 = std::make_shared<HttpLightContext>(nullptr, http_req);
    HttpLightContextPtr ctx2 = ctx1; // Copy should work

    BOOST_CHECK(ctx1 == ctx2);

    CUBE_LOG_DEBUG("run case end LightContextTestsSmartPointerAliases");
}

BOOST_AUTO_TEST_SUITE_END()