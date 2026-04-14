// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/tcp_channel.h"

#include <boost/system/error_code.hpp>
#include "include/cubenet/metrics/metrics.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "pamir/cetina/cetina.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/socks5.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/common/id_allocator.h"

using namespace boost;         // NOLINT
using namespace boost::asio;   // NOLINT
namespace cubenet {
namespace {
const int32_t kLogWriteTimeMsgSize = 1024 * 5;
const int32_t kLogWriteTimeMsgSizeLarge = 1024 * 64;
const int32_t kWriteTimeWarnLimit = 200;
}  // namespace

TCPChannel::TCPChannel(Type type, const TcpEndpoint& remote_endpoint, const std::shared_ptr<TcpSocket>& socket,
                       const ChannelOption& channel_option)
    : Channel(type), remote_endpoint_(remote_endpoint), socket_(socket), channel_option_(channel_option) {
    conn_type_ = ConnectType::ENDPOINT;
    create_time_ = std::chrono::steady_clock::now();
    channel_create_counter_.fetch_add(1);
    CUBE_LOG_INFO("msg3001 construct channel_create_counter_=%llu channel_delete_counter_=%llu diff=%llu",
        channel_create_counter_.load(), channel_delete_counter_.load(),
        channel_create_counter_.load() - channel_delete_counter_.load());
    { // metrics
        CETINA_COUNTER_INC(K_CUBENET_CHANNEL_CREATE_NUM);
        CETINA_GAUGE_SET(K_CUBENET_CHANNEL_EXIST_NUM, channel_create_counter_.load() - channel_delete_counter_.load());
    }
}

TCPChannel::TCPChannel(const std::string& domain, const std::shared_ptr<TcpSocket>& socket,
                       const ChannelOption& channel_option)
    : Channel(Type::CLIENT), domain_(domain), socket_(socket), channel_option_(channel_option) {
    conn_type_ = ConnectType::DOMAIN_NAME; // not support currently
    create_time_ = std::chrono::steady_clock::now();
    channel_create_counter_.fetch_add(1);
    CUBE_LOG_INFO("msg3001 construct channel_create_counter_=%llu channel_delete_counter_=%llu diff=%llu",
        channel_create_counter_.load(), channel_delete_counter_.load(),
        channel_create_counter_.load() - channel_delete_counter_.load());
    { // metrics
        CETINA_COUNTER_INC(K_CUBENET_CHANNEL_CREATE_NUM);
        CETINA_GAUGE_SET(K_CUBENET_CHANNEL_EXIST_NUM, channel_create_counter_.load() - channel_delete_counter_.load());
    }

}

TCPChannel::~TCPChannel() {
    try {
        auto now = std::chrono::steady_clock::now();
        auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(now - create_time_).count();
        auto diff_write = std::chrono::duration_cast<std::chrono::milliseconds>(now - send_time_).count();
        CUBE_LOG_INFO("~channelid:%llu %p %u, %u, %llu, %llu, %d, %d", GetId(), fmt::ptr(this), msg_received_num_, msg_sent_num_,
                 (unsigned long long)msg_received_size_,   // NOLINT(runtime/int)
                 (unsigned long long)msg_sent_size_,       // NOLINT(runtime/int)
                 (int)diff, (int)diff_write);              // NOLINT(runtime/int)
        channel_delete_counter_.fetch_add(1);
        CUBE_LOG_INFO("msg3002 distruct channel_create_counter_=%llu channel_delete_counter_=%llu diff=%llu",
            channel_create_counter_.load(), channel_delete_counter_.load(),
            channel_create_counter_.load() - channel_delete_counter_.load());
        { // metrics
            CETINA_COUNTER_INC(K_CUBENET_CHANNEL_DELETE_NUM);
            CETINA_GAUGE_SET(K_CUBENET_CHANNEL_EXIST_NUM, channel_create_counter_.load() - channel_delete_counter_.load());
        }
    } catch (...) {
    }
}

int TCPChannel::Connect(Channel::ConnectHandler handler) {
    if (GetStatus() != Channel::Status::INIT) {
        CUBE_LOG_ERROR("connect invalid status %u", (uint32_t)GetStatus());
        return GetStatus() == Status::CONNECTED ? 0 : system::errc::io_error;
    }

    std::shared_ptr<Channel> self(shared_from_this());
    if (!GetIOContext().get_executor().running_in_this_thread()) {
        Post([self, this, handler]() {
            DecreasesCount();
            Connect(handler);
        });
        return 0;
    }
    if (type() == Channel::Type::CLIENT) {
        if (IsProxyEnable()) {
            ConnectByProxy(handler);
            return 0;
        }
        socket_->async_connect(remote_endpoint_, [handler, self, this](const system::error_code& error) {
            if (error) {
                CUBE_LOG_ERROR("connect error %d, channelid:%lu", error.value(), GetId());
                self->SetStatus(Channel::Status::ERROR);
                handler(error, self);
                return;
            }
            if (SetFdCloseOnExec(socket_->native_handle()) == -1) {
                CUBE_LOG_ERROR("set close on exec error");
            }
            ip::tcp::no_delay option(true);
            boost::system::error_code err_code;
            socket_->set_option(option, err_code);
            auto tcp_chan = std::dynamic_pointer_cast<TCPChannel>(self);
            auto local_endpoint = socket_->local_endpoint(err_code);
            if (err_code) {
                self->SetStatus(Channel::Status::ERROR);
                handler(err_code, self);
                return;
            }
            auto remote_endpoint = socket_->remote_endpoint(err_code);
            if (err_code) {
                self->SetStatus(Channel::Status::ERROR);
                handler(err_code, self);
                return;
            }
            tcp_chan->SetLocalAddr(local_endpoint);
            tcp_chan->SetRemoteAddr(remote_endpoint);
            self->SetStatus(err_code);
            handler(err_code, self);
        });
    } else {
        ip::tcp::no_delay option(true);
        boost::system::error_code err_code;
        socket_->set_option(option, err_code);
        if (err_code) {
            CUBE_LOG_WARN("set no_delay option failed: %s", remote_endpoint_.address().to_string().c_str());
        }
        auto local_endpoint = socket_->local_endpoint(err_code);
        if (err_code) {
            self->SetStatus(Channel::Status::ERROR);
            handler(err_code, self);
            return err_code.value();
        }
        auto remote_endpoint = socket_->remote_endpoint(err_code);
        if (err_code) {
            self->SetStatus(Channel::Status::ERROR);
            handler(err_code, self);
            return err_code.value();
        }

        SetLocalAddr(local_endpoint);
        SetRemoteAddr(remote_endpoint);
        SetStatus(err_code);
        handler(err_code, self);
    }

    return 0;
}

void TCPChannel::ConnectByProxy(Channel::ConnectHandler handler) {
    /*
    CUBE_LOG_DEBUG("connect by proxy, ip : %s, port : %d", GetProxyIp().c_str(), GetProxyPort());
    ip::tcp::endpoint ep(ip::address::from_string(GetProxyIp()), GetProxyPort());
    auto self(shared_from_this());
    socket_->async_connect(ep, [handler, self, this](const system::error_code& error) {
        if (error) {
            CUBE_LOG_ERROR("connect proxy server failed");
            handler(error, self);
            return;
        }
        std::shared_ptr<Socks5Handshake> hs(new Socks5Handshake());
        std::shared_ptr<bytes> hs_buf(new bytes);
        hs->ToBytes(*hs_buf);
        boost::asio::async_write(*socket_, boost::asio::buffer(*hs_buf), [handler, self, this, hs_buf](const system::error_code& error, size_t bytes_transfered) {
            if (error) {
                CUBE_LOG_ERROR("send socks5 handshake req failed, err %d, err msg %s", error.value(), error.message().c_str());
                handler(error, self);
                return;
            }
            CUBE_LOG_DEBUG("bytes transfer size %d, hs : %s", bytes_transfered, toHex(*hs_buf).c_str());
            std::shared_ptr<bytes> hs_resp(new bytes);
            hs_resp->resize(2);
            boost::asio::async_read(*socket_, boost::asio::buffer(*hs_resp), [handler, self, this, hs_resp](const system::error_code& error, size_t bytes_transfered) {
                if (error) {
                    CUBE_LOG_ERROR("recv socks5 handshake resp failed, err %d, err msg %s", error.value(), error.message().c_str());
                    handler(error, self);
                    return;
                }
                CUBE_LOG_DEBUG("bytes transfer size %d, hs resp %s", bytes_transfered, toHex(*hs_resp).c_str());
                std::shared_ptr<Socks5Request> request(new Socks5Request(endpoint_));
                CUBE_LOG_DEBUG("send socks request, ip %s, port %d", endpoint_.address().to_string().c_str(), endpoint_.port());
                std::shared_ptr<bytes> req_buf(new bytes);
                request->ToBytes(*req_buf);
                boost::asio::async_write(*socket_, boost::asio::buffer(*req_buf), [handler, self, this, req_buf](const system::error_code& error, size_t bytes_transfered) {
                    if (error) {
                        CUBE_LOG_ERROR("send socks5 request failed, err %d, err msg %s", error.value(), error.message().c_str());
                        handler(error, self);
                        return;
                    }
                    CUBE_LOG_DEBUG("bytes transfer size %d, request : %s", bytes_transfered, toHex(*req_buf).c_str());
                    std::shared_ptr<bytes> resp_buf(new bytes);
                    resp_buf->resize(1024);
                    boost::asio::async_read(*socket_, boost::asio::buffer(*resp_buf), boost::asio::transfer_at_least(10), [handler, self, this, resp_buf](const system::error_code& error, size_t bytes_transfered) {
                        if (error) {
                            CUBE_LOG_ERROR("recv socks response failed, err %d, err msg %s", error.value(), error.message().c_str());
                            handler(error, self);
                            return;
                        }
                        CUBE_LOG_DEBUG("bytes transfer size %d, bytes %s", bytes_transfered, toHex(*resp_buf).c_str());
                        resp_buf->resize(bytes_transfered);
                        std::shared_ptr<Socks5Response> resp(new Socks5Response());
                        if (!resp->FromBytes(*resp_buf)) {
                            CUBE_LOG_WARN("parse socks5 response failed");
                            handler(system::error_code(system::errc::io_error, system::system_category()), self);
                            return;
                        } else if (resp->GetReply() != 0x00) {
                            CUBE_LOG_WARN("socks5 connect failed");
                            handler(system::error_code(system::errc::not_connected, system::system_category()), self);
                            return;
                        }
                        boost::system::error_code err_code;
                        self->SetStatus(err_code);
                        handler(err_code, self);
                    });
                });
            });
        });
    });
    */
}

void TCPChannel::Disconnect() {
    if (!GetIOContext().get_executor().running_in_this_thread()) {
        std::shared_ptr<Channel> self(shared_from_this());
        return Post([self, this]() {
            DecreasesCount();
            Disconnect();
        });
    }
    CUBE_LOG_INFO(
        "msg30070 Channel Disconnect channelid:%llu of nid:%s remote_endpoint:%s, socket_=%p status=%u",
        GetId(), HexEncode(node_id_).c_str(), remote_endpoint_.address().to_string().c_str(), (void*)socket_.get(), (uint32_t)GetStatus());
    if (CompareAndSetStatus(Channel::Status::DISCONNECTED) || !socket_) {
        CUBE_LOG_ERROR(
            "msg3007 Channel Disconnect channelid:%llu of nid:%s remote_endpoint:%s, tcp socket close error, socket_=%p status=%u",
            GetId(), HexEncode(node_id_).c_str(), remote_endpoint_.address().to_string().c_str(), (void*)socket_.get(), (uint32_t)GetStatus());
        return;
    }

    try {
        socket_->close();
        CUBE_LOG_INFO(
            "Channel Disconnect channelid:%llu of nid:%s remote_endpoint:%s, tcp socket close ok, socket_=%p",
            GetId(), HexEncode(node_id_).c_str(), remote_endpoint_.address().to_string().c_str(), (void*)socket_.get());
    // } catch (const system::system_error& error) {
    } catch (std::exception& error) {
        // CUBE_LOG_WARN("msg3008 tcp socket close error socket_=%p, %d: %s", socket_.get(), error.code().value(), error.what());
        CUBE_LOG_WARN("msg3008 tcp socket close error socket_=%p: %s", (void*)socket_.get(),  error.what());
    }
    { // metrics
        CETINA_COUNTER_INC(K_CUBENET_CHANNEL_DISCONNECT_NUM);
    }
}

void TCPChannel::ResetCurMsg() {
    if (msg_sent_num_ % 2 != 0) {
        return;
    }

    PacketHead cache_head;
    PacketHead::FromBytes(*cur_wcache_.cur_msg_, &cache_head);
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t now_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    auto end_timestamp = static_cast<uint32_t>(now_timestamp & 0xFFFFFFFF);
    cache_head.send_packet_queue_end_time_ = end_timestamp;
    std::shared_ptr<bytes> write_buffer(new bytes);
    PacketHead::ToBytes(write_buffer.get(), cache_head);
    cur_wcache_.cur_msg_ = write_buffer;

    auto label = std::make_pair("msg_type", std::to_string(cache_head.cmdid_));
    // CUBE_LOG_DEBUG("send_packet_queue_end_time: msg_type %u, start time %u, end time %u, own %u",cache_head.cmdid_, cache_head.func_queue_end_time_, end_timestamp, end_timestamp-cache_head.func_queue_end_time_);
    CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_SEND_PACKET_QUEUE_OWN, end_timestamp-cache_head.func_queue_end_time_, label);

}

