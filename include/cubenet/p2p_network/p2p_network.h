// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_P2P_NETWORK_H_
#define CUBENET_P2P_NETWORK_H_

#include <memory>
#include <string>
#include <vector>

#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/p2p_utils.h"

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

namespace cubenet {

class P2pNetworkImpl;
using P2pNetworkImplPtr = std::shared_ptr<P2pNetworkImpl>;
class DeliverSession;

class P2pNetwork {
public:
    P2pNetwork();
    virtual ~P2pNetwork();

public:
    virtual bool RegisterMessageHandler(MessageHandlerFunc handler);
    virtual bool Initialize(const std::string& config_path,
                            uint64_t network_id = 0,
                            const std::string& verification_info = "",
                            const std::string& private_key_file = "",
                            const std::string& private_key_content = "",
                            const std::string& key_passwd = "",
                            const std::string& nid = "",
                            uint16_t tcp_port = 0);
    virtual bool InitializeWithContent(
        const std::string& config_str, uint64_t network_id = 0,
        const std::string& verification_info = "",
        const std::string& private_key_file = "",
        const std::string& private_key_content = "",
        const std::string& key_passwd = "",
        const std::string& nid = "",
        uint16_t tcp_port = 0);
    virtual bool Startup();
    virtual bool Shutdown();

    // available call more then once
    virtual bool AddNodeList(const std::vector<NodeDetail>& add_nodes,
                             KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
    virtual bool RemoveNodeList(const std::vector<NodeDetail>& remove_nodes,
                                KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
    // truncated. Prefer AddNodeList / RemoveNodeList instead.
    virtual bool UpdateNodeList(const std::vector<NodeDetail>& add_nodes,
                                const std::vector<NodeDetail>& remove_nodes,
                                KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);

    virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds,
                            const SubNetworkRoutingOptions& subnet_routing_options);
    virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);

    virtual uint32_t BroadcastMessage(const KadKeyPrefix& dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t priority = NetworkPriority::kLEVEL0,
                                  const std::vector<bytes>& address_list = {}, P2pContext ctx = P2pContext(),
                                  const ReturnCodesMapPtr& return_codes_map = nullptr);
    virtual uint32_t MulticastMessage(const KadKeyPrefix& dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t priority = NetworkPriority::kLEVEL0,
                                  const std::vector<bytes>& address_list = {}, P2pContext ctx = P2pContext(),
                                  const ReturnCodesMapPtr& return_codes_map = nullptr);
    // address is NID_SIZE(32) bytes, same with uplevel
    virtual uint32_t SendMessage(const KadKeyPrefix& dest_prefix, const bytes& address,
                             std::shared_ptr<bytes> msg,
                             uint32_t priority = NetworkPriority::kLEVEL0, P2pContext ctx = P2pContext());
    // address is NID_SIZE(32) bytes, same with uplevel
    virtual uint32_t SendDirectMessage(const KadKeyPrefix& dest_prefix, const bytes& address,
                                   std::shared_ptr<bytes> msg,
                                   uint32_t priority = NetworkPriority::kLEVEL0, P2pContext ctx = P2pContext());

    virtual bool QueryNetworkInfo(CubeInfo& cube_info);
    virtual bool QueryNeighborsInfo(CubeInfo& cube_info);
    virtual bool CheckNodeExistAndReachable(const std::string& nid) const;
    virtual CubenetOptions GetCubenetOptions();
    virtual bp::ptree GetBpCubenetOptions();

#ifdef CUBE_ENABLE_UT_MODE
    virtual std::map<std::string, std::vector<std::shared_ptr<DeliverSession>>> QueryNeighborsSessionInfo();
    virtual P2pNetworkImplPtr GetP2pNetworkImpl() { return p2p_network_impl_; }
#endif

private:
    P2pNetworkImplPtr p2p_network_impl_;
};

using P2pNetworkPtr = std::shared_ptr<P2pNetwork>;

}  // namespace cubenet

#endif  // CUBENET_P2P_NETWORK_H_
