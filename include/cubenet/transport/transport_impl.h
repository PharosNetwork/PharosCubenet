// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_TRANSPORT_TCP_TRANSPORT_H_
#define CUBENET_INCLUDE_TRANSPORT_TCP_TRANSPORT_H_

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <chrono>
#include <unordered_map>

#include <boost/asio.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/network/channel.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/network/tcp_server.h"
#include "include/cubenet/network/tls_server.h"
#include "include/cubenet/transport/deliver.h"
#include "include/cubenet/transport/node_session.h"
#include "include/cubenet/transport/transport.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/timer.h"
#include "src/crypto/mycrypto.h"

namespace bp = boost::property_tree;

namespace cubenet {

class EventLoopThreadPool;

class MessageHandlerManager;

class GlobalHost;

struct ServerInfo {
    uint32_t protocol_{NetworkType::kUNKNOW};
    NodeEndPoint np_;
    std::shared_ptr<TCPServer> tcp_server_{nullptr};
};

struct PendingChannelInfo {
    std::chrono::time_point<std::chrono::steady_clock> create_time_;
    std::string role_;
    std::string nid_;
    NetworkType network_type_;
    NetworkPriority priority_;
    std::string ip_;
    uint16_t port_;
    std::shared_ptr<Channel> channel_{nullptr};
};

struct ThreadAliveInfo {
    std::mutex m_;
    std::atomic<uint64_t> alive_counter_{0};
    uint64_t last_alive_time_;
};
using ThreadAliveInfoPtr = std::shared_ptr<ThreadAliveInfo>;

class CubeAdminImpl;
using CubeAdminPtr = std::shared_ptr<CubeAdminImpl>;

class TransportImpl : public Transport {
public:
    TransportImpl(const std::shared_ptr<MessageHandlerManager>& message_handler,
                  const std::shared_ptr<GlobalHost>& global_host, const CubeAdminPtr& cube_admin);
    virtual ~TransportImpl();

public:
    bool Initialize(const CubenetOptions& cubenet_options) override;
    bool Startup() override;
    bool Shutdown() override;
    DeliverPtr GetDeliver(const std::string& nid) override;
    void DestroyDeliver(const std::string& nid) override;
    void RegisterSessionDownCallback(const std::string& name, SessionDownCallback cb);
    void RegisterCheckFullMeshExistCallback(CheckFullMeshExistCallback cb);
    void RegisterHeartbeatFailedCallback(const std::string& name, OfflineCallback cb) override;
    void RegisterVerifyNetworkAccessCallback(OnVerifyNetworkAccessCallback cb) override;
    void RegisterHandshakeNidMismatchCallback(const std::string& name, HandshakeNidMismatchCallback cb) override;
    void RegisterAddNodeAfterConnectedCallback(const std::string& name, OnAddNodeAfterConnectedCallback cb) override;
    std::vector<NodeEndPoint> GetNodeEndPoints() const override { return public_node_endpoints_; }
    std::map<std::string, DeliverPtr> GetAllDelivers() override;
    bool ModifyConfig(const std::map<std::string, std::string>& new_config_map) override;
    bool SetMemoryStat(const MemoryStatPtr& mem_stat) override;
    MemoryStatPtr GetMemoryStat() const override;
    std::map<std::string, std::vector<std::string>> GetAliveCheckInfo() override;
    bp::ptree GetAllSessions();
    mycrypto::Keypair GetKeypair() const override { return keypair_; }

public:
    bool OnVerifyNetworkAccess(const std::string& nid, const bytes& pubkey, uint32_t priority);
    // role = client
    bool AddPendingChannel(const std::string& role, const std::string& nid, const std::shared_ptr<Channel>& c,
                           NetworkType network_type, NetworkPriority priority, const std::string& ip, uint16_t port);
    // role = server
    bool AddPendingChannel(const std::string& role, const std::string& nid, const std::shared_ptr<Channel>& c,
                           NetworkType network_type, NetworkPriority priority);
    bool RemovePendingChannel(const std::string& role, const std::string& nid, NetworkType network_type,
                              NetworkPriority priority, const std::string& ip, uint16_t port);
    bool RemovePendingChannel(const std::shared_ptr<Channel>& c);
    bool QueryPendingChannel(const std::string& role, const std::string& nid, NetworkType network_type,
                             NetworkPriority priority, const std::string& ip, uint16_t port);
    void AddStatSession(std::shared_ptr<Session> session);


public:
    std::shared_ptr<GlobalHost> global_host_{nullptr};
    mutable std::recursive_mutex connect_mutex_;
    CubenetOptions cubenet_options_;
    ConnectionOptions connection_options_;
    ExtraOptions extra_options_;
    AliveCheckOptions alive_check_options_;
    mycrypto::Keypair keypair_;

protected:
    std::shared_ptr<Session> OnConnect(std::shared_ptr<Channel> channel, NetworkType type) override;
    bool RemoveDeliver(const std::string& nid);
    // return pair
    // 1. the first is bool, meaning add ok or failed;
    // 2. the second is DeliverPtr, if add ok, then return given deliver; if add failed, then return old deliver
    std::pair<bool, DeliverPtr> AddDeliver(const std::string& nid, DeliverPtr deliver);
    void OnCheckConnTimeOut();
    void OnAliveCheckTimer();
    bool InitializeNetwork();
private:
    bool CreateTcpServer(const NodeEndPoint& np, ChannelOption& channel_option);
    bool CreateNoiseTcpServer(const NodeEndPoint& np, ChannelOption& channel_option);
    bool CreateTlsServer(const NodeEndPoint& np, ChannelOption& channel_option,
                         SSLOption& server_option, CertVerifyOption& cert_option);

