// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_ADMIN_CUBE_QUERY_H_
#define CUBENET_INCLUDE_ADMIN_CUBE_QUERY_H_

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/serialization/singleton.hpp>

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/test_utils.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/admin/cube_alarm.h"

namespace bp = boost::property_tree;

namespace cubenet {

const uint8_t ROUTE_PATH = 0;
const uint8_t DIJKSTRA_TABLE_PATH = 1;

class P2pNetworkImpl;
using P2pNetworkImplPtr = std::shared_ptr<P2pNetworkImpl>;

class CubeAdmin;

class CubeQuery {
public:
    explicit CubeQuery(std::shared_ptr<CubeAlarmCenter> cube_alarm);
    virtual ~CubeQuery() = default;

public:
    virtual bool Initialize(const P2pNetworkImplPtr& p2p_net);
    virtual bool Startup();
    virtual bool Shutdown();
    virtual bool RunCommand(const bp::ptree& req, bp::ptree& res);

    // test command working ok or not
    virtual bool TestWorkingOk();
protected:
    // get bootstrap seeds
    virtual bool GetBootstrapSeeds(bp::ptree& res);
    // query host info
    virtual bool GetHostNodeInfo(bp::ptree& res);
    // query all found nodes info(including relay nodes)
    virtual bool GetAllNetNodeInfo(bp::ptree& res);
    // query Reach Rate to all nodes
    virtual bool GetReachRate(bp::ptree& res);
    // query reach info from host to dest_node
    virtual bool GetReachInfo(bp::ptree& res, const std::string& hex_dest_node);
    // query reach info from host to all others nodes
    virtual bool GetAllReachInfo(bp::ptree& res);
    // query threads alive check info
    virtual bool GetAliveCheckInfo(bp::ptree& res);
    // get all sessions info
    virtual bool GetAllSessionsInfo(bp::ptree& res);
    // get all route path info
    virtual bool GetRoutePathInfo(bp::ptree& res, uint8_t path_type, std::string target_nid);
    // get network info
    virtual bool GetNetworkInfo(bp::ptree& res, uint8_t xnetwork_id);
    // get cubenet config info
    virtual bool GetCubenetConfigInfo(bp::ptree& res);

private:
    std::weak_ptr<P2pNetworkImpl> p2p_net_;
    std::weak_ptr<CubeAlarmCenter> cube_alarm_;
};
using CubeQueryPtr = std::shared_ptr<CubeQuery>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_CUBE_QUERY_H_
