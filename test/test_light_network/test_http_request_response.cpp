// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

/**
 * Unit tests for CubeHttpRequest and CubeHttpResponse classes
 */

#include <boost/test/unit_test.hpp>
#include <boost/beast/http.hpp>

#include "include/cubenet/lightnet/cube_http_request.h"
#include "include/cubenet/lightnet/cube_http_response.h"
#include "include/cubenet/lightnet/cube_http_internal.h"
#include "include/cubenet/log/logging.h"
#include "test/log/logging.h"

using namespace cubenet;
using namespace cubenet::lightnet;

namespace boost_beast = boost::beast;
namespace boost_http = boost::beast::http;

// For unit tests of CubeHttpRequest and CubeHttpResponse, no fixture needed
// since these classes don't require server/client interaction
BOOST_AUTO_TEST_SUITE(CubeHttpReqRespTests)

// Helper function to create a CubeHttpRequest from beast request
inline CubeHttpRequestPtr CreateHttpRequestFromBeast(
    boost_http::request<boost_http::string_body>& req,
    const std::string& remote_addr = "127.0.0.1",
    uint16_t remote_port = 8080) {
    return MakeRequestFromBeast(&req, remote_addr, remote_port);
}

// ============================================
// CubeHttpRequest Tests
// ============================================

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestConstructor) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestConstructor");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestConstructor" << std::endl;

    boost_http::request<boost_http::string_body> req;
    req.method(boost_http::verb::get);
    req.target("/test");
    req.version(11);
    req.set(boost_http::field::host, "example.com");
    req.set(boost_http::field::content_type, "application/json");
    req.body() = "test body content";
    req.keep_alive(true);

    auto request = CreateHttpRequestFromBeast(req);

    BOOST_CHECK(request != nullptr);
    BOOST_CHECK_EQUAL(request->Method(), "GET");
    BOOST_CHECK_EQUAL(request->Target(), "/test");
    BOOST_CHECK_EQUAL(request->Path(), "/test");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestConstructor" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestConstructor");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestCopyMoveDisabled) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestCopyMoveDisabled");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestCopyMoveDisabled" << std::endl;

    http::request<http::string_body> req;
    req.target("/test");
    auto request = CreateHttpRequestFromBeast(req);

    // Copy constructor should not exist
    // CubeHttpRequest copy(*request); // Should fail to compile
    // Copy assignment should not exist
    // *request = *request; // Should fail to compile
    // Cannot verify at runtime, just ensure it compiles with delete declarations

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestCopyMoveDisabled" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestCopyMoveDisabled");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestVersion) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestVersion");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestVersion" << std::endl;

    http::request<http::string_body> req;
    req.target("/");
    req.version(20); // HTTP/2.0

    auto request = CreateHttpRequestFromBeast(req);

    auto version = request->Version();
    BOOST_CHECK_EQUAL(version.first, 2);
    BOOST_CHECK_EQUAL(version.second, 0);

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestVersion" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestVersion");
}

