// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_COMMON_STRUCT_DEFINE_H_
#define CUBE_NET_COMMON_STRUCT_DEFINE_H_

#include <string>
#include <vector>
#include <memory>
#include <set>
#include <utility>
#include <map>
#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/const_define.h"
#include "include/cubenet/utils/p2p_utils_struct.h"

namespace cubenet {

enum SessionFlag : uint8_t {
    SESSION_NONE = 0x00,
    SESSION_TRACE = 0x01
};

enum NodeRole {
    NODE_ROLE_UNKNOWN = 0,
    NODE_ROLE_CONSENSUS = 1,
    NODE_ROLE_NONCONSENSUS = 2
};

enum ContractNodeState : uint32_t {
    NODE_STATE_UNKNOWN = 0,
    NODE_STATE_UNACTIVED = 1,
    NODE_STATE_NORMAL = 2,
    NODE_STATE_DELETED = 3
};

class CertRegex {
  public:
    CertRegex() = default;
    ~CertRegex() = default;

  public:
    std::string cn_regex_;
    std::string ou_regex_;
};

// Node access control rule
struct NodeACRule {
  public:
    NodeACRule() {
        cert_serial_number_.clear();
        auth_client_ = false;
        check_cert_subject_ = false;
        use_node_blacklist_only_ = false;
    }

  public:
    bytes cert_serial_number_;
    bool auth_client_;
    bool check_cert_subject_;
    std::string cn_regex_;
    std::string ou_regex_;
    bool use_node_blacklist_only_;
    std::vector<std::string> serial_number_blacklist_;
};

enum InOutDegree : uint16_t {
    kInvalidDegree = 0,
    kOutDegree,
    kInDegree,
};

enum P2pMeshType : uint16_t {
    kPartialMesh = 0,
    kFullMesh,
};

enum MessageType : uint16_t {
    kMinType = 0,

    kRoutingBegin = 100,
    kBootstrapJoinReq = 101,
    kBootstrapJoinRes,
    kFindNodeReq,
    kFindNodeRes,
    kPingNode,
    kPongNode,
    kTransportPreHandshake,
    kTransportHandshake,
    kTransportHeatBeat,
    kRoutingExchangeSyncMessage,
    kRoutingExchangeAddMessage,
    kRoutingExchangeDelMessage,
    kTransportHeartBeatReq,  // 113
    kTransportHeartBeatRsp,
    kRoutingExchangeHashReqMessage,
    kRoutingExchangeHashRspMessage,
    kDropNode,

    kNeighborCheckReq,
    kNeighborCheckRes,
    kRoutingEnd = 200,

    kNoiseHandshake = 201,

    kApplicationMsgBegin = 1000,
    kCubeNetMsg = 1001,
    kCubeCmdMsg = 1002,
    kCubeTestCmdMsg = 1003,
    kCubePerformanceCmdMsg = 1004,
    // define your msg type here
    kApplicationMsgEnd = 3999,

    // attention: msg type not allowed large then TypeMax
    kMaxType = 4000,

