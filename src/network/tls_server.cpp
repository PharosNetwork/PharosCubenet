// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/tls_server.h"

#include <set>
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/channel.h"
#include "include/cubenet/network/net_event_handler.h"
#include "include/cubenet/network/ssl_channel.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "pamir/cetina/cetina.h"

using namespace boost;         // NOLINT
using namespace boost::asio;   // NOLINT

namespace cubenet {

std::shared_ptr<TLSServer> TLSServer::CreateTLSServer(std::shared_ptr<IoCtxThreadGroup> acc_thread_group,
                                                      std::shared_ptr<NetAcceptEventHandler> handler,
                                                      std::shared_ptr<IoCtxThreadGroup> io_group/* = nullptr*/) {
    std::shared_ptr<TLSServer> server(new TLSServer(acc_thread_group, handler, io_group));
    return server;
}

bool TLSServer::Initialize(const std::string& host, uint32_t port, const ChannelOption& channel_option,
                           const SSLOption& option, const CertVerifyOption& cert_option, bool auth_client) {
    if (!TCPServer::Initialize(host, port, channel_option)) {
        return false;
    }
    return SSLChannel::InitSSLContext(option, cert_option, &ssl_context_, auth_client);
}

TLSServer::TLSServer(std::shared_ptr<IoCtxThreadGroup> acc_thread_group,
                     std::shared_ptr<NetAcceptEventHandler> handler,
                     std::shared_ptr<IoCtxThreadGroup> io_group /*= nullptr*/)
    : TCPServer(acc_thread_group, handler, io_group), ssl_context_(ssl::context::sslv23) {
}

void TLSServer::HandleAccept(const system::error_code& error, std::shared_ptr<SslSocket> socket, uint32_t index) {
    if (!error) {
        // normal path, accept ok
        system::error_code ec;
        TcpEndpoint endpoint = socket->next_layer().remote_endpoint(ec);
        if (ec) {
            socket->next_layer().close();
            CUBE_LOG_ERROR("get remote endpoint failed, error:%d", ec.value());
        } else {
            if (SetFdCloseOnExec(socket->next_layer().native_handle()) == -1) {
                CUBE_LOG_ERROR("set close on exec error");
            }
            std::shared_ptr<Channel> channel = Channel::CreateSSLChannel(Channel::Type::SERVER, endpoint, socket, channel_option_);
            AddPendingChannel(channel);
            std::shared_ptr<TCPServer> self(shared_from_this());
            CUBE_LOG_INFO("accept a new connection channelid:%llu %s:%u", channel->GetId(), endpoint.address().to_string().c_str(), endpoint.port());
            {
                auto label = std::make_pair("target", endpoint.address().to_string());
                CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_ACCEPT_NUM, label);
            }
            channel->Connect(
                [self](const system::error_code& error, const std::shared_ptr<Channel>& chan) {
                    dynamic_cast<TLSServer*>(self.get())->HandleConnect(error, chan, NetworkType::kTLS);
                });
        }
        AsyncAccept(index);
    } else if (error == boost::asio::error::no_descriptors) {
        // EMFILE equivalent
        CUBE_LOG_ERROR("accept conn error:%d, too many open files, asyncwait sometime then accept", error.value());
        socket->next_layer().close();
        HandleConnect(error, std::shared_ptr<Channel>(), NetworkType::kTLS);

        std::shared_ptr<TCPServer> self(shared_from_this());
        auto& acc_backoff_timer = acc_backoff_timer_vec_[index];
        // delayed retry
        acc_backoff_timer->ExpiresAfter(std::chrono::milliseconds(300));
        acc_backoff_timer->AsyncWait([self, index](const system::error_code& e) {
            if (!e) {
                dynamic_cast<TLSServer*>(self.get())->AsyncAccept(index);
            }
        });
    } else if ((error == boost::asio::error::operation_aborted) || (error == boost::asio::error::bad_descriptor)) {
        CUBE_LOG_ERROR("accept conn error:%d, operation_aborted/bad_descriptor, stop accept", error.value());
        socket->next_layer().close();
        HandleConnect(error, std::shared_ptr<Channel>(), NetworkType::kTLS);
        return;
    } else {
        // other errors
        CUBE_LOG_ERROR("accept conn error:%d, continue to accept", error.value());
        socket->next_layer().close();
        HandleConnect(error, std::shared_ptr<Channel>(), NetworkType::kTLS);
        AsyncAccept(index);
    }
}

void TLSServer::AsyncAccept(uint32_t index) {
    CUBE_LOG_DEBUG("tls server listen");
    auto& acc = acc_vec_[index];

    auto io_grp = io_thread_group_.lock();
    boost::asio::io_context& io_ctx = io_grp ? *(io_grp->GetIoContext())
                                              : static_cast<boost::asio::io_context&>(acc->get_executor().context());
    std::shared_ptr<SslSocket> socket(new SslSocket(io_ctx, ssl_context_));
    auto self(shared_from_this());
    acc->async_accept(socket->next_layer(), [socket, index, self](const boost::system::error_code& error) {
        dynamic_cast<TLSServer*>(self.get())->HandleAccept(error, socket, index);
    });

}

std::shared_ptr<Channel> TLSServer::CreateChannel(const TcpEndpoint& endpoint,
                                                  std::shared_ptr<IoContext> service) {
    std::shared_ptr<SslSocket> socket(new SslSocket(*service, ssl_context_));
    std::shared_ptr<Channel> channel =
        Channel::CreateSSLChannel(Channel::Type::CLIENT, endpoint, socket, channel_option_);

    return channel;
}

std::shared_ptr<Channel> TLSServer::CreateChannel(const std::string& domain,
                                                  std::shared_ptr<IoContext> service) {
    std::shared_ptr<SslSocket> socket(new SslSocket(*service, ssl_context_));
    std::shared_ptr<Channel> channel =
        Channel::CreateSSLChannel(domain, socket, channel_option_);
    return channel;
}

/*
bool TLSServer::UpdateCertOption(const CertVerifyOption& cert_option) {
    std::set<std::string> revoke_number_set;
    if (!SSLChannel::ReadCrlFile(cert_option.crl_file_, revoke_number_set)) {
        CUBE_LOG_WARN("read crl file failed");
        return false;
    }
    for (auto& number : cert_option.serial_number_list_) {
        revoke_number_set.insert(number);
    }
    acc_->get_executor().post([this, revoke_number_set, cert_option]() {
        SSLChannel::UpdateVerifyCallback(&ssl_context_, revoke_number_set, cert_option);
    });
    return true;
}
*/

}  // namespace cubenet
