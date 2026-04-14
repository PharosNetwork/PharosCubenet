// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_VNET_P2P_NETWORK_H_
#define CUBENET_INCLUDE_VNET_P2P_NETWORK_H_

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/transport/connection_manager_wrapper.h"
#include "include/cubenet/gossip/gossip_core.h"
#include "include/cubenet/utils/enable_shared_from_base.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/property.h"
#include "include/cubenet/utils/timer.h"

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

namespace cubenet {

class HostNodeInfo;
using HostNodeInfoPtr = std::shared_ptr<HostNodeInfo>;

class NodeInfo;
using NodeInfoPtr = std::shared_ptr<NodeInfo>;

class NeighborTableManager;
using NeighborTableManagerPtr = std::shared_ptr<NeighborTableManager>;

class Transport;
using TransportPtr = std::shared_ptr<Transport>;

class DeliverSession;

class GossipCore;
using GossipCorePtr = std::shared_ptr<GossipCore>;

class MessageHandlerManager;
using MessageHandlerManagerPtr = std::shared_ptr<MessageHandlerManager>;

class GlobalHost;
using GlobalHostPtr = std::shared_ptr<GlobalHost>;

class CubePerformance;
class P2PCommand;
class CubeCommand;
class CubeAdminImpl;
class CubeQuery;
using CubeAdminPtr = std::shared_ptr<CubeAdminImpl>;

class MemoryStat;
using MemoryStatPtr = std::shared_ptr<MemoryStat>;

class P2pNetworkImpl : public enable_shared_from_base {
  public:
    P2pNetworkImpl();
    virtual ~P2pNetworkImpl();

  public:
    virtual bool RegisterMessageHandler(MessageHandlerFunc handler, uint32_t msg_type = kCubeNetMsg);
    virtual bool Initialize(const std::string& config_path,
                            uint64_t network_id = 0,
                            const std::string& verification_info = "",
                            const std::string& private_key_file = "",
                            const std::string& private_key_content = "",
                            const std::string& key_passwd = "",
                            const std::string& nid = "",
                            uint16_t tcp_port = 0);
    virtual bool InitializeWithContent(const std::string& config_str,
                                       uint64_t network_id = 0,
                                       const std::string& verification_info = "",
                                       const std::string& private_key_file = "",
                                       const std::string& private_key_content = "",
                                       const std::string& key_passwd = "",
                                       const std::string& nid = "",
                                       uint16_t tcp_port = 0);
    virtual bool Startup();
    virtual bool Shutdown();

    virtual bool AddNodeList(const std::vector<NodeDetail>& add_nodes, KadKeyPrefix kad_prefix);
    virtual bool RemoveNodeList(const std::vector<NodeDetail>& remove_nodes, KadKeyPrefix kad_prefix);
    // truncated. Prefer use AddNodeList / RemoveNodeList instead.
    virtual bool UpdateNodeList(const std::vector<NodeDetail>& add_nodes,
                                const std::vector<NodeDetail>& remove_nodes,
                                KadKeyPrefix kad_prefix);

    virtual bool AddNetwork(KadKeyPrefix kad_key, const std::vector<NodeDetail>& seeds);
    virtual bool AddNetwork(KadKeyPrefix kad_prefix,
                            const std::vector<NodeDetail>& seeds,
                            const SubNetworkRoutingOptions& subnet_routing_options);
    virtual bool RemoveNetwork(KadKeyPrefix kad_key);

    virtual uint32_t BroadcastMessage(const KadKeyPrefix& dest_prefix,
                                      std::shared_ptr<bytes> msg,
                                      uint32_t priority = NetworkPriority::kLEVEL0,
                                      const std::vector<bytes>& address_list = {},
                                      uint32_t msg_type = kCubeNetMsg,
                                      P2pContext ctx = P2pContext(),
                                      const ReturnCodesMapPtr& return_codes_map = nullptr);
    virtual uint32_t MulticastMessage(const KadKeyPrefix& dest_prefix,
                                      std::shared_ptr<bytes> msg,
                                      uint32_t priority = NetworkPriority::kLEVEL0,
                                      const std::vector<bytes>& address_list = {},
                                      uint32_t msg_type = kCubeNetMsg,
                                      P2pContext ctx = P2pContext(),
                                      const ReturnCodesMapPtr& return_codes_map = nullptr);
    virtual uint32_t SendMessage(const KadKeyPrefix& dest_prefix,
                                 const bytes& address,
                                 std::shared_ptr<bytes> msg,
                                 uint32_t priority = NetworkPriority::kLEVEL0,
                                 uint32_t msg_type = kCubeNetMsg,
                                 P2pContext ctx = P2pContext());
    virtual uint32_t SendDirectMessage(const KadKeyPrefix& dest_prefix,
                                       const bytes& address,
                                       std::shared_ptr<bytes> msg,
                                       uint32_t priority = NetworkPriority::kLEVEL0,
                                       uint32_t msg_type = kCubeNetMsg,
                                       P2pContext ctx = P2pContext());

