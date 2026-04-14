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


#include "include/cubenet/admin/cube_firewall.h"
#include "include/cubenet/admin/cube_query.h"
#include "include/cubenet/admin/cube_command.h"
#include "include/cubenet/admin/cube_alarm.h"
#include "include/cubenet/admin/node_graph.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/http_proxy/cube_http_utils.h"
#include "include/cubenet/network/io_ctx_thread_group.h"


namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

namespace cubenet {

class CubeHttpModule;
using CubeHttpModulePtr = std::shared_ptr<CubeHttpModule>;

class P2pNetworkImpl;
using P2pNetworkImplPtr = std::shared_ptr<P2pNetworkImpl>;

// class CubeAdminImpl : public boost::serialization::singleton<CubeAdminImpl> {
class CubeAdminImpl {
public:
    CubeAdminImpl();
    ~CubeAdminImpl();

public:
    CubeFirewallPtr GetCubeFirewall() const;
    CubeCommandPtr GetCubeCommand() const;
    CubeQueryPtr GetCubeQuery() const;
    CubeAlarmCenterPtr GetCubeAlarmCenter() const;
    NodeGraphPtr GetNodeGraphPtr() const;

    bool Initialize(const AdminOptions& admin_options, const P2pNetworkImplPtr& ptr);
    bool IsInited();
    bool Startup();
    bool Shutdown();
    void SetJobName(const std::string& job_name);
    std::string GetJobName() const;
    void SetCubeDataEndpoint(const std::string& ep);
    std::string GetCubeDataEndpoint() const;

    // data op about node graph
    void AddNGNode(NGType type, const NGNode& node);
    void AddNGEdge(NGType type, const NGEdge& edge);
    void ClearNGNodes(NGType type);
    void ClearNGEdges(NGType type);
    void RemoveNGNode(NGType type, const std::string& node_id);
    void RemoveNGEdge(NGType tyep, const std::string& edge_id);

    bool GetPermitRemoteQuery();
    bool GetPermitRemoteDebug();

public:
    void HandleHttpRequest(SvrResponsePtr res, SvrRequestPtr req);
    void HandleHttpsRequest(SvrsResponsePtr res, SvrsRequestPtr req);

    bool ProcessPingRequest(SvrRequestPtr req, SvrResponsePtr res);
    bool SProcessPingRequest(SvrsRequestPtr req, SvrsResponsePtr res);
    bool ProcessAdminRequest(SvrRequestPtr req, SvrResponsePtr res);
    bool SProcessAdminRequest(SvrsRequestPtr req, SvrsResponsePtr res);
    bool ProcessCommandRequest(SvrRequestPtr req, SvrResponsePtr res);
    bool SProcessCommandRequest(SvrsRequestPtr req, SvrsResponsePtr res);
    bool ProcessQueryRequest(SvrRequestPtr req, SvrResponsePtr res);
    bool SProcessQueryRequest(SvrsRequestPtr req, SvrsResponsePtr res);
    bool ProcessGraphRequest(SvrRequestPtr req, SvrResponsePtr res);
    bool SProcessGraphRequest(SvrsRequestPtr req, SvrsResponsePtr res);

protected:
    virtual bool RunCommand(const bp::ptree& req, bp::ptree& res);
    bool ModifyConfig(const std::map<std::string, std::string>& new_config_map);
    bool AddBlackLists(const bp::ptree& argsobj);
    bool RemoveBlackLists(const bp::ptree& argsobj);
    bool ResetConnections(const bp::ptree& argsobj);
    bool RemoveDijkstraTableNid(const bp::ptree& argsobj);

private:
    std::map<std::string, std::string> parse_query_string(const std::string& query);

private:
    std::atomic<bool> inited_;
    AdminOptions admin_options_;
    CubeFirewallPtr cube_firewall_{ nullptr };
    CubeQueryPtr cube_query_{ nullptr };
    CubeCommandPtr cube_command_{ nullptr };
    CubeAlarmCenterPtr cube_alarm_{ nullptr };
    CubeHttpModulePtr cube_http_{ nullptr };
    NodeGraphPtr node_graph_{ nullptr };
    std::string job_name_{"local"};
    std::string cube_data_endpoint_{"127.0.0.1:8864"};
    std::weak_ptr<P2pNetworkImpl> p2p_net_;
    std::shared_ptr<HttpClient> cube_data_client_;
    std::shared_ptr<IoCtxThreadGroup> cube_data_thread_group_;
};

using CubeAdminPtr = std::shared_ptr<CubeAdminImpl>;
// #define CubeAdminIns CubeAdminImpl::get_mutable_instance()

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_CUBE_ADMIN_H_
