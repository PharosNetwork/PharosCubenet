// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_TCPSERVER_H_
#define CUBE_NET_NETWORK_TCPSERVER_H_

#include <map>
#include <memory>
#include <string>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/program_options/variables_map.hpp>
#include <boost/system/error_code.hpp>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/network/tcp_channel.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/utils/p2p_utils.h"

namespace cubenet {

class NetAcceptEventHandler;

class TCPServer : public std::enable_shared_from_this<TCPServer> {
public:
    virtual ~TCPServer();

    static std::shared_ptr<TCPServer> CreateTCPServer(
        std::shared_ptr<IoCtxThreadGroup> acc_thread_group, std::shared_ptr<NetAcceptEventHandler> handler,
        std::shared_ptr<IoCtxThreadGroup> io_thread_group = nullptr);

    bool Initialize(const std::string& host, uint32_t port, const ChannelOption& channel_option);
    void Run();
    virtual void ShutDown();
    virtual std::shared_ptr<Channel> CreateChannel(const TcpEndpoint& endpoint,
                                                   std::shared_ptr<IoContext> io_service);
    // for client
    virtual std::shared_ptr<Channel> CreateChannel(const std::string& domain,
                                                   std::shared_ptr<IoContext> io_service);

protected:
    TCPServer(std::shared_ptr<IoCtxThreadGroup> acc_thread_group, std::shared_ptr<NetAcceptEventHandler> handler,
              std::shared_ptr<IoCtxThreadGroup> io_thread_group = nullptr);
    virtual void HandleConnect(const boost::system::error_code& error,
                               const std::shared_ptr<Channel>& channel, NetworkType type);
    virtual void AsyncAccept(uint32_t index);
    void HandleAccept(const boost::system::error_code& error, std::shared_ptr<TcpSocket> socket, uint32_t index);
    void AddPendingChannel(const std::shared_ptr<Channel>& c);
    void RemovePendingChannel(const std::shared_ptr<Channel>& c);
    std::shared_ptr<NetAcceptEventHandler> GetEventHandler();

protected:
    ChannelOption channel_option_;
    std::weak_ptr<IoCtxThreadGroup> acc_thread_group_;
    std::weak_ptr<IoCtxThreadGroup> io_thread_group_;
    std::vector<std::shared_ptr<boost::asio::ip::tcp::acceptor>> acc_vec_;
    std::vector<std::shared_ptr<Timer>> acc_backoff_timer_vec_;

private:
    TCPServer(const TCPServer&) = delete;
    TCPServer(const TCPServer&&) = delete;
    void operator=(const TCPServer&) = delete;
    void CheckTimeout();

    std::string host_;
    uint32_t port_ = 0;
    std::shared_ptr<NetAcceptEventHandler> handler_;
    std::mutex pending_channels_mutex_;
    std::mutex pending_sessions_mutex_;
    std::map<std::shared_ptr<Channel>, std::chrono::time_point<std::chrono::steady_clock>>
        pending_channels_;
    std::map<std::shared_ptr<Session>, std::chrono::time_point<std::chrono::steady_clock>>
        pending_sessions_;
    std::shared_ptr<Timer> check_timeout_timer_;
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_TCPSERVER_H_