int TCPChannel::Write(const std::shared_ptr<bytes>& msg, uint32_t cmdid/* = -1*/, uint32_t seq/* = -1*/, uint8_t compress_type/* = CompressType::UNKNOWN_TYPE*/) {
    if (msg->size() == 0) {
        CUBE_LOG_ERROR("write message size:0 failed of channelid:%llu", GetId());
        return CubeErrorCode::kBadMessageEmpty;
    } else if (msg->size() > GetMaxMessageSize()) {
        CUBE_LOG_ERROR("write message size:%lu failed of channelid:%llu, too large", msg->size(), GetId());
        return CubeErrorCode::kBadMessageTooLarge;
    }

    if (GetStatus() != Channel::Status::CONNECTED) {
        CUBE_LOG_ERROR("write message size:%lu failed of channelid:%llu, invalid status:%u, will disconnect", msg->size(), GetId(), (uint32_t)GetStatus());
        Disconnect();
        return CubeErrorCode::kSessionNotOk;
    }
    CUBE_LOG_DEBUG("write msg:%u, task_count:%llu", msg->size(), task_count_.load());

    // async write
    PacketHead head;
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t now_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    auto now_timestamp_32 = static_cast<uint32_t>(now_timestamp & 0xFFFFFFFF);
    std::shared_ptr<bytes> out = msg;
    head.compressed_ = compress_type;

    { // metrics

        auto label = std::make_pair("msg_type", std::to_string(cmdid));
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_OUTBOUND_PKG_NUM, label);
        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_OUTBOUND_PKG_SIZE, msg->size() + sizeof(PacketHead), label);
    }

    head.total_len_ = PACKET_HEAD_SIZE + out->size();
    if (cmdid != (uint32_t)-1) {
       head.cmdid_ = cmdid;
    }

    if (seq != (uint32_t)-1) {
        head.seq_ = seq;
    }

    // CUBE_LOG_DEBUG("channel write msg, msg_type:%u msg_id:%u size:%u size_compressed:%u", head.cmdid_,
    //               head.seq_, msg->size(), out->size());

    std::shared_ptr<Channel> self(shared_from_this());

    auto async_write_proc = [out, self, now_timestamp_32, head, this]() {
        UpdateLastAliveTime();

        auto reset_head = head;
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        uint64_t now_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        auto end_timestamp = static_cast<uint32_t>(now_timestamp & 0xFFFFFFFF);
        reset_head.func_queue_end_time_ = end_timestamp;

        std::shared_ptr<bytes> head_bytes(new bytes);
        PacketHead::ToBytes(head_bytes.get(), reset_head);

        {
            auto label = std::make_pair("msg_type", std::to_string(head.cmdid_));
            // CUBE_LOG_DEBUG("func_queue_end_time: msg_type %u, start time %u, end time %u, own %u",head.cmdid_, now_timestamp_32, end_timestamp, end_timestamp-now_timestamp_32);
            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_FUNC_QUEUE_OWN, end_timestamp-now_timestamp_32, label);
        }
        bool is_not_writing = write_buffer_.empty();
        write_buffer_.push(head_bytes);
        write_buffer_.push(out);
        msg_wait_send_size_ += (head_bytes->size() + out->size());
        if (!node_id_.empty() && mem_stat_) {
            mem_stat_->IncWriteMemory(node_id_, head_bytes->size() + out->size());
        }
        if (is_not_writing) {
            // front is head_bytes
            cur_wcache_.cur_msg_ = write_buffer_.front();
            cur_wcache_.cur_offset_.store(0);
            ResetCurMsg();

            // AsyncWrite(head_bytes, 0);
            AsyncWrite();
        }
    };
    if (!RunninginExecutorThread()) {
        Post([self, this, async_write_proc]() {
            DecreasesCount();
            async_write_proc();
        });
    } else {
        async_write_proc();
    }
    return CubeErrorCode::kSuccess;
}

