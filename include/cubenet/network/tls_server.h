// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_TLSSERVER_H_
#define CUBE_NET_NETWORK_TLSSERVER_H_

#include <memory>
#include <string>

#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/stream.hpp>

#include "include/cubenet/network/tcp_server.h"
#include "include/cubenet/network/io_ctx_thread_group.h"

namespace cubenet {

class NetAcceptEventHandler;
struct SSLOption;
struct CertVerifyOption;

class TLSServer : public TCPServer {
public:
    virtual ~TLSServer() = default;
    static std::shared_ptr<TLSServer> CreateTLSServer(std::shared_ptr<IoCtxThreadGroup> acc_thread_group,
                                                      std::shared_ptr<NetAcceptEventHandler> handler,
                                                      std::shared_ptr<IoCtxThreadGroup> io_group = nullptr);

    bool Initialize(const std::string& host, uint32_t port, const ChannelOption& channel_option,
                    const SSLOption& option, const CertVerifyOption& cert_option, bool auth_client = true);

    std::shared_ptr<Channel> CreateChannel(const TcpEndpoint& endpoint,
                                           std::shared_ptr<IoContext> service) override;

    // for client
    std::shared_ptr<Channel> CreateChannel(const std::string& domain,
                                           std::shared_ptr<IoContext> service) override;

    // bool UpdateCertOption(const CertVerifyOption& cert_option);

protected:
    TLSServer(std::shared_ptr<IoCtxThreadGroup> acc_thread_group,
              std::shared_ptr<NetAcceptEventHandler> handler,
              std::shared_ptr<IoCtxThreadGroup> io_group = nullptr);
    virtual void HandleAccept(const boost::system::error_code& error,
                      std::shared_ptr<SslSocket> socket, uint32_t index);
    void AsyncAccept(uint32_t index) override;

protected:
    boost::asio::ssl::context ssl_context_;
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_TLSSERVER_H_