    MSG_TYPE_INVALID = 65535,
};

enum NodeConnectionState {
    Pending = 0,
    Connected = 1,
    Disconnected = 2,
    Disabled = 3
};

enum GossipType {
    kGossipInvalid = 0,
    kGossipShortestPathTree,
    kGossipSimple,
    kGossipBfs1PathTree,
    kGossipBfs2PathTree,
    kGossipBfs3PathTree,
    kGossipShortestBfsPathTree,
    kGossipMultilayerMulticast,
};

enum UnicastType {
    kUnicastInvalid = 0,
    kUnicastShortestPathTree,
    kUnicastBfs1PathTree,
    kUnicastBfs2PathTree,
    kUnicastBfs3PathTree,
    kUnicastShortestBfsPathTree,
};

enum FindNodePolicy : uint16_t {
    kFindNodeClose = 0,
    kFindNodeNormal,
    kFindNodeLimitSize,
};

struct RoutingOptions {
    // default p2p network is partial-mesh
    P2pMeshType p2p_mesh_type_{kPartialMesh};
    uint32_t bootstrap_interval_{DEFAULT_BOOTSTRAP_INTERVAL_MS};
    uint32_t findnode_interval_{DEFAULT_FINDNODE_INTERVAL_MS};
    // ping node timer
    uint32_t pingnode_interval_{DEFAULT_PINGNODE_INTERVAL_MS};
    // continuous ping node times, then begin wait to pingnode_wait_max_cnt
    uint32_t pingnode_begin_wait_{PINGNODE_BEGIN_WAIT};
    // re-pingnode
    uint32_t pingnode_wait_max_cnt_{PINGNODE_WAIT_MAX_CNT};
    uint32_t routing_exchange_interval_{DEFAULT_ROUTING_EXCHANGE_INTERVAL_MS};
    uint32_t routing_calculate_interval_{DEFAULT_ROUTING_CALCULATE_INTERVAL_MS};
    uint32_t routing_check_dijkstra_interval_{DEFAULT_ROUTING_CHECK_DIJKSTRA_INTERVAL_MS};
    uint32_t max_in_degree_nodes_{MAX_IN_DEGREE_NODES};
    uint32_t max_out_degree_nodes_{MAX_OUT_DEGREE_NODES};
    uint32_t find_nodes_step_size_{FIND_NODES_STEP_SIZE};
    uint32_t boot_max_nodes_{BOOT_MAX_NODES};
    FindNodePolicy find_node_policy_{kFindNodeNormal};
    uint32_t findnode_limit_size_{DEFAULT_FINDNODE_LIMIT_SIZE};
    uint32_t max_hop_num_{MAX_HOP_NUM};
    uint32_t repeated_value_{REPEATED_VALUE};
    uint32_t update_endpoint_node_size_{UPDATE_ENDPOINT_NODE_SIZE};
    uint32_t neighbor_check_interval_{DEFAULT_NEIGHBOR_CHECK_INTERVAL_MS};
    uint32_t neighbor_check_expire_time_{DEFAULT_NEIGHBOR_CHECK_EXPIRE_TIME_MS};
};

struct SimpleBroadcastOptions {
    uint32_t next_relay_num_{SIMPLE_BROADCAST_NEXT_RELAY_NUM};
    uint32_t bloom_filter_element_num_{BLOOM_FILTER_ELEMENT_NUM};
    double bloom_filter_false_positive_rate_{BLOOM_FILTER_FALSE_POSITIVE_RATE};
};

struct SptBroadcastOptions {};

struct MultilayerMulticastOptions {
    uint32_t relay_repeat_count_{DEFAULT_RELAY_REPEAT_COUNT};
};

struct BroadcastOptions {
    GossipType type_{kGossipShortestPathTree};
    SimpleBroadcastOptions simple_broadcast_;
    SptBroadcastOptions spt_broadcast_;
    MultilayerMulticastOptions mul_multicast_;
};

struct UnicastOptions {
    UnicastType type_{kUnicastShortestPathTree};
};

enum SRttPolicy : uint8_t {
    kSRttPolicyClose = 0,    // DO NOT use srtt
    kSRttPolicyOrder = 1,    // pick node by srtt order
    kSRttPolicyCluster = 2,  // pick node by srtt order & cluster
};

enum GetIpFromConnection : uint32_t {
    kGetIpFromConnectionClose = 0,
    kGetIpFromConnectionOn,
};

enum IgnoreSeeds : uint32_t {
    kIgnoreNothing = 0,
    kIgnoreSeedsFromApp,
    kIgnoreSeedsFromConfig,
};

enum ZombieAction : uint32_t {
    kDsiabled = 0,
    kOnlyStat,
    kStatAndClean,
};

enum RoutePathType : uint8_t {
    kROUTE_PATH = 0,
    kDIJKSTRA_TABLE_PATH,
};

enum CubenetOptionsType : uint8_t {
    kHandler = 0,
    kWorker,
    kInnerWorker,
    kNoiseCipherSuite,
    kPrivateKeyFile,
    kKeyPasswd,
    kDisableTlsCert,
    kEnableCompress,
    kCompressSizeLimit,
    kCompressType,
    kMaxMessageSize,
    kSeeds,
    kConnectDirectionLimit,
    kCertCrlFile
};

struct ZombieSessionOptions {
    ZombieAction zombie_action_{kDsiabled};
    uint32_t max_session_idle_time_{DEFAULT_MAX_SESSION_IDLE_TIME_MS};
    uint32_t all_stat_session_check_interval_{DEFAULT_ALL_STAT_SESSION_CHECK_INTERVAL_MS};
};

struct VersionInfo {
    uint32_t spec_version_{DEFAULT_SPEC_VERSION};
    std::string app_version_{DEFAULT_APP_VERSION};
    std::string reserved1_;
};

struct ConnectionOptions {
    uint32_t heartbeat_interval_{DEFAULT_HEARTBEAT_INTERVAL_MS};
    uint32_t heartbeat_lost_count_{DEFAULT_HEARTBEAT_LOST_COUNT};
    uint32_t connection_check_interval_{DEFAULT_CONNECTION_CHECK_INTERVAL_MS};
    uint32_t max_connect_retry_count_{DEFAULT_MAX_CONNECT_RETRY_COUNT};
    uint32_t check_srtt_interval_{DEFAULT_CHECK_SRTT_INTERVAL_MS};
    uint32_t metirc_network_interval_{DEFAULT_METRIC_NETWORK_INTERVAL_MS};
    uint8_t srtt_policy_{SRttPolicy::kSRttPolicyClose};
    uint8_t p2p_mesh_type_{P2pMeshType::kPartialMesh};
    NetworkPriority max_priority_{NetworkPriority::kLEVEL3};
    bool enable_dropnode{true};
    uint32_t black_list_expire_time_{DEFAULT_BLACK_LIST_EXPIRE_TIME_MS};
    // if set true, will keep connection with seeds using high priority
    bool prefer_keep_connect_seeds_{true};
    uint32_t max_find_node_ip_cnt_{DEFAULT_MAX_FIND_NODE_IP_CNT};
    uint32_t get_remote_ip_from_connection_{GetIpFromConnection::kGetIpFromConnectionOn};
    uint32_t ignore_seeds_{IgnoreSeeds::kIgnoreNothing};
    std::set<std::string> blacklists_;
    bool network_access_verify_{true};
    uint32_t max_client_connection_size_{DEFAULT_MAX_CLIENT_CONNECTION_SIZE};
    uint32_t max_server_connection_size_{DEFAULT_MAX_SERVER_CONNECTION_SIZE};
    uint32_t max_connection_factor_{DEFAULT_MAX_CONNECTION_FACTOR};
    ZombieSessionOptions zombie_session_options_;
    VersionInfo version_info_;
};

struct MemoryOptions {
    uint64_t max_mem_limit_{DEFAULT_MAX_MEM_LIMIT};
    uint32_t min_one_channel_mem_limit_{DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT};
    uint32_t min_one_channel_mem_limit_step_percentage_{DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT_STEP_PERCENTAGE};
    uint32_t read_mem_limit_percentage_{DEFAULT_READ_MEM_LIMIT_PERCENTAGE};
};

struct AliveCheckOptions {
    uint32_t alive_check_interval_{DEFAULT_ALIVE_CHECK_INTERVAL_MS};
    uint32_t deadlock_check_{DEFAULT_DEADLOCK_CHECK_MS};
};

struct ExtraOptions {
    bool pubkey_nid_verify_{DEFAULT_PUBKEY_NID_VERIFY};
};

struct HttpServerInfo {
    HttpServerInfo() = default;