std::shared_ptr<bytes> TCPChannel::Compress(const std::shared_ptr<bytes>& msg, uint8_t compress_type) {
    uint32_t msg_size = msg->size();
    CUBE_LOG_DEBUG("compress: msg_size:%u isenable:%u getmax:%u compress_type:%u", msg_size, IsCompressEnable(), GetCompressSizeLimit(), (uint32_t)compress_type);

    if ((compress_type != CompressType::UNKNOWN_TYPE) && IsCompressEnable() && msg_size >= GetCompressSizeLimit()) {
        std::shared_ptr<bytes> out(new bytes());
        if (compress_type == CompressType::SNAPPY) {
            if (compressor_.SnappyCompress(reinterpret_cast<const char*>(msg->data()), msg_size, out.get()) && (out->size() < msg_size)) {
                // snappy uncompress do not need original_size
                // UInt32ToBytes(out.get(), msg_size);

                auto compression_ratio = static_cast<double>(msg->size()) / out->size();
                CUBE_LOG_DEBUG("snappy compress in:%u out:%u compression_ratio:%.2f", msg->size(), out->size(), compression_ratio);
                return out;
            } else {
                // attention: use debug log
                CUBE_LOG_DEBUG("snappy compress failed, in:%u out:%u", msg->size(), out->size());
            }
        } else {
            // default is zlib
            if (compressor_.Compress(*msg, out.get()) && (out->size() < msg_size)) {
                auto compression_ratio = static_cast<double>(msg->size()) / out->size();
                CUBE_LOG_DEBUG("zlib compress in:%u out:%u compression_ratio:%.2f", msg->size(), out->size(), compression_ratio);
                UInt32ToBytes(out.get(), msg_size);
                return out;
            } else {
                // attention: use debug log
                CUBE_LOG_DEBUG("zlib compress failed, in:%u out:%u", msg->size(), out->size());
            }
        }
    }

    return  nullptr;
}


