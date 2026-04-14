// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_UTILS_CONFIG_PARSER_H_
#define CUBE_NET_UTILS_CONFIG_PARSER_H_

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/property.h"

namespace bp = boost::property_tree;

namespace cubenet {
class ConfigParser {
  public:
    ConfigParser() = default;
    ~ConfigParser() = default;

  public:
    static bool ParseConnectionOptions(const bp::ptree& p2p_root, ConnectionOptions& connection_options);
    static bool ParseMetricsOptions(const bp::ptree& cubenet_root, MetricsOptions& metrics_options);
    static bool ParseRoutingOptions(const bp::ptree& routing_options_root, RoutingOptions& routing_options);
    static bool ParseBroadcastOptions(const bp::ptree& broadcast_options_root, BroadcastOptions& broadcast_options);
    static bool ParseUnicastOptions(const bp::ptree& unicast_options_root, UnicastOptions& unicast_options);
    static bool ParseMemoryOptions(const bp::ptree& p2p_root, MemoryOptions& memory_options);
    static bool ParseAliveCheckOptions(const bp::ptree& p2p_root, AliveCheckOptions& alive_check_options);
    static bool ParseExtraOptions(const bp::ptree& p2p_root, ExtraOptions& extra_options);
    static bool ParseHostOptions(const bp::ptree& p2p_root, HostOptions& host_options, uint16_t tcp_port = 0);
    static bool ParseSeedsOptions(const bp::ptree& p2p_root, SeedsOptions& seeds_options);
    static bool ParseAdminOptions(const bp::ptree& p2p_root, AdminOptions& admin_options);
    static bool ParseLightNetOptions(const bp::ptree& p2p_root,
                                     LightNetOptions& lightnet_options,
                                     uint16_t http_port = 0,
                                     uint16_t ws_port = 0);

    static bool ParseCubeNetP2pOptions(const bp::ptree& root,
                                       CubenetOptions& cubenet_options,
                                       const ConfigParserGivenFields& given_fields);
    static bool ParseCubeNetLightNetOptions(const bp::ptree& root,
                                            CubenetOptions& cubenet_options,
                                            const ConfigParserGivenFields& given_fields);
};

}  // namespace cubenet

#endif  // CUBE_NET_UTILS_CONFIG_PARSER_H_
