// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_LIGHT_NETWORK_H_
#define CUBENET_LIGHT_NETWORK_H_

#include <memory>
#include <string>
#include <vector>
#include <utility>

#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/lightnet/light_context.h"
#include "include/cubenet/lightnet/light_admin.h"

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

namespace cubenet {

namespace lightnet {

class SessionManager;
class LightTransportImpl;

class LightNetwork : public std::enable_shared_from_this<LightNetwork> {
  public:
    LightNetwork();
    virtual ~LightNetwork();

  public:
    virtual bool RegisterHttpOpenHandler(HttpOpenHandler handler);
    virtual bool RegisterHttpMessageHandler(HttpMessageHandler handler);
    virtual bool RegisterHttpCloseHandler(HttpCloseHandler handler);

    virtual bool RegisterWsOpenHandler(WsOpenHandler handler);
    virtual bool RegisterWsMessageHandler(WsMessageHandler handler);
    virtual bool RegisterWsCloseHandler(WsCloseHandler handler);

    virtual bool Initialize(const std::string& config_path, uint16_t http_port = 0, uint16_t ws_port = 0);
    virtual bool InitializeWithContent(const std::string& config_str, uint16_t http_port = 0, uint16_t ws_port = 0);
    virtual bool Startup();
    virtual bool Shutdown();

  protected:
    virtual bool Initialize(bp::ptree config_root, uint16_t http_port = 0, uint16_t ws_port = 0);

  private:
    CubenetOptions cubenet_options_;
    std::vector<std::shared_ptr<LightTransportImpl>> servers_;
    std::shared_ptr<lightnet::SessionManager> session_manager_for_snet_;
    LightAdminImplPtr light_admin_;
};

using LightNetworkPtr = std::shared_ptr<LightNetwork>;

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBENET_P2P_NETWORK_H_
