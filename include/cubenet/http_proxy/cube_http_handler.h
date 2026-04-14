// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_HANDLER_H_
#define CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_HANDLER_H_

#include <functional>
#include <iostream>
#include <memory>

#include "include/cubenet/http_proxy/cube_http_utils.h"

namespace cubenet {

class HttpBaseHandler {
public:
    HttpBaseHandler() = default;
    virtual ~HttpBaseHandler() = default;
    virtual bool Index(SvrResponsePtr res, SvrRequestPtr req) = 0;
    virtual bool Headers(SvrResponsePtr res, SvrRequestPtr req) = 0;
    virtual bool Get(SvrResponsePtr res, SvrRequestPtr req) = 0;
    virtual bool Post(SvrResponsePtr res, SvrRequestPtr req) = 0;
    virtual bool ResponseHeaders(SvrResponsePtr res, SvrRequestPtr req) = 0;
    virtual bool Cookies(SvrResponsePtr res, SvrRequestPtr req) = 0;
    virtual bool DefaultNotFound(SvrResponsePtr res, SvrRequestPtr req) = 0;
    virtual bool DefaultError(SvrResponsePtr res, SvrRequestPtr req,
                              const SimpleWeb::error_code &ec) = 0;
};

class HttpHandler : public HttpBaseHandler {
public:
    HttpHandler() = default;
    HttpHandler(HttpHandler const &) = delete;
    HttpHandler &operator=(HttpHandler const &) = delete;
    HttpHandler(HttpHandler &&) = delete;
    HttpHandler &operator=(HttpHandler &&) = delete;
    virtual ~HttpHandler() = default;

public:
    bool Index(SvrResponsePtr res, SvrRequestPtr req) override;
    bool Headers(SvrResponsePtr res, SvrRequestPtr req) override;
    bool Get(SvrResponsePtr res, SvrRequestPtr req) override;
    bool Post(SvrResponsePtr res, SvrRequestPtr req) override;
    bool ResponseHeaders(SvrResponsePtr res, SvrRequestPtr req) override;
    bool Cookies(SvrResponsePtr res, SvrRequestPtr req) override;
    bool DefaultNotFound(SvrResponsePtr res, SvrRequestPtr req) override;
    bool DefaultError(SvrResponsePtr res, SvrRequestPtr req,
                      const SimpleWeb::error_code &ec) override;
};

class AdminHttpHandler : public HttpHandler {
public:
    AdminHttpHandler() = default;
    ~AdminHttpHandler() = default;

public:
    void RegisterHandler(AdminHandlerHttpFunc func);
public:
    virtual bool HandleTest(SvrResponsePtr res, SvrRequestPtr req);
    virtual void DefaultHandler(SvrResponsePtr res, SvrRequestPtr req);

private:
    AdminHandlerHttpFunc handler_func_;
};

}  // namespace cubenet

#endif // CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_HANDLER_H_
