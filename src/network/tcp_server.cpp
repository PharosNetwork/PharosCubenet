// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/tcp_server.h"

#include <algorithm>

#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/channel.h"
#include "include/cubenet/network/net_event_handler.h"
#include "include/cubenet/network/session.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "pamir/cetina/cetina.h"

using namespace boost;        // NOLINT
using namespace boost::asio;  // NOLINT

namespace cubenet {

const uint32_t K_TIMER_INTERVAL = 10000;  // 10s

std::shared_ptr<TCPServer> TCPServer::CreateTCPServer(
    std::shared_ptr<IoCtxThreadGroup> acc_thread_group,
    std::shared_ptr<NetAcceptEventHandler> handler,
    std::shared_ptr<IoCtxThreadGroup> io_thread_group /* = nullptr*/) {
    std::shared_ptr<TCPServer> server(new TCPServer(acc_thread_group, handler, io_thread_group));
    return server;
}

TCPServer::TCPServer(std::shared_ptr<IoCtxThreadGroup> acc_thread_group,
                     std::shared_ptr<NetAcceptEventHandler> handler,
                     std::shared_ptr<IoCtxThreadGroup> io_thread_group /*= nullptr*/)
        : acc_thread_group_(acc_thread_group),
          io_thread_group_(io_thread_group),
          handler_(handler),
          check_timeout_timer_(new Timer(*(acc_thread_group->GetIoContext()))) {}

TCPServer::~TCPServer() {
    try {
        CUBE_LOG_INFO("~TCPServer");
    } catch (...) {}
}

bool TCPServer::Initialize(const std::string& host, uint32_t port, const ChannelOption& channel_option) {
    host_ = host;
    port_ = port;
    channel_option_ = channel_option;
    return true;
}

void TCPServer::Run() {
    auto acc_thread_group = acc_thread_group_.lock();
    if (!acc_thread_group) {
        CUBE_LOG_ERROR("failed to open acceptor, error: acc_thread_group invalid");
        return;
    }

    uint32_t acc_io_count = acc_thread_group->GetThreadCount();
    for (uint32_t index = 0; index < acc_io_count; ++index) {
        auto acc_service = acc_thread_group->GetIoContext();
        boost::system::error_code error;

        TcpEndpoint ep = host_.empty() ? TcpEndpoint(ip::tcp::v4(), port_)
                                       : TcpEndpoint(ip::address::from_string(host_), port_);
        auto acc = std::make_shared<ip::tcp::acceptor>(*acc_service);

        if (SetFdCloseOnExec(acc->native_handle()) == -1) {
            CUBE_LOG_ERROR("set close on exec error");
        }

        acc->open(ep.protocol(), error);
        if (error) {
            CUBE_LOG_ERROR("failed to open acceptor, error:%s", error.message().c_str());
            return;
        }
        // handle time_wait
        acc->set_option(ip::tcp::acceptor::reuse_address(true));

// reuse port, rebind TIME_WAIT socket
#ifdef SO_REUSEPORT
        int reuseport = 1;
        if (setsockopt(acc->native_handle(), SOL_SOCKET, SO_REUSEPORT, &reuseport, sizeof(reuseport)) == -1) {
            CUBE_LOG_ERROR("failed to setsockopt acceptor SO_REUSEPORT, error:%s", error.message().c_str());
            return;
        }
#endif

        // bind to end_point
        acc->bind(ep, error);
        if (error) {
            CUBE_LOG_ERROR("failed to bind endpoint acceptor, error:%s", error.message().c_str());
            return;
        }

        // listen
        uint32_t max_listen_conn = 4096;
        acc->listen(max_listen_conn, error);
        if (error) {
            CUBE_LOG_ERROR("failed to listen acceptor, error:%s", error.message().c_str());
            return;
        }
        acc_backoff_timer_vec_.emplace_back(new Timer(
            static_cast<boost::asio::io_context&>(acc->get_executor().context())));
        acc_vec_.push_back(acc);
    }
    CUBE_LOG_INFO("open %zu acceptor ok", acc_vec_.size());

    for (uint32_t index = 0; index < acc_vec_.size(); ++index) {
        // start async accept
        AsyncAccept(index);
    }

    CheckTimeout();
}

void TCPServer::CheckTimeout() {
    check_timeout_timer_->ExpiresAfter(
        chrono::milliseconds(std::min(K_TIMER_INTERVAL, channel_option_.connect_timeout_)));
    std::shared_ptr<TCPServer> self(shared_from_this());
    check_timeout_timer_->AsyncWait([self](const boost::system::error_code& error) {
        if (error) {
            try {
                CUBE_LOG_ERROR("timer error:%d, %s", error.value(), error.message().c_str());
            } catch (std::exception& e) {
                CUBE_LOG_ERROR("timer error:%d", error.value());
            }

            if (error.value() == boost::asio::error::operation_aborted) {
                self->check_timeout_timer_->GetIoContext().stop();
            }
            return;
        }

        {
            std::lock_guard<std::mutex> lock(self->pending_channels_mutex_);
            auto& channels = self->pending_channels_;
            auto it = channels.begin();
            while (it != channels.end()) {
                auto diff =
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - it->second)
                        .count();
                if (diff > self->channel_option_.connect_timeout_) {
                    CUBE_LOG_ERROR("connect timeout %p %lu", static_cast<void*>(it->first.get()), diff);
                    it->first->Disconnect();
                    it = channels.erase(it);
                } else {
                    ++it;
                }
            }
        }

        {
            std::lock_guard<std::mutex> lock(self->pending_sessions_mutex_);
            auto& sessions = self->pending_sessions_;
            auto s = sessions.begin();
            while (s != sessions.end()) {
                auto diff =
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - s->second)
                        .count();
                if (s->first->IsHandshaked()) {
                    s = sessions.erase(s);
                } else if (diff > self->channel_option_.connect_timeout_) {
                    CUBE_LOG_ERROR("session timeout sessionid:%s %lu",
                                   s->first->GetSessionId().value_.hex().substr(0, 8).c_str(),
                                   diff);
                    s->first->Destroy();
                    s = sessions.erase(s);
                } else {
                    ++s;
                }
            }
        }
        self->CheckTimeout();
    });
}