std::shared_ptr<bytes> TCPChannel::UnCompress(const std::shared_ptr<bytes>& msg, uint8_t compress_type) {
    if (compress_type == CompressType::UNKNOWN_TYPE) {
        // not enable compress, or compress_type invalid
        return nullptr;
    }

    std::shared_ptr<bytes> out(new bytes());
    if (compress_type == CompressType::SNAPPY) {
        if (compressor_.SnappyUnCompress(reinterpret_cast<const char*>(msg->data()), msg->size(), out.get(), GetMaxMessageSize())) {
            auto uncompression_ratio = static_cast<double>(out->size()) / msg->size();
            CUBE_LOG_DEBUG("snappy uncompress in:%u out:%u uncompression_ratio:%.2f", msg->size(), out->size(), uncompression_ratio);
            return out;
        } else {
            // attention: use debug log
            CUBE_LOG_DEBUG("snappy uncompress failed, in:%u out:%u", msg->size(), out->size());
            return nullptr;
        }
    } else {
        uint32_t origin_size = BytesToUInt32(msg->data() + msg->size() - sizeof(uint32_t));
        if (compressor_.UnCompress(*msg, out.get(), origin_size, GetMaxMessageSize())) {
            auto uncompression_ratio = static_cast<double>(out->size()) / msg->size();
            CUBE_LOG_DEBUG("zlib uncompress in:%u out:%u uncompression_ratio:%.2f", msg->size(), out->size(), uncompression_ratio);
            return out;
        } else {
            // attention: use debug log
            CUBE_LOG_DEBUG("zlib uncompress failed, in:%u out:%u", msg->size(), out->size());
            return nullptr;
        }

    }

    return nullptr;
}

