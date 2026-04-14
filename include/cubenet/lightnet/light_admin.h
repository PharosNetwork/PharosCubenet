// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_ADMIN_H
#define CUBE_NET_LIGHTNET_ADMIN_H

#include <cstdint>
#include <memory>
#include <map>
#include <unordered_map>
#include <functional>

#include <boost/serialization/singleton.hpp>
#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/common/struct_define.h"

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

namespace cubenet {

namespace lightnet {

class HttpLightContext;
using HttpLightContextPtr = std::shared_ptr<HttpLightContext>;

class WsLightContext;
using WsLightContextPtr = std::shared_ptr<WsLightContext>;

class LightNetwork;

class Router {
  public:
    using Handler = std::function<void(HttpLightContextPtr)>;
    Router();
    virtual ~Router();

    void GET(std::string_view path, Handler h);
    void POST(std::string_view path, Handler h);
    // void PUT(std::string_view path, Handler h) { Register("PUT", path, std::move(h)); }

    void Handle(HttpLightContextPtr ctx);

  private:
    void Register(std::string_view method, std::string_view path, Handler handler);

    // key = "GET:/hello"
    std::unordered_map<std::string, Handler> routes_;
};

using RouterPtr = std::shared_ptr<Router>;


class LightAdminImpl {
  public:
    LightAdminImpl();
    virtual ~LightAdminImpl();

  public:
    bool Initialize(const LightNetOptions& lightnet_options, const std::shared_ptr<LightNetwork>& light_net);
    bool ProcessAdminRequest(HttpLightContextPtr ctx);

  protected:
    virtual bool RunCommand(const bp::ptree& req, bp::ptree& res);

  private:
    LightNetOptions lightnet_options_;
    RouterPtr router_;
    std::weak_ptr<LightNetwork> light_net_;
};

using LightAdminImplPtr = std::shared_ptr<LightAdminImpl>;

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_ADMIN_H