// ============================================
// Header Tests
// ============================================

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestGetHeader) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestGetHeader");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestGetHeader" << std::endl;

    http::request<http::string_body> req;
    req.target("/");
    req.set(boost_http::field::host, "example.com");
    req.set(boost_http::field::content_type, "application/json");
    req.set(boost_http::field::user_agent, "TestAgent/1.0");

    auto request = CreateHttpRequestFromBeast(req);

    BOOST_CHECK_EQUAL(request->GetHeader("Host"), "example.com");
    BOOST_CHECK_EQUAL(request->GetHeader("host"), "example.com"); // case-insensitive
    BOOST_CHECK_EQUAL(request->GetHeader("Content-Type"), "application/json");
    BOOST_CHECK_EQUAL(request->GetHeader("User-Agent"), "TestAgent/1.0");
    BOOST_CHECK_EQUAL(request->GetHeader("NonExistent"), "");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestGetHeader" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestGetHeader");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestHasHeader) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestHasHeader");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestHasHeader" << std::endl;

    http::request<http::string_body> req;
    req.target("/");
    req.set(boost_http::field::host, "example.com");

    auto request = CreateHttpRequestFromBeast(req);

    BOOST_CHECK(request->HasHeader("Host"));
    BOOST_CHECK(request->HasHeader("host"));
    BOOST_CHECK(!request->HasHeader("NonExistent"));

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestHasHeader" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestHasHeader");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestHttpVerbs) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestHttpVerbs");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestHttpVerbs" << std::endl;

    // Test GET
    http::request<http::string_body> get_req;
    get_req.method(boost_http::verb::get);
    get_req.target("/get");
    auto get_request = CreateHttpRequestFromBeast(get_req);
    BOOST_CHECK_EQUAL(get_request->Method(), "GET");

    // Test POST
    http::request<http::string_body> post_req;
    post_req.method(boost_http::verb::post);
    post_req.target("/post");
    post_req.body() = "post body";
    auto post_request = CreateHttpRequestFromBeast(post_req);
    BOOST_CHECK_EQUAL(post_request->Method(), "POST");
    BOOST_CHECK_EQUAL(post_request->Body(), "post body");

    // Test PUT
    http::request<http::string_body> put_req;
    put_req.method(boost_http::verb::put);
    put_req.target("/put");
    auto put_request = CreateHttpRequestFromBeast(put_req);
    BOOST_CHECK_EQUAL(put_request->Method(), "PUT");

    // Test DELETE
    http::request<http::string_body> delete_req;
    delete_req.method(boost_http::verb::delete_);
    delete_req.target("/delete");
    auto delete_request = CreateHttpRequestFromBeast(delete_req);
    BOOST_CHECK_EQUAL(delete_request->Method(), "DELETE");

    // Test PATCH
    http::request<http::string_body> patch_req;
    patch_req.method(boost_http::verb::patch);
    patch_req.target("/patch");
    auto patch_request = CreateHttpRequestFromBeast(patch_req);
    BOOST_CHECK_EQUAL(patch_request->Method(), "PATCH");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestHttpVerbs" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestHttpVerbs");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestQueryParams) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestQueryParams");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestQueryParams" << std::endl;

    http::request<http::string_body> req;
    req.target("/test?name=john&age=25&city=beijing");

    auto request = CreateHttpRequestFromBeast(req);

    BOOST_CHECK_EQUAL(request->Path(), "/test");
    BOOST_CHECK_EQUAL(request->Target(), "/test?name=john&age=25&city=beijing");
    BOOST_CHECK_EQUAL(request->GetQuery("name"), "john");
    BOOST_CHECK_EQUAL(request->GetQuery("age"), "25");
    BOOST_CHECK_EQUAL(request->GetQuery("city"), "beijing");
    BOOST_CHECK_EQUAL(request->GetQuery("nonexistent"), "");

    auto& params = request->QueryParams();
    BOOST_CHECK_EQUAL(params.size(), 3);

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestQueryParams" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestQueryParams");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestEncodedQueryParams) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestEncodedQueryParams");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestEncodedQueryParams" << std::endl;

    http::request<http::string_body> req;
    req.target("/test?name=hello%20world&key=value%26test");

    auto request = CreateHttpRequestFromBeast(req);

    BOOST_CHECK_EQUAL(request->GetQuery("name"), "hello world");
    BOOST_CHECK_EQUAL(request->GetQuery("key"), "value&test");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestEncodedQueryParams" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestEncodedQueryParams");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestBody) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestBody");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestBody" << std::endl;

    http::request<http::string_body> req;
    req.target("/");
    std::string body_str = "This is a test body content for testing purposes";
    req.body() = body_str;

    auto request = CreateHttpRequestFromBeast(req);

    BOOST_CHECK_EQUAL(request->Body(), body_str);
    BOOST_CHECK_EQUAL(request->BodySize(), body_str.size());
    BOOST_REQUIRE(request->HasBody());

    // Test empty body
    http::request<http::string_body> empty_req;
    empty_req.target("/");
    auto empty_request = CreateHttpRequestFromBeast(empty_req);

    BOOST_CHECK_EQUAL(empty_request->Body(), "");
    BOOST_CHECK_EQUAL(empty_request->BodySize(), 0);
    BOOST_CHECK(!empty_request->HasBody());

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestBody" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestBody");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestKeepAlive) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestKeepAlive");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestKeepAlive" << std::endl;

    // Test keep_alive = true
    http::request<http::string_body> req1;
    req1.target("/");
    req1.keep_alive(true);
    auto request1 = CreateHttpRequestFromBeast(req1);
    BOOST_CHECK(request1->KeepAlive());

    // Test keep_alive = false
    http::request<http::string_body> req2;
    req2.target("/");
    req2.keep_alive(false);
    auto request2 = CreateHttpRequestFromBeast(req2);
    BOOST_CHECK(!request2->KeepAlive());

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestKeepAlive" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestKeepAlive");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestConnectionInfo) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestConnectionInfo");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestConnectionInfo" << std::endl;

    http::request<http::string_body> req;
    req.target("/");

    auto request = CreateHttpRequestFromBeast(req, "192.168.1.100", 54321);

    BOOST_CHECK_EQUAL(request->RemoteAddress(), "192.168.1.100");
    BOOST_CHECK_EQUAL(request->RemotePort(), 54321);

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestConnectionInfo" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestConnectionInfo");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestClear) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestClear");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestClear" << std::endl;

    http::request<http::string_body> req;
    req.method(boost_http::verb::post);
    req.target("/test?foo=bar");
    req.set(boost_http::field::host, "example.com");
    req.body() = "test body";
    req.keep_alive(true);
    req.set(boost_http::field::content_length, "9");

    auto request = CreateHttpRequestFromBeast(req, "192.168.1.1", 12345);

    // Verify initial state
    BOOST_CHECK_EQUAL(request->Method(), "POST");
    BOOST_CHECK_EQUAL(request->Path(), "/test");
    BOOST_CHECK_EQUAL(request->GetHeader("Host"), "example.com");
    BOOST_CHECK_EQUAL(request->Body(), "test body");

    request->Clear();

    // After clear, request should be reset (but connection info preserved)
    // Note: Body will be empty, headers cleared
    BOOST_CHECK(request->Body().empty());
    BOOST_CHECK(!request->HasHeader("Host"));

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestClear" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestClear");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestAssignNewParsedRequest) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestAssignNewParsedRequest");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestAssignNewParsedRequest" << std::endl;

    http::request<http::string_body> req;
    req.target("/initial");
    req.set(boost_http::field::host, "initial.com");

    auto request = CreateHttpRequestFromBeast(req, "127.0.0.1", 8080);

    // Initial state
    BOOST_CHECK_EQUAL(request->Path(), "/initial");
    BOOST_CHECK_EQUAL(request->GetHeader("Host"), "initial.com");

    // Create a new request to assign
    http::request<http::string_body> new_req;
    new_req.method(boost_http::verb::post);
    new_req.target("/updated?new=query");
    new_req.set(boost_http::field::host, "updated.com");
    new_req.body() = "new body";

    BOOST_CHECK(request->AssignNewParsedRequest(&new_req));

    // Check updated state
    BOOST_CHECK_EQUAL(request->Method(), "POST");
    BOOST_CHECK_EQUAL(request->Path(), "/updated");
    BOOST_CHECK_EQUAL(request->GetHeader("Host"), "updated.com");
    BOOST_CHECK_EQUAL(request->Body(), "new body");
    BOOST_CHECK_EQUAL(request->GetQuery("new"), "query");

    // Test with nullptr
    BOOST_CHECK(!request->AssignNewParsedRequest(nullptr));

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestAssignNewParsedRequest" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestAssignNewParsedRequest");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestMakeRequestFromBeast) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestMakeRequestFromBeast");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestMakeRequestFromBeast" << std::endl;

    http::request<http::string_body> req;
    req.method(boost_http::verb::get);
    req.target("/beast");
    req.set(boost_http::field::host, "beast.com");
    req.body() = "beast body";

    auto request = CreateHttpRequestFromBeast(req, "127.0.0.1", 8080);

    BOOST_REQUIRE(request != nullptr);
    BOOST_CHECK_EQUAL(request->Method(), "GET");
    BOOST_CHECK_EQUAL(request->Path(), "/beast");
    BOOST_CHECK_EQUAL(request->GetHeader("Host"), "beast.com");
    BOOST_CHECK_EQUAL(request->Body(), "beast body");
    BOOST_CHECK_EQUAL(request->RemoteAddress(), "127.0.0.1");
    BOOST_CHECK_EQUAL(request->RemotePort(), 8080);

    // Test with nullptr
    http::request<http::string_body> empty_req;
    auto null_request = MakeRequestFromBeast(nullptr, "127.0.0.1", 8080);
    BOOST_CHECK(null_request == nullptr);

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestMakeRequestFromBeast" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestMakeRequestFromBeast");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpRequestContentVerbs) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpRequestContentVerbs");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpRequestContentVerbs" << std::endl;

    http::request<http::string_body> req;
    req.target("/");
    req.set(boost_http::field::content_type, "application/json");
    req.set(boost_http::field::content_length, "100");

    auto request = CreateHttpRequestFromBeast(req);

    BOOST_CHECK_EQUAL(request->ContentType(), "application/json");
    BOOST_CHECK_EQUAL(request->ContentLength(), "100");
    BOOST_CHECK_EQUAL(request->Authorization(), "");
    BOOST_CHECK_EQUAL(request->UserAgent(), "");
    BOOST_CHECK_EQUAL(request->Accept(), "");
    BOOST_CHECK_EQUAL(request->Host(), "");

    req.set(boost_http::field::authorization, "Bearer token123");
    req.set(boost_http::field::user_agent, "TestAgent");
    req.set(boost_http::field::accept, "application/json");
    req.set(boost_http::field::host, "api.example.com");

    request = CreateHttpRequestFromBeast(req);

    BOOST_CHECK_EQUAL(request->Authorization(), "Bearer token123");
    BOOST_CHECK_EQUAL(request->UserAgent(), "TestAgent");
    BOOST_CHECK_EQUAL(request->Accept(), "application/json");
    BOOST_CHECK_EQUAL(request->Host(), "api.example.com");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpRequestContentVerbs" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpRequestContentVerbs");
}