bool TCPChannel::IsCompressEnable() {
    return channel_option_.enable_compress_;
}

uint32_t TCPChannel::GetCompressSizeLimit() {
    return channel_option_.compress_size_limit_;
}

CompressType TCPChannel::GetCompressType() {
    return channel_option_.compress_type_;
}

uint32_t TCPChannel::GetMaxMessageSize() {
    return channel_option_.max_message_size_;
}

void TCPChannel::AsyncWaitRead(Channel::ReadHandler handler) {
    if (GetStatus() != Channel::Status::CONNECTED) {
        CUBE_LOG_ERROR("wait read invalid status");
        Packet packet({kProtocolVersion, 0, 0, std::make_shared<bytes>()});
        handler(system::error_code(
                    GetStatus() == Channel::Status::ERROR ? system::errc::io_error : system::errc::not_connected,
                    system::system_category()),
                packet);
        return;
    }

    if (!RunninginExecutorThread()) {
        std::shared_ptr<Channel> self(shared_from_this());
        return Post([self, this, handler]() {
            DecreasesCount();
            AsyncRead(handler);
        });
    }
    AsyncRead(handler);
}

void TCPChannel::AsyncWaitRead(Channel::HttpReadHandler handler) {
    // do nothing
}

void TCPChannel::AsyncWaitError(Channel::WaitHandler handler) {
    if (GetStatus() != Channel::Status::CONNECTED) {
        CUBE_LOG_ERROR("wait error invalid status channelid:%llu", GetId());
        handler(system::error_code(
            GetStatus() == Channel::Status::ERROR ? system::errc::io_error : system::errc::not_connected,
            system::system_category()));
        return;
    }

    if (!GetIOContext().get_executor().running_in_this_thread()) {
        std::shared_ptr<Channel> self(shared_from_this());
        return GetIOContext().post([self, this, handler]() {
            socket_->async_wait(ip::tcp::socket::wait_error, handler);
        });
    }
    socket_->async_wait(ip::tcp::socket::wait_error, handler);
}

boost::asio::io_context& TCPChannel::GetIOContext() {
    return static_cast<boost::asio::io_context&>(socket_->get_executor().context());
}

// only for read and write
bool TCPChannel::RunninginExecutorThread() {
    return GetIOContext().get_executor().running_in_this_thread();
}

// only for read and write
void TCPChannel::Post(VoidFunctor func) {
    GetIOContext().post(func);
    IncreaseCount();
}

void TCPChannel::ReadSome(const mutable_buffer& buf, TCPChannel::ReadSomeHandler h) {
    if (GetStatus() == Channel::Status::DISCONNECTED) {
        return;
    }
    socket_->async_read_some(buf, h);
}