    virtual bool QueryNetworkInfo(CubeInfo& cube_info);
    virtual bool QueryNeighborsInfo(CubeInfo& cube_info);
    virtual bool CheckNodeExistAndReachable(const std::string& nid) const;
    virtual CubeAdminPtr GetCubeAdmin() const;
    virtual CubenetOptions GetCubenetOptions();
    virtual bp::ptree GetBpCubenetOptions();
    virtual bool ModifyConfig(const std::map<std::string, std::string>& new_config_map);

#ifdef CUBE_ENABLE_UT_MODE
    virtual std::map<std::string, std::vector<std::shared_ptr<DeliverSession>>> QueryNeighborsSessionInfo();

    NeighborTableManagerPtr GetNeighborTableManager() {
        return network_manager_;
    }
#endif

  protected:
    virtual void HandleP2pNetworkMessage(const std::shared_ptr<DeliverSession>& session,
                                         const std::shared_ptr<types::TransportMessage>& message);
    virtual bool Initialize(bp::ptree config_root,
                            uint64_t network_id,
                            const std::string& verification_info,
                            const std::string& private_key_file = "",
                            const std::string& private_key_content = "",
                            const std::string& key_passwd = "",
                            const std::string& nid = "",
                            uint16_t tcp_port = 0);
    virtual bool LoadCacheNeighbors(std::vector<NodeDetail>& cache_seeds);
    virtual bool InitializeSeeds(std::vector<NodeDetail>& boot_seeds);

  private:
    bool AddNetwork(KadKeyPrefix kad_key, const std::vector<NodeDetail>& seeds, bool start);
    bool AddNetwork(KadKeyPrefix kad_key,
                    const std::vector<NodeDetail>& seeds,
                    const SubNetworkRoutingOptions& subnet_routing_options,
                    bool start);
    uint32_t SendMessage(KadKey dest_node,
                         std::shared_ptr<bytes> msg,
                         uint32_t priority = NetworkPriority::kLEVEL0,
                         uint32_t msg_type = kCubeNetMsg,
                         P2pContext ctx = P2pContext());
    uint32_t SendDirectMessage(KadKey dest_node,
                               std::shared_ptr<bytes> msg,
                               uint32_t priority = 0,
                               uint32_t msg_type = kCubeNetMsg,
                               P2pContext ctx = P2pContext());
    void MonitorConnectionDegree();
    void HandleBroadcastMessage(std::shared_ptr<DeliverSession> session,
                                const std::shared_ptr<types::TransportMessage>& message);
    void HandleUnicastMessage(std::shared_ptr<DeliverSession> session,
                              const std::shared_ptr<types::TransportMessage>& message);

  private:
    uint64_t network_id_{0};
    KadKeyPtr root_kad_key_;
    GlobalHostPtr global_host_{nullptr};
    MessageHandlerManagerPtr message_handler_{nullptr};
    NeighborTableManagerPtr network_manager_;
    CubeAdminPtr cube_admin_{nullptr};
    ConnectionManagerWrapperPtr connection_manager_wrapper_{nullptr};
    // for now, only 2 msg: kCubeNetMsg for up-level, kCubeCmdMsg for admin-cubecommand
    std::map<uint32_t, MessageHandlerFunc> p2p_handlers_;
    GossipCorePtr gossip_{nullptr};
    GossipCorePtr call_function_gossip_{nullptr};
    std::shared_ptr<IoCtxThreadGroup> cube_thread_group_;
    std::shared_ptr<Timer> monitor_metrics_timer_{nullptr};
    MemoryStatPtr mem_stat_{nullptr};

    CubenetOptions cubenet_options_;
    RoutingOptions& routing_options_;
    ConnectionOptions& connection_options_;
    BroadcastOptions& broadcast_options_;
    UnicastOptions& unicast_options_;
    MemoryOptions& memory_options_;

    friend class P2PCommand;
    friend class CubeCommand;
    friend class CubeQuery;
    friend class CubeAdminImpl;
    friend class CubePerformance;
};

using P2pNetworkImplPtr = std::shared_ptr<P2pNetworkImpl>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_VNET_P2P_NETWORK_H_
