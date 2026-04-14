// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/transport/transport_impl.h"

#include <cstdlib>
#include <ctime>

#include <exception>
#include <functional>
#include <future>
#include <utility>
#include <fstream>

#include <boost/any.hpp>
#include <boost/filesystem.hpp>

#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/network/ssl_channel.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/utils/mytrace.h"
#include "include/cubenet/utils/utils.h"
#include "src/crypto/mycrypto.h"
#include "include/cubenet/utils/config_parser.h"
#include "pamir/cetina/cetina.h"
#include "include/cubenet/metrics/metrics_const.h"


namespace bpo = boost::program_options;
namespace bfs = boost::filesystem;

namespace cubenet {

TransportImpl::TransportImpl(const std::shared_ptr<MessageHandlerManager>& message_handler,
                             const std::shared_ptr<GlobalHost>& global_host,
                             const CubeAdminPtr& cube_admin) {
    CUBE_LOG_INFO("construct TransportImpl of %s", HexEncode(global_host->GetNid().c_str()));
    acceptor_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    handler_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    alive_check_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    worker_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    inner_worker_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    connect_manager_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    message_handler_ = message_handler;
    global_host_ = global_host;
    cube_admin_ = cube_admin;
}

TransportImpl::~TransportImpl() {
    /*
    {
        std::unique_lock<std::mutex> lock(deliver_map_mutex_);
        deliver_map_.clear();
    }
    */
    CUBE_LOG_INFO("~TransportImpl");
}

bool TransportImpl::Initialize(const CubenetOptions& cubenet_options) {
    cubenet_options_ = cubenet_options;
    connection_options_ = cubenet_options.connection_options_;
    extra_options_ = cubenet_options.extra_options_;
    alive_check_options_ = cubenet_options.alive_check_options_;

    try {
        heartbeat_interval_ = std::chrono::milliseconds(connection_options_.heartbeat_interval_);
        check_conn_timeout_interval_ = std::chrono::milliseconds(connection_options_.connection_check_interval_);
        heartbeat_lost_count_ = connection_options_.heartbeat_lost_count_;

        // init threads
        size_t acceptor_thread_cnt = cubenet_options_.acceptor_thread_cnt_;
        size_t handler_thread_cnt = cubenet_options_.handler_thread_cnt_;
        size_t worker_thread_cnt = cubenet_options_.worker_thread_cnt_;
        size_t inner_worker_thread_cnt = cubenet_options_.inner_worker_thread_cnt_;

        if (!acceptor_thread_group_->Initialize("cube_acceptor", acceptor_thread_cnt)
            || !handler_thread_group_->Initialize("cube_handler", handler_thread_cnt)
            || !inner_worker_thread_group_->Initialize("cube_inworker", inner_worker_thread_cnt)
            || !worker_thread_group_->Initialize("cube_worker", worker_thread_cnt)) {
            CUBE_LOG_ERROR("TransportImpl initialize failed as thread group init failed.");
            return false;
        }

        if (!alive_check_thread_group_->Initialize("cube_alivechk", 1)) {
            CUBE_LOG_ERROR("TransportImpl initialize failed as alive_check thread group init failed.");
            return false;
        }

        if (!connect_manager_thread_group_->Initialize("cube_conn_mgr", 1)) {
            CUBE_LOG_ERROR("TransportImpl initialize failed as connect_manager thread group init failed.");
            return false;
        }

        // init timer
        auto alive_io_ctx = alive_check_thread_group_->GetIoContext();
        if (!alive_io_ctx) {
            return false;
        }
        alive_check_timer_.reset(new Timer(*alive_io_ctx));

        // init timer
        auto acc_io_ctx = acceptor_thread_group_->GetIoContext();
        if (!acc_io_ctx) {
            return false;
        }

        conn_timer_.reset(new Timer(*acc_io_ctx));
        check_all_stat_session_timer_.reset(new Timer(*acc_io_ctx));

        // init network
        if (!InitializeNetwork()) {
            return false;
        }
    } catch (boost::bad_any_cast& e) {
        CUBE_LOG_FATAL("InitNetwork parse option failed");
        return false;
    } catch (std::exception& e) {
        CUBE_LOG_FATAL("InitNetwork failed: %s", e.what());
        return false;
    }

    CUBE_LOG_INFO("TransportImpl InitNetwork successfully...");
    return true;
}

// cubenet.p2p.connection_options.heartbeat_interval: 6000
// cubenet.p2p.connection_options.heartbeat_lost_count: 3
// cubenet.p2p.connection_options.connection_check_interval: 5000
bool TransportImpl::ModifyConfig(const std::map<std::string, std::string>& new_config_map) {
    auto ifind = new_config_map.find("cubenet.p2p.connection_options.connection_check_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR(
                "cubenet.p2p.connection_options.connection_check_interval out of "
                "range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        check_conn_timeout_interval_ = std::chrono::milliseconds(uint_value);

        CUBE_LOG_INFO(
            "modifyconfig ok, reset cubenet.p2p.connection_options.connection_check_interval:%u",
            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.heartbeat_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR(
                "cubenet.p2p.connection_options.heartbeat_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        heartbeat_interval_ = std::chrono::milliseconds(uint_value);

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.connection_options.heartbeat_interval:%u",
                      uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.heartbeat_lost_count");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR(
                "cubenet.p2p.connection_options.heartbeat_lost_count out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        heartbeat_lost_count_ = uint_value;

        auto alldelivers = GetAllDelivers();
        for (const auto& item : alldelivers) {
            auto& deliver = item.second;
            auto allsessions = deliver->GetAllSession();
            for (auto& s : allsessions) {
                auto node_session = std::dynamic_pointer_cast<NodeSession>(s);
                node_session->SetTimeout(heartbeat_interval_ * heartbeat_lost_count_);
            }
        }

        CUBE_LOG_INFO(
            "modifyconfig ok, reset cubenet.p2p.connection_options.heartbeat_lost_count:%u, and "
            "reset timeout for all sessions of all delivers",
            uint_value);
    }

    return true;
}

bool TransportImpl::InitializeNetwork() {
    auto make_address_type = [](const std::string& ip) -> uint32_t {
        uint32_t address_type = AddressType::kIPV4;
        int ip_version = CheckIpVersion(ip.c_str());
        if (ip_version == 4) {
            address_type = AddressType::kIPV4;
        } else if (ip_version == 6) {
            address_type = AddressType::kIPV6;
        } else {
            address_type = AddressType::kDOMAIN;
        }

        return address_type;
    };

    try {
        // init network
        std::vector<std::string> interface_ip_list = GetNetworkInterfaces();
        for (const auto& item : cubenet_options_.host_options_.addresses_) {
            bool address_any = false;
            auto lnp = item.local_address_;
            local_node_endpoints_.push_back(lnp);

            if (lnp.ip_ == "0.0.0.0") {
                address_any = true;
            }

            auto pvec = item.public_address_;
            for (const auto& jtem : pvec) {
                auto public_ip = jtem.first;
                auto public_port = jtem.second;
                NodeEndPoint np1{public_ip, public_port, lnp.protocol_, make_address_type(public_ip)};

                public_node_endpoints_.push_back(np1);
            }

            if (address_any) {
                for (const auto& interface_ip : interface_ip_list) {
                    NodeEndPoint np2{interface_ip, lnp.port_, lnp.protocol_, lnp.address_type_};
                    public_node_endpoints_.push_back(np2);
                    CUBE_LOG_INFO("get ip:%s from interface, add public_endpoint protocol:%u %s:%u", interface_ip, lnp.protocol_, interface_ip, lnp.port_);
                }
            } else {
                // config is not 0.0.0.0, only set given local ip
                public_node_endpoints_.push_back(lnp);
                CUBE_LOG_INFO("get ip:%s from config, add public_endpoint protocol:%u %s:%u", lnp.ip_.c_str(), lnp.protocol_, lnp.ip_.c_str(), lnp.port_);
            }

        } // end for (const auto& item : cubenet_options_.host_options_.addresses_)

        ChannelOption& channel_option = channel_option_;
        SSLOption& server_option = ssl_option_;
        CertVerifyOption& cert_option = cert_option_;

        channel_option.enable_compress_ = cubenet_options_.enable_compress_;
        channel_option.compress_size_limit_ = cubenet_options_.compress_size_limit_;
        if (cubenet_options_.compress_type_.compare("snappy") == 0) {
            channel_option.compress_type_ = CompressType::SNAPPY;
        } else {
            channel_option.compress_type_ = CompressType::ZLIB;
        }
        channel_option.noise_cipher_suite_ = cubenet_options_.noise_cipher_suite_;
        channel_option.max_message_size_ = cubenet_options_.max_message_size_;
        channel_option.connect_timeout_ = cubenet_options_.connect_timeout_;

        std::string private_key_file = cubenet_options_.private_key_file_;
        std::string key_passwd = cubenet_options_.key_passwd_;
        if (!private_key_file.empty()) {
            auto key_operator = mycrypto::Utils::GetKeyOperator();
            auto ms = key_operator->Load(private_key_file, key_passwd, keypair_);
            bool result = ms.ok();
            if (!result) {
                CUBE_LOG_ERROR("load private_key_file: %s failed", private_key_file.c_str());
                return false;
            }
            CUBE_LOG_INFO("load private_key_file: %s ok", private_key_file.c_str());

            if (private_key_file.find(TEMP_KEY_FILE_NAME) != std::string::npos) {
                // temp key file, need remove this file
                if (std::remove(private_key_file.c_str()) != 0) {
                    CUBE_LOG_ERROR("deleting temp key:%s failed", private_key_file.c_str());
                }
            }
        }

        auto ca_cert_file_str = cubenet_options_.secret_.ca_cert_file_;
        auto cert_file_str = cubenet_options_.secret_.cert_file_;
        auto key_file_str = cubenet_options_.secret_.key_file_;
        if (!ca_cert_file_str.empty() && !cert_file_str.empty() && !key_file_str.empty()) {
            // Extend the relative path into an absolute path
            server_option.ca_cert_file_ = ca_cert_file_str;
            server_option.cert_file_ = cert_file_str;
            server_option.key_file_ = key_file_str;
            server_option.key_passwd_ = key_passwd;

            cert_option.disable_tls_cert_ = cubenet_options_.disable_tls_cert_;
        }

        // start all support servers
        for (const auto& np : local_node_endpoints_) {
            if (np.protocol_ == NetworkType::kTCP) {
                if (!CreateTcpServer(np, channel_option)) {
                    return false;
                }
            } else if (np.protocol_ == NetworkType::kNOISETCP) {
                if (!CreateNoiseTcpServer(np, channel_option)) {
                    return false;
                }
            } else if (np.protocol_ == NetworkType::kTLS) {
                if (!CreateTlsServer(np, channel_option, server_option, cert_option)) {
                    return false;
                }
            }
        }

        return true;
    } catch (const std::exception& error) {
        CUBE_LOG_ERROR("InitializeNetwork failed, catch exception:%s", error.what());
        return false;
    }
}

bool TransportImpl::CreateTcpServer(const NodeEndPoint& np, ChannelOption& channel_option) {
    if (np.protocol_ != NetworkType::kTCP) {
        return false;
    }

    ServerInfo sinfo;
    sinfo.protocol_ = np.protocol_;
    sinfo.np_ = np;
    sinfo.tcp_server_ =
        TCPServer::CreateTCPServer(acceptor_thread_group_,
                                   shared_from_base<TransportImpl>(), handler_thread_group_);
    if (!sinfo.tcp_server_->Initialize(np.ip_, np.port_, channel_option)) {
        CUBE_LOG_ERROR("CreateTcpServer failed of host:%s port:%u", np.ip_.c_str(), np.port_);
        return false;
    }
    servers_.push_back(sinfo);

    CUBE_LOG_INFO("CreateTcpServer ok of host:%s port:%u", np.ip_.c_str(), np.port_);
    return true;
}

bool TransportImpl::CreateNoiseTcpServer(const NodeEndPoint& np, ChannelOption& channel_option) {
    if (np.protocol_ != NetworkType::kNOISETCP) {
        return false;
    }
    channel_option.isNoise_ = true;
    CUBE_LOG_INFO("CreateNoiseTcpServer begin of host:%s port:%u", np.ip_.c_str(), np.port_);

    ServerInfo sinfo;
    sinfo.protocol_ = np.protocol_;
    sinfo.np_ = np;
    sinfo.tcp_server_ =
        TCPServer::CreateTCPServer(acceptor_thread_group_,
                                   shared_from_base<TransportImpl>(), handler_thread_group_);
    if (!sinfo.tcp_server_->Initialize(np.ip_, np.port_, channel_option)) {
        CUBE_LOG_WARN("CreateNoiseTcpServer failed of host:%s port:%u", np.ip_.c_str(), np.port_);
        return false;
    }
    servers_.push_back(sinfo);

    CUBE_LOG_INFO("CreateNoiseTcpServer ok of host:%s port:%u", np.ip_.c_str(), np.port_);
    return true;
}

bp::ptree TransportImpl::GetAllSessions() {
    bp::ptree info_root;

    auto all_delivers = GetAllDelivers();

    auto get_start_time_utc8 = [](std::chrono::time_point<std::chrono::system_clock> start_time) -> std::string {
        auto utc8_time = start_time + std::chrono::hours{8};
        auto utc8_seconds = std::chrono::floor<std::chrono::seconds>(utc8_time);
        std::time_t tt = std::chrono::system_clock::to_time_t(utc8_seconds);
        std::tm tm_utc8 = *std::gmtime(&tt);
        std::ostringstream oss;
        oss << std::put_time(&tm_utc8, "%Y-%m-%d %H:%M:%S");
        return oss.str();
    };

    for (const auto& item : all_delivers) {
        auto nid = item.first;
        auto d = item.second;
        auto ss = d->GetAllSession();
        std::vector<uint32_t> priority_vec;
        bp::ptree priority_root;
        bp::ptree v2_sessions_root;
        for (const auto& s : ss) {
            bp::ptree p_root;
            p_root.put("", (uint32_t)s->GetPriority());
            priority_root.push_back(std::make_pair("", p_root));

            bp::ptree v2_p_root;
            auto real_degree = s->RealDegree();
            std::string role = "client";
            if (real_degree == InOutDegree::kInDegree) {
                role = "server";
            }
            auto start_time = s->GetStartTime();
            auto start_time_str = get_start_time_utc8(start_time);
            v2_p_root.put("sessionid", s->GetSessionId().value_.hex().substr(0, 8).c_str());
            v2_p_root.put("start_time", start_time_str);
            v2_p_root.put("remote_sessionid", s->GetRemoteSid());
            v2_p_root.put("priority", (uint32_t)s->GetPriority());
            v2_p_root.put("src_ip_port", s->GetChannel()->GetLocalAddr().address().to_string() + std::string(":") + std::to_string(s->GetChannel()->GetLocalAddr().port()));
            v2_p_root.put("dest_ip_port", s->GetChannel()->GetRemoteAddr().address().to_string() + std::string(":") + std::to_string(s->GetChannel()->GetRemoteAddr().port()));
            v2_p_root.put("role", role);
            v2_sessions_root.push_back(std::make_pair("", v2_p_root));

        }

        bp::ptree ss_root;
        ss_root.put("size", d->GetSessionSize());
        ss_root.put_child("sessions", priority_root);
        ss_root.put_child("v2_sessions", v2_sessions_root);

        info_root.put_child(HexEncode(nid), ss_root);
    }
    return info_root;
}

bool TransportImpl::CreateTlsServer(const NodeEndPoint& np, ChannelOption& channel_option,
                                    SSLOption& server_option, CertVerifyOption& cert_option) {
    if (np.protocol_ != NetworkType::kTLS) {
        return false;
    }

    ServerInfo sinfo;
    sinfo.protocol_ = np.protocol_;
    sinfo.np_ = np;
    sinfo.tcp_server_ =
        TLSServer::CreateTLSServer(acceptor_thread_group_,
                                   shared_from_base<TransportImpl>(), handler_thread_group_);
    if (!sinfo.tcp_server_) {
        CUBE_LOG_WARN("CreateTlsServer failed of host:%s port:%u", np.ip_.c_str(), np.port_);
        return false;
    }

    auto tls_svr = std::dynamic_pointer_cast<TLSServer>(sinfo.tcp_server_);
    if (!tls_svr->Initialize(np.ip_, np.port_, channel_option, server_option, cert_option)) {
        CUBE_LOG_WARN("CreateTlsServer failed of host:%s port:%u", np.ip_.c_str(), np.port_);
        return false;
    }
    servers_.push_back(sinfo);

    CUBE_LOG_INFO("CreateTlsServer ok of host:%s port:%u", np.ip_.c_str(), np.port_);
    return true;
}

std::shared_ptr<Session> TransportImpl::OnConnect(std::shared_ptr<Channel> channel,
                                                  NetworkType type) {
    auto self = shared_from_base<TransportImpl>();
    auto deliver = Transport::CreateDeliverInstance(self);
    return deliver->OnConnect(channel, type);
}

std::shared_ptr<TCPServer> TransportImpl::GetServer(NetworkType type) const {
    for (auto& info : servers_) {
        if (info.protocol_ == type) {
            return info.tcp_server_;
        }
    }

    CUBE_LOG_WARN("GetServer failed of protocol:%u", type);
    return nullptr;
}

bool TransportImpl::Startup() {
    // start all threads
    if (!acceptor_thread_group_->Startup() || !handler_thread_group_->Startup()
        || !inner_worker_thread_group_->Startup()
        || !worker_thread_group_->Startup()
        || !alive_check_thread_group_->Startup()
        || !connect_manager_thread_group_->Startup()) {
        CUBE_LOG_ERROR("group tartup io thread group failed.");
        return false;
    }

    // init and fill alive_check_map size
    InitAliveCheckMap();

    for (auto& server : servers_) {
        try {
            server.tcp_server_->Run();
        } catch (const std::runtime_error& e) {
            CUBE_LOG_ERROR(
                "transport startup failed, server protocol:%u ip:%s port:%u runtime_error:%s",
                server.protocol_, server.np_.ip_, server.np_.port_, e.what());
            return false;
        }
        CUBE_LOG_INFO("transport startup ok, server protocol:%u ip:%s port:%u", server.protocol_,
                      server.np_.ip_, server.np_.port_);
    }

    // check connect timeout
    OnCheckConnTimeOut();
    // start alive check
    OnAliveCheckTimer();
    if (connection_options_.zombie_session_options_.zombie_action_ != ZombieAction::kDsiabled) {
        // start all stat channel check
        OnCheckZombieSession();
    }

    // for test
    if (cube_admin_ && cube_admin_->GetCubeFirewall()) {
        if (cube_admin_->GetCubeFirewall()->QueryNodeTables(global_host_->GetNid())) {
            cube_admin_->GetCubeFirewall()->QueryNodeTables(global_host_->GetNid())->PrintRules();
        }
    }

    return true;
}

bool TransportImpl::Shutdown() {
    {
        std::unique_lock<std::mutex> lock(deliver_map_mutex_);
        for (auto& item : deliver_map_) {
            item.second->Destroy();
        }
        deliver_map_.clear();
        CUBE_LOG_INFO("TransportImpl clear all deliver map");
    }

    if (alive_check_timer_) {
        alive_check_timer_->Cancel();
    }
    if (conn_timer_) {
        conn_timer_->Cancel();
    }
    if (check_all_stat_session_timer_) {
        check_all_stat_session_timer_->Cancel();
    }
    if (connect_manager_thread_group_) {
        connect_manager_thread_group_->Shutdown();
    }

    for (auto& server : servers_) {
        server.tcp_server_->ShutDown();
        // if put ShutDown in IoContext, maybe never be called because IoContext Shutdown
        // acceptor_thread_group_->GetIoContext()->post(
        //    [this, &server]() { server.tcp_server_->ShutDown(); });
    }

    if (acceptor_thread_group_) {
        acceptor_thread_group_->Shutdown();
    }
    if (handler_thread_group_) {
        handler_thread_group_->Shutdown();
    }
    if (worker_thread_group_) {
        worker_thread_group_->Shutdown();
    }
    if (inner_worker_thread_group_) {
        inner_worker_thread_group_->Shutdown();
    }
    if (alive_check_thread_group_) {
        alive_check_thread_group_->Shutdown();
    }

    for (auto& server : servers_) {
        server.tcp_server_.reset();
    }
    CUBE_LOG_INFO("TransportImpl shutdown successfully");
    return true;
}

bool TransportImpl::AddPendingChannel(const std::string& role, const std::string& nid, const std::shared_ptr<Channel>& c,
                                      NetworkType network_type, NetworkPriority priority, const std::string& ip, uint16_t port) {
    std::lock_guard<std::mutex> lock(pending_channels_mutex_);
    std::string key = role + std::string("_") + HexEncode(nid) + std::string("_") + std::to_string(network_type) + std::string("_") +
                      std::to_string(priority) + std::string("_") + ip + std::string("_") + std::to_string(port);
    auto ifind = pending_channels_.find(key);
    if (ifind != pending_channels_.end()) {
        CUBE_LOG_INFO("channels exist donot add: key:%s channelid:%lu %s:%u",
                        key.c_str(), c->GetId(), c->GetRemoteAddr().address().to_string(), c->GetRemoteAddr().port());
        return false;
    }

    PendingChannelInfo pinfo;
    pinfo.create_time_ = std::chrono::steady_clock::now();
    pinfo.role_ = role;
    pinfo.nid_ = nid;
    pinfo.network_type_ = network_type;
    pinfo.priority_ = priority;
    pinfo.ip_ = ip;
    pinfo.port_ = port;
    pinfo.channel_ = c;
    pending_channels_[key] = pinfo;
    CUBE_LOG_INFO("add to pending_channels: key:%s channelid:%lu %s:%u",
                    key.c_str(), c->GetId(), c->GetRemoteAddr().address().to_string(), c->GetRemoteAddr().port());
    return true;
}

bool TransportImpl::AddPendingChannel(const std::string& role, const std::string& nid, const std::shared_ptr<Channel>& c,
                                      NetworkType network_type, NetworkPriority priority) {
    std::lock_guard<std::mutex> lock(pending_channels_mutex_);
    std::string key = role + std::string("_") + HexEncode(nid) + std::string("_") + std::to_string(network_type) + std::string("_") +
                      std::to_string(priority);
    auto ifind = pending_channels_.find(key);
    if (ifind != pending_channels_.end()) {
        CUBE_LOG_INFO("channels exist donot add: key:%s channelid:%lu %s:%u",
                        key.c_str(), c->GetId(), c->GetRemoteAddr().address().to_string(), c->GetRemoteAddr().port());
        return false;
    }

    PendingChannelInfo pinfo;
    pinfo.create_time_ = std::chrono::steady_clock::now();
    pinfo.role_ = role;
    pinfo.nid_ = nid;
    pinfo.network_type_ = network_type;
    pinfo.priority_ = priority;
    pinfo.channel_ = c;
    pending_channels_[key] = pinfo;
    CUBE_LOG_INFO("add to pending_channels: key:%s channelid:%lu %s:%u",
                    key.c_str(), c->GetId(), c->GetRemoteAddr().address().to_string(), c->GetRemoteAddr().port());
    return true;
}

bool TransportImpl::RemovePendingChannel(const std::string& role, const std::string& nid, NetworkType network_type,
                                         NetworkPriority priority, const std::string& ip, uint16_t port) {
    std::lock_guard<std::mutex> lock(pending_channels_mutex_);
    std::string key = role + std::string("_") + HexEncode(nid) + std::string("_") + std::to_string(network_type) + std::string("_") +
                      std::to_string(priority) + std::string("_") + ip + std::string("_") + std::to_string(port);
    auto ifind = pending_channels_.find(key);
    if (ifind == pending_channels_.end()) {
        CUBE_LOG_INFO("channels not exist in pending_channels: key:%s", key.c_str());
        return true;
    }
    auto c = ifind->second.channel_;
    CUBE_LOG_INFO("remove from pending_channels: key:%s channelid:%lu %s:%u",
                    key.c_str(), c->GetId(), c->GetRemoteAddr().address().to_string(), c->GetRemoteAddr().port());

    pending_channels_.erase(ifind);
    return true;
}

bool TransportImpl::RemovePendingChannel(const std::shared_ptr<Channel>& c) {
    std::lock_guard<std::mutex> lock(pending_channels_mutex_);
    for (auto it = pending_channels_.begin(); it != pending_channels_.end(); ) {
        auto key = it->first;
        auto& pinfo = it->second;
        auto c2 = pinfo.channel_;
        if (c2->GetId() == c->GetId()) {
            CUBE_LOG_INFO("remove from pending_channels: key:%s channelid:%lu %s:%u",
                key.c_str(), c->GetId(), c->GetRemoteAddr().address().to_string(), c->GetRemoteAddr().port());

            pending_channels_.erase(it);
            return true;
        }
        ++it;
    }
    return true;
}

// query pending channel of remote_ip:remote_port, if in, meaning last one connect not timeout,
// so do not need re-connect
bool TransportImpl::QueryPendingChannel(const std::string& role, const std::string& nid, NetworkType network_type,
                                        NetworkPriority priority, const std::string& ip, uint16_t port) {
    std::lock_guard<std::mutex> lock(pending_channels_mutex_);
    std::string key = role + std::string("_") + HexEncode(nid) + std::string("_") + std::to_string(network_type) + std::string("_") +
                      std::to_string(priority) + std::string("_") + ip + std::string("_") + std::to_string(port);
    auto ifind = pending_channels_.find(key);
    if (ifind == pending_channels_.end()) {
        return false;
    }
    return true;
}

void TransportImpl::OnCheckConnTimeOut() {
    // close channel if not connected after connection check interval
    std::vector<std::shared_ptr<Channel>> chlist;
    {
        std::lock_guard<std::mutex> lock(pending_channels_mutex_);
        auto now = std::chrono::steady_clock::now();
        auto& channels = pending_channels_;
        auto it = channels.begin();
        while (it != channels.end()) {
            auto ch = it->second.channel_;
            auto diff =
                std::chrono::duration_cast<std::chrono::milliseconds>(now - it->second.create_time_).count();
            if (diff > channel_option_.connect_timeout_) {
                CUBE_LOG_ERROR(
                    "client connect pending channelid:%lu %s:%u timeout:%lu, will removed",
                    ch->GetId(), ch->GetRemoteAddr().address().to_string(),
                    ch->GetRemoteAddr().port(), diff);
                {
                    // auto label = std::make_pair("target", ch->GetRemoteAddr().address().to_string() +  std::to_string(ch->GetRemoteAddr().port()));
                    auto label = std::make_pair("target", HexEncode(ch->GetNodeId()));
                    CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_FAIL_CONNECTION_NUM, label);

                    std::map<std::string, std::string> label_map;
                    // label_map["target"] = ch->GetRemoteAddr().address().to_string() +  std::to_string(ch->GetRemoteAddr().port());
                    label_map["target"] = HexEncode(ch->GetNodeId());
                    label_map["priority"] = std::to_string(it->second.priority_);
                    CETINA_COUNTER_INC_WITH_LABELS(K_CUBENET_FAIL_CONNECTION_NUM, label_map);
                }
                chlist.push_back(ch);
                // ch->Disconnect();
                it = channels.erase(it);
            } else {
                ++it;
            }
        }
    }

    for (const auto& ch : chlist) {
        ch->Disconnect();
    }

    // attention: re-connect under uplevel control, so here in transport not re-connect
    // reset timer for next connection check, register twice causes problem
    conn_timer_->ExpiresAfter(check_conn_timeout_interval_);
    auto self = shared_from_base<TransportImpl>();
    conn_timer_->AsyncWait(std::bind(&TransportImpl::OnCheckConnTimeOut, self));
}

void TransportImpl::InitAliveCheckMap() {
    // one io_context for one thread
    auto handle_thread_group_all_iocontext = handler_thread_group_->GetAllIoContextWrapper();
    auto worker_thread_group_all_iocontext = worker_thread_group_->GetAllIoContextWrapper();
    auto inner_worker_thread_group_all_iocontext = inner_worker_thread_group_->GetAllIoContextWrapper();

    auto self = shared_from_base<TransportImpl>();
    auto callback = [this, self]() -> void {
        std::thread::id thread_id = std::this_thread::get_id();
        std::ostringstream oss;
        oss << thread_id;
        std::string thread_id_str = oss.str();

        auto ta_info = std::make_shared<ThreadAliveInfo>();
        ta_info->last_alive_time_ = GetCurrentTimestamp();

        std::unique_lock<std::mutex> lock(alive_check_map_mutex_);
        alive_check_map_[thread_id_str] = ta_info;
        CUBE_LOG_INFO("alive_check_map add new thread_id:%s, map size:%zu", thread_id_str.c_str(), alive_check_map_.size());
    };

    uint32_t all_thread_size = handle_thread_group_all_iocontext.size() + worker_thread_group_all_iocontext.size() + inner_worker_thread_group_all_iocontext.size();

    for (const auto& item : handle_thread_group_all_iocontext) {
        item->get_io_ctx()->post(callback);
    }
    for (const auto& item : worker_thread_group_all_iocontext) {
        item->get_io_ctx()->post(callback);
    }
    for (const auto& item : inner_worker_thread_group_all_iocontext) {
        item->get_io_ctx()->post(callback);
    }

    while (true) {
        {
            std::unique_lock<std::mutex> lock(alive_check_map_mutex_);
            if (alive_check_map_.size() == all_thread_size) {
                CUBE_LOG_INFO("alive_check_map is ready, size:%zu, all_thread_size:%u", alive_check_map_.size(), all_thread_size);
                break;
            }

            CUBE_LOG_INFO("alive_check_map not ready yet, size:%zu, all_thread_size:%u", alive_check_map_.size(), all_thread_size);
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

void TransportImpl::OnAliveCheckTimer() {
    if (alive_check_options_.alive_check_interval_ == 0) {
        CUBE_LOG_INFO("alive_check timer not enable, cause alive_check_interval:%lu", alive_check_options_.alive_check_interval_);
        return;
    }

    auto handle_thread_group_all_iocontext = handler_thread_group_->GetAllIoContextWrapper();
    auto worker_thread_group_all_iocontext = worker_thread_group_->GetAllIoContextWrapper();
    auto inner_worker_thread_group_all_iocontext = inner_worker_thread_group_->GetAllIoContextWrapper();

    auto self = shared_from_base<TransportImpl>();
    auto callback = [this, self]() -> void {
        std::thread::id thread_id = std::this_thread::get_id();
        std::ostringstream oss;
        oss << thread_id;
        std::string thread_id_str = oss.str();

        // no lock here, and assert thread_id in map already
        const auto& alive_info = alive_check_map_[thread_id_str];
        std::unique_lock<std::mutex> lock(alive_info->m_);
        alive_info->alive_counter_++;
        alive_info->last_alive_time_ = GetCurrentTimestamp();
        CUBE_LOG_INFO("alive_check_map get thread_id:%s, update alive_counter:%lu", thread_id_str.c_str(), alive_info->alive_counter_.load());
    };

    auto timestamp_to_string_callback = [](int64_t timestamp_seconds) -> std::string {
        // Convert timestamp (seconds) to std::chrono::system_clock time point
        auto time_point = std::chrono::system_clock::time_point(std::chrono::seconds(timestamp_seconds));

        // Convert to time_t for formatting
        std::time_t tt = std::chrono::system_clock::to_time_t(time_point);

        // Format as string (local time)
        std::ostringstream oss;
        oss << std::put_time(std::localtime(&tt), "%Y-%m-%d %H:%M:%S");
        return oss.str();
    };

    for (const auto& item : handle_thread_group_all_iocontext) {
        item->get_io_ctx()->post(callback);
    }
    for (const auto& item : worker_thread_group_all_iocontext) {
        item->get_io_ctx()->post(callback);
    }
    for (const auto& item : inner_worker_thread_group_all_iocontext) {
        item->get_io_ctx()->post(callback);
    }

    auto now = GetCurrentTimestamp();
    for (const auto& item : alive_check_map_) {
        auto thread_id_str = item.first;
        auto alive_info = item.second;
        std::unique_lock<std::mutex> lock(alive_info->m_);
        std::string last_alive_date = timestamp_to_string_callback(uint64_t(alive_info->last_alive_time_ / 1000));
        bool deadlock_happened = false;
        if (now - alive_info->last_alive_time_ > alive_check_options_.deadlock_check_) {
            // maybe deadlock happened
            deadlock_happened = true;
        }

        {
            // metrics
            auto label = std::make_pair("thread_id", thread_id_str);
            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_THREAD_IS_ALIVE, alive_info->alive_counter_.load(), label);
        }

        CUBE_LOG_INFO("alive_check thread_id:%s counter:%lu last_alive_date:%s %s", thread_id_str.c_str(),
                      alive_info->alive_counter_.load(), last_alive_date.c_str(),
                      deadlock_happened ? "deadlock_happened" : "no_deadlock");
    }

    std::chrono::milliseconds alive_check_interval_ = std::chrono::milliseconds(alive_check_options_.alive_check_interval_);
    alive_check_timer_->ExpiresAfter(alive_check_interval_);
    alive_check_timer_->AsyncWait(std::bind(&TransportImpl::OnAliveCheckTimer, self));
}

std::map<std::string, std::vector<std::string>> TransportImpl::GetAliveCheckInfo() {
    auto timestamp_to_string_callback = [](int64_t timestamp_seconds) -> std::string {
        // Convert timestamp (seconds) to std::chrono::system_clock time point
        auto time_point = std::chrono::system_clock::time_point(std::chrono::seconds(timestamp_seconds));

        // Convert to time_t for formatting
        std::time_t tt = std::chrono::system_clock::to_time_t(time_point);

        // Format as string (local time)
        std::ostringstream oss;
        oss << std::put_time(std::localtime(&tt), "%Y-%m-%d %H:%M:%S");
        return oss.str();
    };

    // map
    // key: thread_id_str
    // value: [last_alive_date, deadlock_happened or no_deadlock]

    std::map<std::string, std::vector<std::string>> alive_check_result;

    auto now = GetCurrentTimestamp();
    for (const auto& item : alive_check_map_) {
        std::vector<std::string> value;
        auto thread_id_str = item.first;
        auto alive_info = item.second;
        std::unique_lock<std::mutex> lock(alive_info->m_);
        std::string last_alive_date = timestamp_to_string_callback(uint64_t(alive_info->last_alive_time_ / 1000));
        value.push_back(last_alive_date);
        if (now - alive_info->last_alive_time_ > alive_check_options_.deadlock_check_) {
            // maybe deadlock happened
            value.push_back("deadlock_happened");
        } else {
            value.push_back("no_deadlock");
        }

        alive_check_result[thread_id_str] = value;
    }

    return alive_check_result;
}

bool TransportImpl::OnVerifyNetworkAccess(const std::string& nid, const bytes& pubkey, uint32_t priority) {
    bool status = true;
    if (!verify_network_access_callback_ || !connection_options_.network_access_verify_) {
        return status;
    }

    status = verify_network_access_callback_(nid, asString(pubkey), priority);
    CUBE_LOG_INFO("OnVerifyNetworkAccess status:%u of nid:%s pubkey:%s priority:%u", status,
                  HexSubstr(nid).c_str(), asString(pubkey).c_str(), priority);
    return status;
}

void TransportImpl::DestroyDeliver(const std::string& nid) {
    DeliverPtr d = nullptr;
    {
        std::unique_lock<std::mutex> lock(deliver_map_mutex_);
        auto ifind = deliver_map_.find(nid);
        if (ifind == deliver_map_.end()) {
            CUBE_LOG_WARN("destroy deliver failed, not found deliver of nid:%s",
                          HexEncode(nid).c_str());
            return;
        }

        d = ifind->second;
        deliver_map_.erase(ifind);
        d->inuse_flag_.store(false);
        auto size = deliver_map_.size();
        CUBE_LOG_INFO("destroy deliver ok of nid:%s deliver_map size:%zu", HexSubstr(nid).c_str(), size);
    }
    if (d) {
        d->Destroy();
    }

    // call heartbeat failed callback
    for (const auto& cb : heartbeat_callback_vec_) {
        cb(nid);
    }
}

DeliverPtr TransportImpl::GetDeliver(const std::string& nid) {
    std::unique_lock<std::mutex> lock(deliver_map_mutex_);
    auto ifind = deliver_map_.find(nid);
    if (ifind == deliver_map_.end()) {
        return nullptr;
    }

    return ifind->second;
}

std::map<std::string, DeliverPtr> TransportImpl::GetAllDelivers() {
    std::unique_lock<std::mutex> lock(deliver_map_mutex_);
    return deliver_map_;
}

bool TransportImpl::RemoveDeliver(const std::string& nid) {
    std::unique_lock<std::mutex> lock(deliver_map_mutex_);
    auto ifind = deliver_map_.find(nid);
    if (ifind != deliver_map_.end()) {
        CUBE_LOG_INFO("remove deliver:%p ok of nid:%s deliver_map size:%zu",
                       fmt::ptr(ifind->second.get()), HexSubstr(nid).c_str(), deliver_map_.size());
        ifind->second->inuse_flag_.store(false);
        deliver_map_.erase(ifind);
        return true;
    }

    return false;
}

// return pair
// 1. the first is bool, meaning add ok or failed;
// 2. the second is DeliverPtr, if add ok, then return given deliver; if add failed, then return old deliver
std::pair<bool, DeliverPtr> TransportImpl::AddDeliver(const std::string& nid, DeliverPtr deliver) {
    std::unique_lock<std::mutex> lock(deliver_map_mutex_);
    auto ifind = deliver_map_.find(nid);
    if (ifind != deliver_map_.end()) {
        return {false, ifind->second};
    }

    deliver_map_[nid] = deliver;
    deliver->inuse_flag_.store(true);
    CUBE_LOG_INFO("add deliver:%p ok of nid:%s deliver_map size:%zu", fmt::ptr(deliver.get()),
                   HexSubstr(nid).c_str(), deliver_map_.size());
    return {true, deliver};
}

void TransportImpl::RegisterSessionDownCallback(const std::string& name, SessionDownCallback cb) {
    sessiondown_callback_vec_.push_back(cb);
    CUBE_LOG_INFO("register sessiondown callback name:%s", HexEncode(name).c_str());
}

void TransportImpl::RegisterCheckFullMeshExistCallback(CheckFullMeshExistCallback cb) {
    check_fullmesh_exist_callback_ = cb;
    CUBE_LOG_INFO("register sessionadd meshcheck callback");
}

void TransportImpl::RegisterHeartbeatFailedCallback(const std::string& name, OfflineCallback cb) {
    heartbeat_callback_vec_.push_back(cb);
    CUBE_LOG_INFO("register heartbeatfailed callback name:%s", HexEncode(name).c_str());
}

void TransportImpl::RegisterVerifyNetworkAccessCallback(OnVerifyNetworkAccessCallback cb) {
    verify_network_access_callback_ = cb;
    CUBE_LOG_INFO("register verify network access callback");
}

void TransportImpl::RegisterHandshakeNidMismatchCallback(const std::string& name, HandshakeNidMismatchCallback cb) {
    handshakenidmismatch_callback_vec_.push_back(cb);
    CUBE_LOG_INFO("register handshakenidmismatch callback name:%s", HexEncode(name).c_str());
}

void TransportImpl::RegisterAddNodeAfterConnectedCallback(const std::string& name, OnAddNodeAfterConnectedCallback cb) {
    addnode_after_conn_callback_vec_.push_back(cb);
    CUBE_LOG_INFO("register addnodeafterconnected callback name:%s", HexEncode(name).c_str());
}

bool TransportImpl::SetMemoryStat(const MemoryStatPtr& mem_stat) {
    if (mem_stat_) {
        CUBE_LOG_WARN("TransportImpl set mem_stat failed, already setted");
        return false;
    }

    mem_stat_ = mem_stat;
    return true;
}

MemoryStatPtr TransportImpl::GetMemoryStat() const {
    return mem_stat_;
}

void TransportImpl::AddStatSession(std::shared_ptr<Session> session) {
    if (connection_options_.zombie_session_options_.zombie_action_ == ZombieAction::kDsiabled) {
        return;
    }

    std::unique_lock<std::mutex> lock(all_stat_sessions_mutex_);
    auto chan_id = session->GetChannel()->GetId();
    all_stat_sessions_[chan_id] = session;

    CUBE_LOG_INFO("AddStatSession channelid:%llu sessionid:%s, total size:%zu",
                  chan_id, session->GetSessionId().value_.hex().substr(0, 8).c_str(), all_stat_sessions_.size());
}

// if enable && exist in deliver_map && idle_time > max_idle_time && waiting_write_size == 0
void TransportImpl::OnCheckZombieSession() {
    if (connection_options_.zombie_session_options_.zombie_action_ == ZombieAction::kDsiabled) {
        return;
    }

    // default max_session_idle_time is 5min
    std::chrono::milliseconds max_session_idle_time(connection_options_.zombie_session_options_.max_session_idle_time_);
    std::vector<std::weak_ptr<Session>> zombie_sessions_vec;
    {
        std::unique_lock<std::mutex> lock(all_stat_sessions_mutex_);
        auto now = std::chrono::steady_clock::now();
        for (auto it = all_stat_sessions_.begin(); it != all_stat_sessions_.end();) {
            auto chan_id = it->first;
            auto session = it->second.lock();
            if (!session) {
                it = all_stat_sessions_.erase(it);
                CUBE_LOG_INFO(
                    "OnCheckZombieSession found already-disconnected session, channelid:%llu sessionid:%s, total size:%zu",
                    chan_id, "", all_stat_sessions_.size());
                continue;
            }

            auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
            auto deliver = node_session->GetDeliver();
            if (!deliver) {
                // usually not happen
                zombie_sessions_vec.push_back(session);
                if (connection_options_.zombie_session_options_.zombie_action_ == ZombieAction::kStatAndClean) {
                    it = all_stat_sessions_.erase(it);
                } else {
                    ++it;
                }

                CUBE_LOG_INFO(
                    "OnCheckZombieSession found invalid deliver, destroy session, channelid:%llu sessionid:%s, total size:%zu",
                    chan_id, session->GetSessionId().value_.hex().substr(0, 8).c_str(), all_stat_sessions_.size());
                continue;
            }

            uint64_t msg_wait_send_size = session->GetChannel()->GetMsgWaitSendSize();
            auto diff_active = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - session->GetChannel()->GetLastAliveTime());
            if ((diff_active >= max_session_idle_time) && (msg_wait_send_size == 0)
                && !(deliver->inuse_flag_.load())) {
                zombie_sessions_vec.push_back(session);
                if (connection_options_.zombie_session_options_.zombie_action_ == ZombieAction::kStatAndClean) {
                    it = all_stat_sessions_.erase(it);
                } else {
                    ++it;
                }

                CUBE_LOG_INFO(
                    "OnCheckZombieSession found zombie session, will disconnect session, channelid:%llu sessionid:%s deliver:%p deliver.use_count:%ld, total size:%zu",
                    chan_id, session->GetSessionId().value_.hex().substr(0, 8).c_str(), fmt::ptr(this), deliver.use_count(), all_stat_sessions_.size());
                continue;
            }

            ++it;
        }  // end for
    }

    {
        // metrics
        if (connection_options_.zombie_session_options_.zombie_action_ == ZombieAction::kStatAndClean) {
            if (zombie_sessions_vec.size() > 0) {
                CETINA_COUNTER_ADD(K_CUBENET_ZOMBIE_SESSION_NUM, zombie_sessions_vec.size());

                CUBE_LOG_INFO("OnCheckZombieSession found zombie session for once, size:%zu", zombie_sessions_vec.size());
            }
        } else if (connection_options_.zombie_session_options_.zombie_action_ == ZombieAction::kOnlyStat) {
            if (zombie_sessions_vec.size() > 0) {
                auto label = std::make_pair("nothing", "");
                CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_ZOMBIE_SESSION_NUM, zombie_sessions_vec.size(), label);
                CUBE_LOG_INFO("OnCheckZombieSession found zombie session for all-time, size:%zu", zombie_sessions_vec.size());
            }
        }

    }

    if (connection_options_.zombie_session_options_.zombie_action_ == ZombieAction::kStatAndClean) {
        for (auto& weak_ss : zombie_sessions_vec) {
            auto session = weak_ss.lock();
            if (session) {
                session->Destroy();
            }
        }
    }

    check_all_stat_session_timer_->ExpiresAfter(all_stat_session_check_interval_);
    auto self = shared_from_base<TransportImpl>();
    check_all_stat_session_timer_->AsyncWait(std::bind(&TransportImpl::OnCheckZombieSession, self));
}

}  // end namespace cubenet