    HttpServerInfo(const std::string& ip, uint16_t port, bool status)
            : server_ip_(ip), server_port_(port), status_(status) {}

    std::string server_ip_{DEFAULT_HTTP_SERVER_IP};
    uint16_t server_port_{DEFAULT_HTTP_SERVER_PORT};
    bool status_{DEFAULT_HTTP_SERVER_STATUS};
    std::string server_cert_{""};
    std::string server_key_{""};
    std::string protocol_{HTTP_PROTOCOL};

    std::string ToString() {
        std::string out;
        out.append("status:");
        out.append(status_ ? "true" : "false");
        out.append(" ");
        out.append("server_ip_:");
        out.append(server_ip_);
        out.append(" ");
        out.append("server_port_:");
        out.append(std::to_string(server_port_));
        out.append(" ");
        out.append("server_cert_:");
        out.append(server_cert_);
        out.append(" ");
        out.append("server_key_:");
        out.append(server_key_);
        out.append(" ");
        out.append("protocol_:");
        out.append(protocol_);
        return out;
    }
};

/*
    "admin": {
      "http_server": [
        {
          "status": false,
          "server_ip": "0.0.0.0",
          "server_port": 8080
        },
        {
          "status": false,
          "server_ip": "0.0.0.0",
          "server_port": 4433,
          "server_cert": "../certs/https_server.crt",
          "server_key": "../certs/https_server.key"
        }
      ],
      "cube_data_server": {
          "status": false,
          "ip":"127.0.0.1",
          "port":"8864"
      }
    },
*/
struct AdminOptions {
    AdminOptions() = default;