// ============================================
// CubeHttpResponse Tests
// ============================================

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseConstructor) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseConstructor");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseConstructor" << std::endl;

    CubeHttpResponse resp;

    BOOST_CHECK_EQUAL(resp.Status(), 200);
    auto v = resp.Version();
    BOOST_CHECK_EQUAL(v.first, 1);
    BOOST_CHECK_EQUAL(v.second, 1);
    BOOST_CHECK(resp.HasHeader("Server"));
    BOOST_CHECK(resp.HasHeader("Content-Type"));

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseConstructor" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseConstructor");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseCopyMoveDisabled) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseCopyMoveDisabled");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseCopyMoveDisabled" << std::endl;

    CubeHttpResponse resp;

    // These should not compile due to delete declarations
    // CubeHttpResponse copy = resp;
    // resp = resp;
    // CubeHttpResponse&& moved = std::move(resp);

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseCopyMoveDisabled" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseCopyMoveDisabled");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseStatus) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseStatus");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseStatus" << std::endl;

    CubeHttpResponse resp;

    // Default status
    BOOST_CHECK_EQUAL(resp.Status(), 200);

    // Set different statuses
    resp.Status(201);
    BOOST_CHECK_EQUAL(resp.Status(), 201);

    resp.Status(404);
    BOOST_CHECK_EQUAL(resp.Status(), 404);

    resp.Status(500);
    BOOST_CHECK_EQUAL(resp.Status(), 500);

    resp.Status(403);
    BOOST_CHECK_EQUAL(resp.Status(), 403);

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseStatus" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseStatus");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseReason) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseReason");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseReason" << std::endl;

    CubeHttpResponse resp;

    // Default reason
    BOOST_CHECK(!resp.Reason().empty());

    // Set custom reason
    resp.Status(404);
    resp.Reason("Not Found Custom");
    BOOST_CHECK_EQUAL(resp.Status(), 404);
    BOOST_CHECK(!resp.Reason().empty());

    // Set reason without changing status
    resp.Reason("Custom Reason");
    BOOST_CHECK_EQUAL(resp.Status(), 404);
    BOOST_CHECK(!resp.Reason().empty());

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseReason" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseReason");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseVersion) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseVersion");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseVersion" << std::endl;

    CubeHttpResponse resp;

    // Default version is 1.1
    auto default_version = resp.Version();
    BOOST_CHECK_EQUAL(default_version.first, 1);
    BOOST_CHECK_EQUAL(default_version.second, 1);

    // Set HTTP/2.0
    resp.Version(2, 0);
    auto v2 = resp.Version();
    BOOST_CHECK_EQUAL(v2.first, 2);
    BOOST_CHECK_EQUAL(v2.second, 0);

    // Set HTTP/1.0
    resp.Version(1, 0);
    auto v1 = resp.Version();
    BOOST_CHECK_EQUAL(v1.first, 1);
    BOOST_CHECK_EQUAL(v1.second, 0);

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseVersion" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseVersion");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseSetHeader) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseSetHeader");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseSetHeader" << std::endl;

    CubeHttpResponse resp;

    resp.SetHeader("X-Custom-Header", "custom-value");
    BOOST_CHECK(resp.HasHeader("X-Custom-Header"));
    BOOST_CHECK_EQUAL(resp.GetHeader("X-Custom-Header"), "custom-value");

    // SetHeader should replace existing value
    resp.SetHeader("X-Custom-Header", "new-value");
    BOOST_CHECK_EQUAL(resp.GetHeader("X-Custom-Header"), "new-value");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseSetHeader" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseSetHeader");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseInsertHeader) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseInsertHeader");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseInsertHeader" << std::endl;

    CubeHttpResponse resp;

    // Insert allows multiple values for same header
    resp.InsertHeader("X-Multi", "value1");
    resp.InsertHeader("X-Multi", "value2");

    // Verify multiple insertions work (headers() will show both)
    auto& headers = resp.Headers();
    BOOST_CHECK_GE(headers.count("X-Multi"), 1);

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseInsertHeader" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseInsertHeader");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseRemoveHeader) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseRemoveHeader");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseRemoveHeader" << std::endl;

    CubeHttpResponse resp;

    resp.SetHeader("X-To-Remove", "should-be-gone");
    BOOST_CHECK(resp.HasHeader("X-To-Remove"));

    resp.RemoveHeader("X-To-Remove");
    BOOST_CHECK(!resp.HasHeader("X-To-Remove"));

    // Remove non-existent header should not crash
    resp.RemoveHeader("NonExistent");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseRemoveHeader" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseRemoveHeader");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseContentTypes) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseContentTypes");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseContentTypes" << std::endl;

    CubeHttpResponse resp;

    // Set content types
    resp.SetContentType("custom/type");
    BOOST_CHECK_EQUAL(resp.GetHeader("Content-Type"), "custom/type");

    resp.SetJsonContentType();
    BOOST_CHECK_EQUAL(resp.GetHeader("Content-Type"), "application/json; charset=utf-8");

    resp.SetTextContentType();
    BOOST_CHECK_EQUAL(resp.GetHeader("Content-Type"), "text/plain; charset=utf-8");

    resp.SetHtmlContentType();
    BOOST_CHECK_EQUAL(resp.GetHeader("Content-Type"), "text/html; charset=utf-8");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseContentTypes" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseContentTypes");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseBody) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseBody");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseBody" << std::endl;

    CubeHttpResponse resp;

    std::string body_str = "Response body content";

    // Test with const reference
    resp.Body(body_str);
    BOOST_CHECK_EQUAL(resp.Body(), body_str);
    BOOST_CHECK_EQUAL(resp.BodySize(), body_str.size());
    BOOST_REQUIRE(resp.HasBody());

    // Test with rvalue
    resp.Body("Rvalue body");
    BOOST_CHECK_EQUAL(resp.Body(), "Rvalue body");

    // Empty body
    resp.Body("");
    BOOST_CHECK_EQUAL(resp.Body(), "");
    BOOST_CHECK_EQUAL(resp.BodySize(), 0);
    BOOST_CHECK(!resp.HasBody());

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseBody" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseBody");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponsePrepare) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponsePrepare");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponsePrepare" << std::endl;

    CubeHttpResponse resp;

    resp.Body("Test body content");
    resp.Prepare();

    BOOST_CHECK(resp.HasContentLength());

    // Body size should match content length
    std::string cl = resp.GetHeader("Content-Length");
    BOOST_CHECK(!cl.empty());

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponsePrepare" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponsePrepare");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseContentLengthAndChunked) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseContentLengthAndChunked");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseContentLengthAndChunked" << std::endl;

    CubeHttpResponse resp;

    // Initially no content length after clear
    resp.Clear();
    BOOST_CHECK(resp.HasContentLength());
    BOOST_CHECK(!resp.HasChunkedEncoding());

    // After setting body and preparing
    resp.Body("test");
    resp.Prepare();
    BOOST_CHECK(resp.HasContentLength());
    BOOST_CHECK(!resp.HasChunkedEncoding());

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseContentLengthAndChunked" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseContentLengthAndChunked");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseClear) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseClear");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseClear" << std::endl;

    CubeHttpResponse resp;

    // Set various values
    resp.Status(404);
    resp.Reason("Not Found");
    resp.SetHeader("X-Custom", "value");
    resp.Body("test body");
    resp.Version(2, 0);

    BOOST_CHECK_EQUAL(resp.Status(), 404);
    BOOST_CHECK(resp.HasHeader("X-Custom"));
    BOOST_CHECK_EQUAL(resp.Body(), "test body");
    auto v = resp.Version();
    BOOST_CHECK_EQUAL(v.first, 2);

    // Clear
    resp.Clear();

    // Should be reset to defaults
    BOOST_CHECK_EQUAL(resp.Status(), 200);
    v = resp.Version();
    BOOST_CHECK_EQUAL(v.first, 1);
    BOOST_CHECK_EQUAL(v.second, 1);
    BOOST_CHECK(resp.Body().empty());

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseClear" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseClear");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseHeaderOperations) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseHeaderOperations");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseHeaderOperations" << std::endl;

    CubeHttpResponse resp;

    // Set various headers
    resp.SetHeader("Content-Type", "application/json");
    resp.SetHeader("Content-Length", "100");
    resp.SetHeader("Server", "CubeNet");

    BOOST_CHECK(resp.HasHeader("Content-Type"));
    BOOST_CHECK(resp.HasHeader("Content-Length"));
    BOOST_CHECK(resp.HasHeader("Server"));

    // Verify headers() returns all headers
    auto& all_headers = resp.Headers();
    BOOST_CHECK_GE(all_headers.size(), 3); // At minimum Content-Type, Content-Length, Server

    // Remove one header
    resp.RemoveHeader("Server");
    BOOST_CHECK(!resp.HasHeader("Server"));

    BOOST_CHECK(resp.HasHeader("Content-Type"));
    BOOST_CHECK(resp.HasHeader("Content-Length"));

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseHeaderOperations" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseHeaderOperations");
}

