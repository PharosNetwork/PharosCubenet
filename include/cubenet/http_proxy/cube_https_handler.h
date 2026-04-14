// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTPS_HANDLER_H_
#define CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTPS_HANDLER_H_

#include <functional>
#include <iostream>
#include <memory>


#include "include/cubenet/http_proxy/cube_http_utils.h"

namespace cubenet {

class HttpsBaseHandler {
public:
    HttpsBaseHandler() = default;
    virtual ~HttpsBaseHandler() = default;
    virtual bool Index(SvrsResponsePtr res, SvrsRequestPtr req) = 0;
    virtual bool Headers(SvrsResponsePtr res, SvrsRequestPtr req) = 0;
    virtual bool Get(SvrsResponsePtr res, SvrsRequestPtr req) = 0;
    virtual bool Post(SvrsResponsePtr res, SvrsRequestPtr req) = 0;
    virtual bool ResponseHeaders(SvrsResponsePtr res, SvrsRequestPtr req) = 0;
    virtual bool Cookies(SvrsResponsePtr res, SvrsRequestPtr req) = 0;
    virtual bool DefaultNotFound(SvrsResponsePtr res, SvrsRequestPtr req) = 0;
    virtual bool DefaultError(SvrsResponsePtr res, SvrsRequestPtr req, const SimpleWeb::error_code &ec) = 0;
};

class HttpsHandler : public HttpsBaseHandler {
public:
    HttpsHandler() = default;
    HttpsHandler(HttpsHandler const &) = delete;
    HttpsHandler &operator=(HttpsHandler const &) = delete;
    HttpsHandler(HttpsHandler &&) = delete;
    HttpsHandler &operator=(HttpsHandler &&) = delete;
    virtual ~HttpsHandler() = default;

public:
    bool Index(SvrsResponsePtr res, SvrsRequestPtr req) override;
    bool Headers(SvrsResponsePtr res, SvrsRequestPtr req) override;
    bool Get(SvrsResponsePtr res, SvrsRequestPtr req) override;
    bool Post(SvrsResponsePtr res, SvrsRequestPtr req) override;
    bool ResponseHeaders(SvrsResponsePtr res, SvrsRequestPtr req) override;
    bool Cookies(SvrsResponsePtr res, SvrsRequestPtr req) override;
    bool DefaultNotFound(SvrsResponsePtr res, SvrsRequestPtr req) override;
    bool DefaultError(SvrsResponsePtr res, SvrsRequestPtr req, const SimpleWeb::error_code &ec) override;
};

class AdminHttpsHandler : public HttpsHandler {
public:
    AdminHttpsHandler() = default;
    ~AdminHttpsHandler() = default;

public:
    void RegisterHandler(AdminHandlerHttpsFunc func);

public:
    virtual bool HandleTest(SvrsResponsePtr res, SvrsRequestPtr req);
    virtual void DefaultHandler(SvrsResponsePtr res, SvrsRequestPtr req);

private:
    AdminHandlerHttpsFunc handler_func_;
};

}  // namespace cubenet

#endif // CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTPS_HANDLER_H_