    explicit AdminOptions(const std::vector<HttpServerInfo>& http_server) : http_server_(http_server) {}

    std::vector<HttpServerInfo> http_server_;
    HttpServerInfo cube_data_server_{DEFAULT_HTTP_SERVER_IP,
                                     DEFAULT_CUBE_DATA_HTTP_SERVER_PORT,
                                     DEFAULT_CUBE_DATA_HTTP_SERVER_STATUS};
    bool permit_remote_debug_{DEFAULT_PERMIT_REMOTE_DEBUG};
    bool permit_remote_query_{DEFAULT_PERMIT_REMOTE_QUERY};
};

struct MetricsOptions {
    bool cetina_enable_{DEFAULT_METRIC_ENABLE};
    std::string cetina_instance_name_{DEFAULT_METRIC_INSTANCE_NAME};
    std::string cetina_job_name_{DEFAULT_METRIC_JOB_NAME};
    std::string cetina_remote_host_{DEFAULT_METRIC_REMOTE_HOST};
    uint16_t cetina_remote_port_{DEFAULT_METRIC_REMOTE_PORT};
    uint64_t cetina_push_interval_ms_{DEFAULT_METRIC_PUSH_INTERVAL_MS};
    bool cetina_monitor_process_{DEFAULT_METRIC_MONITOR_PROCESS};
};

/*
      "host": [
        {
          "protocol": "ssl",
          "ip": "0.0.0.0",
          "port": 18230,
          "public_address": [
            {
              "ip": "test.localhost",
              "port": 18230
            }
          ]
        },
        {
          "protocol": "noise_tcp",
          "ip": "0.0.0.0",
          "port": 19330
        }
      ],
*/

struct HostNodeEndPoint {
    HostNodeEndPoint() = default;

    HostNodeEndPoint(const std::string& ip, uint16_t port, uint32_t protocol) : local_address_(ip, port, protocol) {}

    NodeEndPoint local_address_;
    std::vector<std::pair<std::string, uint16_t>> public_address_;
};

struct HostOptions {
    HostOptions() = default;

    explicit HostOptions(uint16_t tcp_port) {
        auto protocol_str = DEFAULT_HOST_PROTOCOL;
        uint32_t protocol = NetworkType::kNOISETCP;
        if (protocol_str == "tcp") {
            protocol = NetworkType::kTCP;
        } else if (protocol_str == "ssl") {
            protocol = NetworkType::kTLS;
        } else if (protocol_str == "kcp") {
            protocol = NetworkType::kKCP;
        } else if (protocol_str == "noise_tcp") {
            protocol = NetworkType::kNOISETCP;
        }

        addresses_.emplace_back(DEFAULT_HOST_IP, tcp_port == 0 ? DEFAULT_HOST_PORT : tcp_port, protocol);
    }

