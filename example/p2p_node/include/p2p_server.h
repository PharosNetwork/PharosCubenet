// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ADMIN_CUBE_ADMIN_H_
#define CUBENET_INCLUDE_ADMIN_CUBE_ADMIN_H_

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <boost/serialization/singleton.hpp>
#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "example/p2p_node/include/p2p_command.h"
#include "example/p2p_node/include/p2p_performance.h"

#include "include/cubenet/http_proxy/cube_http_utils.h"
#include "include/cubenet/network/io_ctx_thread_group.h"

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

namespace cubenet {

class CubeHttpModule;
using CubeHttpModulePtr = std::shared_ptr<CubeHttpModule>;

class P2pNetworkImpl;
using P2pNetworkImplPtr = std::shared_ptr<P2pNetworkImpl>;

using CmdCallback = std::map<uint32_t, std::function<void(const KadKeyPrefix&, const bytes&, std::shared_ptr<bytes>)>>;

class ServerImpl : public boost::serialization::singleton<ServerImpl> {
  public:
    ServerImpl();
    ~ServerImpl();

  public:
    P2PCommandPtr GetP2PCommand() const;
    CubePerformancePtr GetCubePerformance() const;

    bool Initialize(bp::ptree& admin_root);
    bool IsInited();
    bool Startup();
    bool Shutdown();
    void SetJobName(const std::string& job_name);
    std::string GetJobName() const;
    void SetCubeDataEndpoint(const std::string& ep);
    std::string GetCubeDataEndpoint() const;

  public:
    void HandleHttpRequest(SvrResponsePtr res, SvrRequestPtr req);
    void HandleHttpsRequest(SvrsResponsePtr res, SvrsRequestPtr req);
    bool PerformanceRequest(SvrRequestPtr req, SvrResponsePtr res);
    bool ProcessCommandRequest(SvrRequestPtr req, SvrResponsePtr res);
    bool SProcessCommandRequest(SvrsRequestPtr req, SvrsResponsePtr res);

  private:
    std::map<std::string, std::string> parse_query_string(const std::string& query);

  private:
    std::atomic<bool> inited_;
    P2PCommandPtr p2p_command_{nullptr};
    CubePerformancePtr cube_performance_{nullptr};
    CubeHttpModulePtr p2p_http_{nullptr};
    std::string job_name_{"local"};
    std::string cube_data_endpoint_{"127.0.0.1:8864"};
    std::shared_ptr<HttpClient> cube_data_client_;
    std::shared_ptr<IoCtxThreadGroup> cube_data_thread_group_;
    std::map<std::string, std::weak_ptr<P2pNetworkImpl>> network_map_{};
    std::map<std::string, std::shared_ptr<lightnet::LightNetwork>> lightnet_map_{};
    CmdCallback cmd_callbacks_{};
};

#define ServerIns ServerImpl::get_mutable_instance()

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_CUBE_ADMIN_H_