void TCPChannel::WriteSome(const boost::asio::const_buffer& buf, TCPChannel::WriteSomeHandler h) {
    if (GetStatus() == Channel::Status::DISCONNECTED) {
        return;
    }
    socket_->async_write_some(buf, h);
}

void TCPChannel::AsyncWrite(const std::shared_ptr<bytes>& msg, uint32_t offset) {
    auto self(shared_from_this());
    WriteSome(
        const_buffer(msg->data() + offset, msg->size() - offset),
        [msg, offset, self, this](const system::error_code& error_code, size_t bytes_transferred) {
            HandleWrite(error_code, offset + bytes_transferred, msg);
        });
}

void TCPChannel::AsyncWrite() {
    const auto& msg = cur_wcache_.cur_msg_;
    auto& offset = cur_wcache_.cur_offset_;
    auto self(shared_from_this());
    WriteSome(
        const_buffer(msg->data() + offset, msg->size() - offset),
        [self, this](const system::error_code& error_code, size_t bytes_transferred) {
            HandleWrite(error_code, bytes_transferred);
        });
}

inline void TCPChannel::LogWriteTime(size_t size) {
    if (size >= kLogWriteTimeMsgSize) {
        auto now = std::chrono::steady_clock::now();
        auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(now - send_time_).count();
        if (diff > kWriteTimeWarnLimit) {
            CUBE_LOG_WARN("write message too large:%lu, write time %d ms, channelid:%llu", size, (int)diff, GetId());   // NOLINT(runtime/int)
        }
    }
}

void TCPChannel::HandleWrite(const system::error_code& error_code, size_t bytes_transferred) {
    if (error_code) {
         { // metrics
            auto label = std::make_pair("read_or_write", "write");
            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_TCP_READ_WRITE_ERROR_NUM, label);
        }
        CUBE_LOG_ERROR("write error %d, will disconnect channelid:%llu", error_code.value(), GetId());
        SetStatus(Channel::Status::ERROR);
        Disconnect();
        return;
    }

    // update current write cache offset
    cur_wcache_.cur_offset_ += bytes_transferred;
    const auto& msg = cur_wcache_.cur_msg_;
    if (cur_wcache_.cur_offset_ < msg->size()) {
        AsyncWrite();
        return;
    }

    // this msg complete
    LogWriteTime(msg->size());
    AddMessageWritten(msg->size());
    msg_wait_send_size_ -= msg->size();
    if (!node_id_.empty() && mem_stat_) {
        mem_stat_->DecWriteMemory(node_id_, msg->size());
    }
    auto channel_id = GetId();
    if (msg_wait_send_size_.load() > 10 * 1024 * 1024) { // 10MB
        CUBE_LOG_WARN("tcp channel[%llu] msg_wait_send_size:%lu too large channelid:%llu", channel_id, msg_wait_send_size_.load(), GetId());
    }

    {
        auto priority = GetPriority();
        std::map<std::string, std::string> own_labels;
        own_labels.insert({"priority", std::to_string(static_cast<uint32_t>(priority))});
        auto remote_endpoint = GetRemoteAddr().address().to_string();
        own_labels.insert({"remote_endpoint", remote_endpoint});
        CUBE_LOG_DEBUG("tcp channel current msg_wait_send_size:%lu, priority %u, remote_endpoint: %s", msg_wait_send_size_.load(), static_cast<uint32_t>(priority), remote_endpoint.c_str());

        CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_CURRENT_PACKET_QUEUE_SIZE, msg_wait_send_size_.load(), own_labels);
    }

    write_buffer_.pop();  // pop this msg first
    if (!write_buffer_.empty()) {
        // update current write cache, return l&
        cur_wcache_.cur_msg_ = write_buffer_.front();
        cur_wcache_.cur_offset_.store(0);
        ResetCurMsg();

        const auto& buf = cur_wcache_.cur_msg_;
        if (buf->size() > kLogWriteTimeMsgSize) {
            send_time_ = std::chrono::steady_clock::now();
        }
        AsyncWrite();
    }
}