    explicit HostOptions(const std::vector<HostNodeEndPoint>& addresses) : addresses_(addresses) {}

    std::vector<HostNodeEndPoint> addresses_;
};

/*
      "seeds": [
        {
          "protocol": "ssl",
          "ip": "127.0.0.1",
          "port": 18230,
          "nid": "3036616166626432383738303036343564643562336530316436356334343665"
        },
        {
          "protocol": "ssl",
          "ip": "2a03:b0c0:0:1010::23:1001",
          "port": 18231,
          "nid": "3036616166626432383738303036343564643562336530316436356334343675"
        }
      ],
*/
struct SeedsOptions {
    SeedsOptions() = default;

    SeedsOptions(const std::string& nid, const std::string& ip, uint16_t port) {
        seeds_.emplace_back(nid, ip, port);
    }

    explicit SeedsOptions(const std::vector<NodeDetail>& seeds) : seeds_(seeds) {}

    std::vector<NodeDetail> seeds_;
};

/*
"secret": {
    "ca_cert_file": "../certs/ca.crt",
    "cert_file": "../certs/server.crt",
    "key_file": "../certs/server.key"
  },
*/

struct SecretOptions {
    std::string ca_cert_file_;
    std::string cert_file_;
    std::string key_file_;
};

/*
    "lightnet": {
      "host": [
        {
          "protocol": "http",
          "ip": "0.0.0.0",
          "port": 18080
        },
        {
          "protocol": "websocket",
          "ip": "0.0.0.0",
          "port": 28080
        }
      ],
      "acceptor_thread_cnt": 1,
      "handler_thread_cnt": 2
      "max_session_count": 0,
      "client_max_size": 16777216,
      "max_buffer_capacity": 16384,
      "keepalive_timeout": 75000,
      "send_timeout": 60000,
      "request_timeout": 60000
    },
*/

struct LightNetOptions {
    LightNetOptions() = default;
    ~LightNetOptions() = default;

    std::string ToPrintString() const {
        std::string print_str = std::string("LightNetOptions: ");
        char buf[512];
        bzero(buf, sizeof(buf));
        snprintf(buf,
                 sizeof(buf),
                 "acceptor_thread_cnt:%u handler_thread_cnt:%u worker_thread_cnt:%u "
                 "idle_timeout:%u max_session_count:%u client_max_size:%u "
                 "max_buffer_capacity:%u keepalive_timeout:%u send_timeout:%u "
                 "request_timeout:%u ",
                 acceptor_thread_cnt_,
                 handler_thread_cnt_,
                 worker_thread_cnt_,
                 idle_timeout_,
                 max_session_count_,
                 client_max_size_,
                 max_buffer_capacity_,
                 keepalive_timeout_,
                 send_timeout_,
                 request_timeout_);

        print_str += std::string(buf, strlen(buf));

        for (const auto& np : addresses_) {
            print_str += np.ToPrintString();
            print_str += " ";
        }
        return print_str;
    }