void TCPServer::ShutDown() {
    CUBE_LOG_INFO("TCPServer::ShutDown");
    if (handler_) {
        for (auto& acc : acc_vec_) {
            acc->close();
        }
    }
    check_timeout_timer_->Cancel();
    for (auto& acc_backoff_timer : acc_backoff_timer_vec_) {
        acc_backoff_timer->Cancel();
    }
}

std::shared_ptr<Channel> TCPServer::CreateChannel(const TcpEndpoint& endpoint, std::shared_ptr<IoContext> io_service) {
    std::shared_ptr<TcpSocket> socket(new TcpSocket(*io_service));
    std::shared_ptr<Channel> channel =
        Channel::CreateTCPChannel(Channel::Type::CLIENT, endpoint, socket, channel_option_);
    return channel;
}

std::shared_ptr<Channel> TCPServer::CreateChannel(const std::string& domain, std::shared_ptr<IoContext> io_service) {
    std::shared_ptr<TcpSocket> socket(new TcpSocket(*io_service));
    std::shared_ptr<Channel> channel = Channel::CreateTCPChannel(domain, socket, channel_option_);
    return channel;
}

void TCPServer::AsyncAccept(uint32_t index) {
    auto& acc = acc_vec_[index];

    auto io_grp = io_thread_group_.lock();
    boost::asio::io_context& io_ctx = io_grp ? *(io_grp->GetIoContext())
                                              : static_cast<boost::asio::io_context&>(acc->get_executor().context());
    std::shared_ptr<TcpSocket> socket(new TcpSocket(io_ctx));
    std::shared_ptr<TCPServer> self(shared_from_this());
    acc->async_accept(*socket, [socket, index, self](const boost::system::error_code& error) {
        self->HandleAccept(error, socket, index);
    });
}

void TCPServer::AddPendingChannel(const std::shared_ptr<Channel>& c) {
    std::lock_guard<std::mutex> lock(pending_channels_mutex_);
    pending_channels_[c] = std::chrono::steady_clock::now();
}