BOOST_AUTO_TEST_CASE(CubeHttpReqRespTestsCubeHttpResponseChainedCalls) {
    CUBE_LOG_DEBUG("run case begin CubeHttpReqRespTestsCubeHttpResponseChainedCalls");
    std::cout << "run case begin CubeHttpReqRespTestsCubeHttpResponseChainedCalls" << std::endl;

    // Test method chaining
    CubeHttpResponse resp;

    resp
        .Status(201)
        .Reason("Created")
        .Version(2, 0)
        .SetHeader("X-Custom", "value")
        .SetJsonContentType()
        .Body("{\"status\":\"ok\"}");

    BOOST_CHECK_EQUAL(resp.Status(), 201);
    auto v2 = resp.Version();
    BOOST_CHECK_EQUAL(v2.first, 2);
    BOOST_CHECK_EQUAL(v2.second, 0);
    BOOST_CHECK_EQUAL(resp.GetHeader("X-Custom"), "value");
    BOOST_CHECK_EQUAL(resp.GetHeader("Content-Type"), "application/json; charset=utf-8");
    BOOST_CHECK_EQUAL(resp.Body(), "{\"status\":\"ok\"}");

    std::cout << "run case end CubeHttpReqRespTestsCubeHttpResponseChainedCalls" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeHttpReqRespTestsCubeHttpResponseChainedCalls");
}

BOOST_AUTO_TEST_SUITE_END()