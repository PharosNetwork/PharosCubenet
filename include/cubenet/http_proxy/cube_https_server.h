// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBENET_INCLUDE_HTTP_PROXY_BTN_HTTPS_SERVER_H_
#define CUBENET_INCLUDE_HTTP_PROXY_BTN_HTTPS_SERVER_H_

#include <functional>
#include <iostream>
#include <memory>

#include "include/cubenet/http_proxy/cube_http_utils.h"
#include "include/cubenet/http_proxy/cube_https_handler.h"

namespace cubenet {

class CubeHttpsServer : public std::enable_shared_from_this<CubeHttpsServer> {
public:
    CubeHttpsServer(CubeHttpsServer const &) = delete;
    CubeHttpsServer &operator=(CubeHttpsServer const &) = delete;
    CubeHttpsServer(CubeHttpsServer &&) = delete;
    CubeHttpsServer &operator=(CubeHttpsServer &&) = delete;

public:
    CubeHttpsServer(const std::string &server_cert, const std::string &server_key);
    CubeHttpsServer(const std::string &server_cert, const std::string &server_key,
                   const std::shared_ptr<AdminHttpsHandler> &http_handler);
    CubeHttpsServer(const std::string &server_cert, const std::string &server_key, uint16_t port,
                   const std::shared_ptr<AdminHttpsHandler> &http_handler);
    CubeHttpsServer(const std::string &server_cert, const std::string &server_key,
                   const std::string &local_ip, uint16_t port,
                   const std::shared_ptr<AdminHttpsHandler> &http_handler);
    virtual ~CubeHttpsServer();

    inline uint16_t GetLocalPort() const { return listen_port_; }
    inline std::string GetLocalAddr() const { return local_ip_; }
    bool Start();
    bool Stop();

protected:
    void BindRouteCallback();
    void BindRouteCallbackForBtn();

protected:
    void RestfulApiTest();
    void ProxyUpstream();

private:
    MyHttpsServerPtr svr_{nullptr};
    std::string local_ip_{"127.0.0.1"};
    uint16_t listen_port_{4433};
    std::shared_ptr<AdminHttpsHandler> http_handler_{nullptr};
    std::shared_ptr<std::thread> svr_th_;
};
using CubeHttpsServerPtr = std::shared_ptr<CubeHttpsServer>;

// end of http server

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_HTTP_PROXY_BTN_HTTPS_SERVER_H_
