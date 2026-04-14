// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/channel.h"

#include "include/cubenet/common/id_allocator.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/net_event_handler.h"
#include "include/cubenet/network/session.h"
#include "include/cubenet/network/ssl_channel.h"
#include "include/cubenet/network/tcp_channel.h"

using namespace boost::asio;   // NOLINT

namespace cubenet {

Channel::Channel(Type type) : type_(type) { id_ = UniqueIdAllocator::get_mutable_instance().Id(); }

Channel::~Channel() {}

std::shared_ptr<Channel> Channel::CreateTCPChannel(Type type, const TcpEndpoint& endpoint,
                                                   const std::shared_ptr<TcpSocket>& socket,
                                                   const ChannelOption& channel_option) {
    std::shared_ptr<Channel> channel(new TCPChannel(type, endpoint, socket, channel_option));

    return channel;
}

std::shared_ptr<Channel> Channel::CreateTCPChannel(const std::string& domain,
                                                   const std::shared_ptr<TcpSocket>& socket,
                                                   const ChannelOption& channel_option) {
    std::shared_ptr<Channel> channel(new TCPChannel(domain, socket, channel_option));
    return channel;
}

std::shared_ptr<Channel> Channel::CreateSSLChannel(Type type, const TcpEndpoint& endpoint,
                                                   const std::shared_ptr<SslSocket>& socket,
                                                   const ChannelOption& channel_option) {
    std::shared_ptr<Channel> channel(new SSLChannel(type, endpoint, socket, channel_option));

    return channel;
}

std::shared_ptr<Channel> Channel::CreateSSLChannel(const std::string& domain,
                                                   const std::shared_ptr<SslSocket>& socket,
                                                   const ChannelOption& channel_option) {
    std::shared_ptr<Channel> channel(new SSLChannel(domain, socket, channel_option));
    return channel;
}

Channel::Type Channel::type() { return type_; }

Channel::Status Channel::GetStatus() { return status_.load(); }

void Channel::SetStatus(Channel::Status status) {
    status_.store(status);
    CUBE_LOG_INFO("Channel channelid:%llu SetStatus:%u", GetId(), uint32_t(status));
}

bool Channel::CompareAndSetStatus(Channel::Status status) {
    auto new_status = status_.exchange(status);
    CUBE_LOG_INFO("Channel channelid:%llu SetStatus:%u new_status:%u", GetId(), uint32_t(status), uint32_t(new_status));
    return new_status == status;
    // return true;
}

void Channel::SetStatus(const boost::system::error_code& error) {
    if (!error) {
        SetStatus(Channel::Status::CONNECTED);
    } else {
        SetStatus(Channel::Status::ERROR);
    }
}

void Channel::SetPriority(NetworkPriority priority) {
    std::unique_lock<std::mutex> lock(priority_mutex_);
    priority_ = priority;
}

NetworkPriority Channel::GetPriority() {
    std::unique_lock<std::mutex> lock(priority_mutex_);
    return priority_;
}

uint64_t Channel::GetId() const { return id_; }

void Channel::UpdateLastAliveTime() {
    last_alive_time_ = std::chrono::steady_clock::now();
}

std::chrono::steady_clock::time_point Channel::GetLastAliveTime() {
    return last_alive_time_;
}

}  // namespace cubenet