    std::shared_ptr<TCPServer> GetServer(NetworkType type) const;
    const ChannelOption& GetChannelOption() const { return channel_option_; }
    const ConnectionOptions& GetConnectionOptions() const { return connection_options_; }
    void InitAliveCheckMap();
    void OnCheckZombieSession();


private:
    // my host addr
    std::vector<NodeEndPoint> local_node_endpoints_;
    std::vector<NodeEndPoint> public_node_endpoints_;
    ChannelOption channel_option_;
    SSLOption ssl_option_;
    CertVerifyOption cert_option_;

    std::chrono::milliseconds heartbeat_interval_ =
        std::chrono::milliseconds(DEFAULT_HEARTBEAT_INTERVAL_MS);
    std::chrono::milliseconds check_conn_timeout_interval_ =
        std::chrono::milliseconds(DEFAULT_CHECK_CONN_INTERVAL_MS);
    std::chrono::milliseconds all_stat_session_check_interval_ =
        std::chrono::milliseconds(DEFAULT_ALL_STAT_SESSION_CHECK_INTERVAL_MS);
    uint32_t heartbeat_lost_count_ = DEFAULT_HEARTBEAT_LOST_COUNT;
    std::mutex pending_channels_mutex_;
    // key is nid:network_type:network_priority
    std::map<std::string, PendingChannelInfo> pending_channels_;

    std::shared_ptr<IoCtxThreadGroup> acceptor_thread_group_;
    std::shared_ptr<IoCtxThreadGroup> handler_thread_group_;
    std::shared_ptr<IoCtxThreadGroup> worker_thread_group_;
    std::shared_ptr<IoCtxThreadGroup> inner_worker_thread_group_;
    std::shared_ptr<IoCtxThreadGroup> alive_check_thread_group_;
    std::shared_ptr<IoCtxThreadGroup> connect_manager_thread_group_;

    std::shared_ptr<MessageHandlerManager> message_handler_{nullptr};
    std::vector<ServerInfo> servers_;
    std::shared_ptr<Timer> conn_timer_;
    std::shared_ptr<Timer> heartbeat_timer_;
    std::shared_ptr<Timer> alive_check_timer_;
    std::shared_ptr<Timer> check_all_stat_session_timer_;

    std::mutex deliver_map_mutex_;
    // key is nid(not include kadkeyprefix), nid is unique
    std::map<std::string, DeliverPtr> deliver_map_;
    std::vector<SessionDownCallback> sessiondown_callback_vec_;
    CheckFullMeshExistCallback check_fullmesh_exist_callback_;
    std::vector<OfflineCallback> heartbeat_callback_vec_;
    OnVerifyNetworkAccessCallback verify_network_access_callback_;
    std::vector<HandshakeNidMismatchCallback> handshakenidmismatch_callback_vec_;
    std::vector<OnAddNodeAfterConnectedCallback> addnode_after_conn_callback_vec_;
    CubeAdminPtr cube_admin_{nullptr};
    MemoryStatPtr mem_stat_{nullptr};

    std::mutex alive_check_map_mutex_;
    std::map<std::string, ThreadAliveInfoPtr> alive_check_map_;
    std::mutex all_stat_sessions_mutex_;
    // key is channelid, value is session? why using channelid as key, because key is not important
    std::unordered_map<uint64_t, std::weak_ptr<Session>> all_stat_sessions_;

    friend class Deliver;
};
using TransportImplPtr = std::shared_ptr<TransportImpl>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_TRANSPORT_TCP_TRANSPORT_H_