void TCPChannel::HandleWrite(const system::error_code& error_code, size_t bytes_transferred,
                             const std::shared_ptr<bytes>& msg) {
    if (error_code) {
        CUBE_LOG_ERROR("write error %d, will disconnect channelid:%llu", error_code.value(), GetId());
        SetStatus(Channel::Status::ERROR);
        Disconnect();
        return;
    }
    if (bytes_transferred < msg->size()) {
        AsyncWrite(msg, bytes_transferred);
        return;
    }
    // this msg complete
    LogWriteTime(msg->size());
    AddMessageWritten(msg->size());
    msg_wait_send_size_ -= msg->size();
    if (!node_id_.empty() && mem_stat_) {
        mem_stat_->DecWriteMemory(node_id_, msg->size());
    }
    auto channel_id = GetId();
    if (msg_wait_send_size_.load() > 10 * 1024 * 1024) { // 10MB
        CUBE_LOG_WARN("tcp channel[%llu] msg_wait_send_size:%lu too large channelid:%llu", channel_id , msg_wait_send_size_.load(), GetId());
    }
    // CUBE_LOG_DEBUG("tcp channel msg_wait_send_size:%lu", msg_wait_send_size_.load());
    {

        auto priority = GetPriority();
        std::map<std::string, std::string> own_labels;
        own_labels.insert({"priority", std::to_string(static_cast<uint32_t>(priority))});
        auto remote_endpoint = GetRemoteAddr().address().to_string();
        own_labels.insert({"remote_endpoint", remote_endpoint});
        CUBE_LOG_DEBUG("tcp channel current msg_wait_send_size:%lu, priority %u, remote_endpoint: %s", msg_wait_send_size_.load(), static_cast<uint32_t>(priority), remote_endpoint.c_str());

        CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_CURRENT_PACKET_QUEUE_SIZE, msg_wait_send_size_.load(), own_labels);
    }

    write_buffer_.pop();  // pop this msg first
    if (!write_buffer_.empty()) {
        std::shared_ptr<bytes> buf = write_buffer_.front();
        ResetCurMsg();
        if (buf->size() > kLogWriteTimeMsgSize) {
            send_time_ = std::chrono::steady_clock::now();
        }
        AsyncWrite(buf, 0);
    }
}

void TCPChannel::AsyncRead(Channel::ReadHandler handler) {
    auto self(shared_from_this());
    size_t old_size = read_buffer_.size();
    size_t bytes_to_read = GetBytesToRead(old_size);


    size_t max_body_size = GetMaxMessageSize();
    if (bytes_to_read > max_body_size) {
        CUBE_LOG_ERROR("message too large, total_len=%u exceeds max_message_size=%u, channelid:%llu",
                      head_.total_len_, GetMaxMessageSize(), GetId());
        HandleError(system::error_code(system::errc::message_size, system::system_category()), handler);
        return;
    }


    read_buffer_.resize(old_size + bytes_to_read);
    ReadSome(buffer(read_buffer_.data() + old_size, bytes_to_read),
             [self, this, old_size, bytes_to_read, handler](const system::error_code& error,
                                                            size_t bytes_transferred) -> void {
                UpdateLastAliveTime();

                if (error) {  // socket closed or canceled; or other
                    { // metrics
                        auto label = std::make_pair("read_or_write", "read");
                        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_TCP_READ_WRITE_ERROR_NUM, label);
                    }
                    try {
                        CUBE_LOG_ERROR("AsyncRead error: %d, %s", error.value(), error.message().c_str());
                    } catch (std::exception& e) {
                        CUBE_LOG_ERROR("AsyncRead error: %d", error.value());
                    }
                    SetStatus(Channel::Status::ERROR);
                    HandleError(error, handler);
                    return;
                }
                if (bytes_to_read == bytes_transferred) {
                    if (head_.total_len_ != 0) {
                        // head read already
                        Packet packet({head_.version_, head_.cmdid_, head_.seq_, std::make_shared<bytes>()});
                        packet.compress_type_ = head_.compressed_;
                        packet.body_->swap(read_buffer_);

                        read_buffer_.clear();
                        head_.total_len_ = 0;

                        {  // monitor
                            std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
                            auto duration = now.time_since_epoch();
                            uint64_t now_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
                            auto end_timestamp = static_cast<uint32_t>(now_timestamp & 0xFFFFFFFF);

                            auto label = std::make_pair("msg_type", std::to_string(head_.cmdid_));
                            auto t23 = (end_timestamp  > head_.send_packet_queue_end_time_) ? (end_timestamp-head_.send_packet_queue_end_time_) : (head_.send_packet_queue_end_time_ - end_timestamp);
                            // CUBE_LOG_DEBUG("cubenet asio handle own: msg_type %u, start time %u, end time %u, own %u",head_.cmdid_, head_.send_packet_queue_end_time_, end_timestamp, t23);
                            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_ASIO_HANDLE_OWN, t23, label);
                            // CUBE_LOG_DEBUG("func_queue_end_time_: %u, send_packet_queue_end_time_: %u", head_.func_queue_end_time_, head_.send_packet_queue_end_time_);
                            packet.func_queue_end_time_ = head_.func_queue_end_time_;
                            packet.send_packet_queue_end_time_ = head_.send_packet_queue_end_time_;
                            packet.asio_handle_end_time_ = end_timestamp;

                            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_INBOUND_PKG_NUM, label);
                            CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_INBOUND_PKG_SIZE, (packet.body_->size() + sizeof(PacketHead)), label);
                       }


                        AddMessageReceived(packet.body_->size());
                        handler(error, packet);
                    } else {
                        PacketHead::FromBytes(read_buffer_, &head_);
                        // CUBE_LOG_DEBUG("func_queue_end_time_: %u, send_packet_queue_end_time_: %u", head_.func_queue_end_time_, head_.send_packet_queue_end_time_);
                        read_buffer_.resize(0);
                        if (!head_.Verify() || head_.total_len_ > GetMaxMessageSize() + PACKET_HEAD_SIZE) {
                            CUBE_LOG_ERROR("invalid head %u %u %u %u %u", head_.total_len_, head_.version_,
                                      head_.compressed_, head_.magic1_, head_.magic2_);
                            head_.total_len_ = 0;
                            HandleError(system::error_code(system::errc::invalid_argument, system::system_category()),
                                        handler);
                            { // metrics
                                auto label = std::make_pair("read_or_write", "read");
                                CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_TCP_READ_WRITE_ERROR_NUM, label);
                            }
                        } else {
                            // head valid, continue read body
                            AddMessageReceived(PACKET_HEAD_SIZE);
                            AsyncRead(handler);
                        }
                    }
                } else {
                    read_buffer_.resize(old_size + bytes_transferred);
                    // continue read
                    AsyncRead(handler);
                }
             });
}

