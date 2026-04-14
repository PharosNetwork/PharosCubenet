// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_UTILS_H_
#define CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_UTILS_H_

#include <functional>
#include <iostream>
#include <memory>

#include "third_party/Simple-Web-Server/client_http.hpp"
#include "third_party/Simple-Web-Server/client_https.hpp"
#include "third_party/Simple-Web-Server/server_http.hpp"
#include "third_party/Simple-Web-Server/server_https.hpp"

namespace cubenet {

using HttpServer = SimpleWeb::Server<SimpleWeb::HTTP>;
using HttpServerPtr = std::shared_ptr<HttpServer>;
using SvrResponsePtr = std::shared_ptr<HttpServer::Response>;
using SvrRequestPtr = std::shared_ptr<HttpServer::Request>;
using MyHttpServer = HttpServer;
using MyHttpServerPtr = std::shared_ptr<MyHttpServer>;

using HttpsServer = SimpleWeb::Server<SimpleWeb::HTTPS>;
using HttpsServerPtr = std::shared_ptr<HttpsServer>;
using SvrsResponsePtr = std::shared_ptr<HttpsServer::Response>;
using SvrsRequestPtr = std::shared_ptr<HttpsServer::Request>;
using MyHttpsServer = HttpsServer;
using MyHttpsServerPtr = std::shared_ptr<MyHttpsServer>;

using HttpClient = SimpleWeb::Client<SimpleWeb::HTTP>;
using HttpClientPtr = std::shared_ptr<HttpClient>;
using CliResponsePtr = std::shared_ptr<HttpClient::Response>;

using HttpsClient = SimpleWeb::Client<SimpleWeb::HTTPS>;
using HttpsClientPtr = std::shared_ptr<HttpsClient>;
using ClisResponsePtr = std::shared_ptr<HttpsClient::Response>;

using error_code = SimpleWeb::error_code;
using BtnRequestCallback = std::function<void(CliResponsePtr, const error_code&)>;
using BtnsRequestCallback = std::function<void(ClisResponsePtr, const error_code&)>;

using CaseInsensitiveMultimap = SimpleWeb::CaseInsensitiveMultimap;

const std::string LOCAL_IP_ADDR = "127.0.0.1";
const uint32_t HTTP_CLIENT_TIMEOUT = 60;
const uint32_t BTN_HTTP_THREAD_POOL_COUNT = 1;  // thread number of thread pool
const uint32_t BTN_UPSTREAM_MAX_SIZE = 1;       // http(s) upstream connection max size

using AdminHandlerHttpFunc = std::function<void(SvrResponsePtr res, SvrRequestPtr req)>;
using AdminHandlerHttpsFunc = std::function<void(SvrsResponsePtr res, SvrsRequestPtr req)>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_UTILS_H_