void TCPServer::RemovePendingChannel(const std::shared_ptr<Channel>& c) {
    std::lock_guard<std::mutex> lock(pending_channels_mutex_);
    pending_channels_.erase(c);
}

std::shared_ptr<NetAcceptEventHandler> TCPServer::GetEventHandler() {
    return handler_;
}

void TCPServer::HandleAccept(const system::error_code& error, std::shared_ptr<TcpSocket> socket, uint32_t index) {
    if (!error) {
        // normal path, accept ok
        system::error_code ec;
        TcpEndpoint endpoint = socket->remote_endpoint(ec);
        if (ec) {
            socket->close();
            CUBE_LOG_ERROR("get remote endpoint failed, error:%d", ec.value());
        } else {
            if (SetFdCloseOnExec(socket->native_handle()) == -1) {
                CUBE_LOG_ERROR("set close on exec error");
            }
            std::shared_ptr<Channel> channel =
                Channel::CreateTCPChannel(Channel::Type::SERVER, endpoint, socket, channel_option_);
            std::shared_ptr<TCPServer> self(shared_from_this());
            AddPendingChannel(channel);
            CUBE_LOG_INFO("accept a new connection channelid:%llu %s:%u",
                          channel->GetId(),
                          endpoint.address().to_string().c_str(),
                          endpoint.port());
            {
                auto label = std::make_pair("target", endpoint.address().to_string());
                CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_ACCEPT_NUM, label);
            }
            channel->Connect([self](const system::error_code& error, const std::shared_ptr<Channel>& chan) {
                self->HandleConnect(error,
                                    chan,
                                    self->channel_option_.isNoise_ ? NetworkType::kNOISETCP : NetworkType::kTCP);
            });
        }
        AsyncAccept(index);
    } else if (error == boost::asio::error::no_descriptors) {
        // EMFILE equivalent
        CUBE_LOG_ERROR("accept conn error:%d, too many open files, asyncwait sometime then accept", error.value());
        socket->close();
        HandleConnect(error,
                      std::shared_ptr<Channel>(),
                      channel_option_.isNoise_ ? NetworkType::kNOISETCP : NetworkType::kTCP);

        std::shared_ptr<TCPServer> self(shared_from_this());
        auto& acc_backoff_timer = acc_backoff_timer_vec_[index];
        // delayed retry
        acc_backoff_timer->ExpiresAfter(std::chrono::milliseconds(300));
        acc_backoff_timer->AsyncWait([self, index](const system::error_code& e) {
            if (!e) {
                self->AsyncAccept(index);
            }
        });
    } else if ((error == boost::asio::error::operation_aborted) || (error == boost::asio::error::bad_descriptor)) {
        CUBE_LOG_ERROR("accept conn error:%d, operation_aborted/bad_descriptor, stop accept", error.value());
        socket->close();
        HandleConnect(error,
                      std::shared_ptr<Channel>(),
                      channel_option_.isNoise_ ? NetworkType::kNOISETCP : NetworkType::kTCP);
        return;
    } else {
        // other errors
        CUBE_LOG_ERROR("accept conn error:%d, continue to accept", error.value());
        socket->close();
        HandleConnect(error,
                      std::shared_ptr<Channel>(),
                      channel_option_.isNoise_ ? NetworkType::kNOISETCP : NetworkType::kTCP);
        AsyncAccept(index);
    }
}

void TCPServer::HandleConnect(const system::error_code& error,
                              const std::shared_ptr<Channel>& channel,
                              NetworkType type) {
    RemovePendingChannel(channel);
    if (error) {
        try {
            CUBE_LOG_ERROR("connect error %d: %s", error.value(), error.message().c_str());
        } catch (std::exception& e) {
            CUBE_LOG_ERROR("connect error %d", error.value());
        }
        if (channel) {
            channel->Disconnect();
        }
    } else {
        std::shared_ptr<Session> session = handler_->OnConnect(channel, type);
        if (session.get()) {
            std::lock_guard<std::mutex> lock(pending_sessions_mutex_);
            pending_sessions_[session] = std::chrono::steady_clock::now();
        }
    }
}

}  // namespace cubenet