    uint32_t acceptor_thread_cnt_{DEFAULT_LIGHTNET_ACCEPTOR_THREAD_CNT};
    uint32_t handler_thread_cnt_{DEFAULT_LIGHTNET_HANDLER_THREAD_CNT};
    uint32_t worker_thread_cnt_{DEFAULT_LIGHTNET_WORKER_THREAD_CNT};
    uint32_t idle_timeout_{DEFAULT_LIGHTNET_IDLE_TIMEOUT};
    uint32_t max_session_count_{DEFAULT_LIGHTNET_MAX_SESSION_COUNT};
    uint32_t client_max_size_{DEFAULT_LIGHTNET_CLIENT_MAX_SIZE};
    uint32_t max_buffer_capacity_{DEFAULT_LIGHTNET_MAX_BUFFER_CAPACITY};
    uint32_t keepalive_timeout_{DEFAULT_LIGHTNET_KEEPALIVE_TIMEOUT};
    uint32_t send_timeout_{DEFAULT_LIGHTNET_SEND_TIMEOUT};
    uint32_t request_timeout_{DEFAULT_LIGHTNET_REQUEST_TIMEOUT};
    std::vector<NodeEndPoint> addresses_;
};

struct ConfigParserGivenFields {
    std::string nid_ = "";
    uint16_t tcp_port_ = 0;
    uint16_t http_port_ = 0;
    uint16_t ws_port_ = 0;
    std::string private_key_file_;
    std::string private_key_content_;
    std::string key_passwd_;
};

struct CubenetOptions {
    // p2p
    std::string nid_;
    HostOptions host_options_;
    SeedsOptions seeds_options_;
    std::string key_passwd_;
    std::string private_key_file_;
    SecretOptions secret_;  // for ssl
    std::string noise_cipher_suite_{DEFAULT_NOISE_CIPHER_SUITE_DH + "_" + DEFAULT_NOISE_CIPHER_SUITE_AEAD + "_"
                                    + DEFAULT_NOISE_CIPHER_SUITE_HASH};
    bool disable_tls_cert_{DEFAULT_DISABLE_TLS_CERT};
    bool loadcache_nodes_{DEFAULT_LOADCACHE_NODES};
    bool enable_compress_{DEFAULT_ENABLE_COMPRESS};
    uint32_t compress_size_limit_{DEFAULT_COMPRESS_SIZE_LIMIT};
    std::string compress_type_{DEFAULT_COMPRESS_TYPE};
    uint32_t connect_timeout_{DEFAULT_CONNECT_TIMEOUT};
    uint64_t max_message_size_{DEFAULT_MAX_MESSAGE_SIZE};
    uint32_t acceptor_thread_cnt_{DEFAULT_ACCEPTOR_THREAD_CNT};
    uint32_t handler_thread_cnt_{DEFAULT_HANDLER_THREAD_CNT};
    uint32_t worker_thread_cnt_{DEFAULT_WORKER_THREAD_CNT};
    uint32_t inner_worker_thread_cnt_{DEFAULT_INNER_WORKER_THREAD_CNT};
    MemoryOptions memory_options_;
    AliveCheckOptions alive_check_options_;
    RoutingOptions routing_options_;
    UnicastOptions unicast_options_;
    BroadcastOptions broadcast_options_;
    ConnectionOptions connection_options_;
    ExtraOptions extra_options_;
    //  Admin configuration
    AdminOptions admin_options_;
    // Metrics configuration
    MetricsOptions metrics_options_;

    // lightnet
    LightNetOptions lightnet_options_;
};

// NG... for NodeGraph
enum NGType {
    NGInvalid = 0,
    NGAllConnection,
    NGSelected,
    NGRouteTable,
};

struct NGNode {
    NGNode() {}

    NGNode(const std::string& id, const std::string& addr, uint16_t out_degree, uint16_t in_degree)
            : id_(id), addr_(addr), out_degree_(out_degree), in_degree_(in_degree) {}

    void ToJson(boost::property_tree::ptree& root);
    void FromJson(boost::property_tree::ptree& root);
    std::string ToJsonString();
    std::string id_;          // id
    std::string addr_;        // title
    uint16_t out_degree_{0};  // mainStat
    uint16_t in_degree_{0};   // secondryStat
};

struct NGEdge {
    NGEdge() {}

    NGEdge(const std::string& id, const std::string& src, const std::string& dst, float rtt, float srtt)
            : id_(id), src_(src), dst_(dst), rtt_(rtt), srtt_(srtt) {}

    void ToJson(boost::property_tree::ptree& root);
    void FromJson(boost::property_tree::ptree& root);
    std::string ToJsonString();
    std::string id_;
    std::string src_;
    std::string dst_;
    float rtt_{0.0};
    float srtt_{0.0};
};

}  // namespace cubenet

#endif