void TCPChannel::HandleError(const boost::system::error_code& error, const Channel::ReadHandler& handler) {
    CUBE_LOG_DEBUG("tcp channel HandleError: status: %u, channelid:%llu", (uint32_t)GetStatus(), GetId());
    Packet packet({kProtocolVersion, 0, 0, std::make_shared<bytes>()});
    handler(error, packet);
}

size_t TCPChannel::GetBytesToRead(size_t old_size) {
    return head_.total_len_ == 0 ? PACKET_HEAD_SIZE - old_size : head_.total_len_ - old_size - PACKET_HEAD_SIZE;
}

void TCPChannel::AddMessageReceived(uint32_t s) {
    ++msg_received_num_;
    msg_received_size_ += s;
}

void TCPChannel::AddMessageWritten(uint32_t s) {
    ++msg_sent_num_;
    msg_sent_size_ += s;
}

bool TCPChannel::IsProxyEnable() {
    if (type() != Type::CLIENT) return false;
    return channel_option_.enable_proxy_;
}

std::string TCPChannel::GetProxyIp() {
    if (type() != Type::CLIENT) return "";
    return channel_option_.proxy_ip_;
}

uint16_t TCPChannel::GetProxyPort() {
    if (type() != Type::CLIENT) return 0;
    return channel_option_.proxy_port_;
}

bytes TCPChannel::GetPeerCertSerialNumber() {
    return bytes();
}

bytes TCPChannel::GetPeerCertPubkey() {
    return bytes();
}

void TCPChannel::IncreaseCount() {
    ++task_count_;
    // std::ostringstream oss;
    // std::thread::id this_id = std::this_thread::get_id();
    // oss << this_id;
    // std::string thread_id_str = oss.str();
    auto label = std::make_pair("thread_id", std::string("handler_") + getCurrentThreadId());
    if (task_count_.load() > INT64_MAX) {
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_HADLER_THREAD_TASKS_NUM, 0, label);
    } else {
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_HADLER_THREAD_TASKS_NUM, task_count_, label);
    }

}

void TCPChannel::DecreasesCount() {
    --task_count_;
    // std::ostringstream oss;
    // std::thread::id this_id = std::this_thread::get_id();
    // oss << this_id;
    // std::string thread_id_str = oss.str();
    auto label = std::make_pair("thread_id", std::string("handler_") + getCurrentThreadId());
    if (task_count_.load() > INT64_MAX) {
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_HADLER_THREAD_TASKS_NUM, 0, label);
    } else {
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_HADLER_THREAD_TASKS_NUM, task_count_, label);
    }


    // ch1 ch2   handler_worker1
    // ch3 ch4 handler_worker2
}

const std::string& TCPChannel::GetNodeId() {
    return node_id_;
}

void TCPChannel::SetNodeId(const std::string& node_id) {
    node_id_ = node_id;
}

bool TCPChannel::SetMemoryStat(const MemoryStatPtr& mem_stat) {
    if (mem_stat_) {
        CUBE_LOG_WARN("TCPChannel set mem_stat failed, already setted");
        return false;
    }

    mem_stat_ = mem_stat;
    return true;
}

MemoryStatPtr TCPChannel::GetMemoryStat() const {
    return mem_stat_;
}

uint64_t TCPChannel::GetMsgWaitSendSize() {
    return msg_wait_send_size_.load();
}

}  // namespace cubenet
