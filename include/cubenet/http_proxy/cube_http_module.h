// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_MODULE_H_
#define CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_MODULE_H_

#include <atomic>
#include <map>
#include <memory>

#include "include/cubenet/http_proxy/cube_http_module_config.h"
#include "include/cubenet/http_proxy/cube_http_utils.h"

namespace cubenet {

class CubeHttpServer;
using CubeHttpServerPtr = std::shared_ptr<CubeHttpServer>;
class CubeHttpsServer;
using CubeHttpsServerPtr = std::shared_ptr<CubeHttpsServer>;

class CubeHttpModule : public std::enable_shared_from_this<CubeHttpModule> {
public:
    CubeHttpModule();
    virtual ~CubeHttpModule();

    CubeHttpModule(const CubeHttpModule&) = delete;
    CubeHttpModule& operator=(const CubeHttpModule&) = delete;
    CubeHttpModule(CubeHttpModule&&) = delete;
    CubeHttpModule& operator=(CubeHttpModule&&) = delete;

public:
    virtual bool Initialize(std::string config_path);
    virtual bool Initialize(const HttpProxyServerInfos& proxy_servers_conf);
    virtual bool RegisterHandler(AdminHandlerHttpFunc http_handler,
                                 AdminHandlerHttpsFunc https_handler);
    virtual bool Start();
    virtual bool Stop();

private:
    std::vector<CubeHttpServerPtr> http_server_vec_;
    std::vector<CubeHttpsServerPtr> https_server_vec_;

    HttpProxyServerInfos proxy_servers_conf_;
    AdminHandlerHttpFunc http_handler_;
    AdminHandlerHttpsFunc https_handler_;
};
using CubeHttpModulePtr = std::shared_ptr<CubeHttpModule>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_MODULE_H_
