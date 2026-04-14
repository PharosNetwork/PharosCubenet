// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_TCPCHANNEL_H_
#define CUBE_NET_NETWORK_TCPCHANNEL_H_

#include <memory>
#include <queue>
#include <string>
#include <atomic>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/network/channel.h"
#include "include/cubenet/network/packet.h"
#include "include/cubenet/utils/compressor.h"

namespace cubenet {

class NetEventHandler;
class Session;

class TCPChannel : public Channel {
public:
    enum class ConnectType : uint8_t { ENDPOINT, DOMAIN_NAME };

public:
    virtual ~TCPChannel();
    int Connect(Channel::ConnectHandler handler) override;
    void Disconnect() override;
    int Write(const std::shared_ptr<bytes>& msg, uint32_t cmdid = -1, uint32_t seq = -1, uint8_t compress_type = CompressType::UNKNOWN_TYPE) override;
    void AsyncWaitError(Channel::WaitHandler handler) override;
    void AsyncWaitRead(Channel::ReadHandler handler) override;
    void AsyncWaitRead(Channel::HttpReadHandler handler) override;
    bytes GetPeerCertSerialNumber() override;
    bytes GetPeerCertPubkey() override;
    virtual boost::asio::io_context& GetIOContext();
    bool RunninginExecutorThread() override;
    void Post(VoidFunctor func) override;

    const TcpEndpoint& GetRemoteAddr() const override { return remote_endpoint_; }
    const TcpEndpoint& GetLocalAddr() const override { return local_endpoint_; }

    void IncreaseCount() override;
    void DecreasesCount() override;

    const std::string& GetNodeId() override;
    void SetNodeId(const std::string& node_id) override;
    bool SetMemoryStat(const MemoryStatPtr& mem_stat) override;
    MemoryStatPtr GetMemoryStat() const override;
    uint64_t GetMsgWaitSendSize() override;

    void SetRemoteAddr(const TcpEndpoint& remote_endpoint) { remote_endpoint_ = remote_endpoint; }
    void SetLocalAddr(const TcpEndpoint& local_endpoint) { local_endpoint_ = local_endpoint; }

    bool IsCompressEnable();
    uint32_t GetCompressSizeLimit();
    CompressType GetCompressType();
    uint32_t GetMaxMessageSize() override;
    void AddMessageReceived(uint32_t s);
    void AddMessageWritten(uint32_t s);
    bool IsProxyEnable();
    std::string GetProxyIp();
    uint16_t GetProxyPort();
    std::shared_ptr<bytes> Compress(const std::shared_ptr<bytes>& msg, uint8_t compress_type);
    std::shared_ptr<bytes> UnCompress(const std::shared_ptr<bytes>& msg, uint8_t compress_type);

public:
    struct CurrentWriteCache {
        std::shared_ptr<bytes> cur_msg_;
        std::atomic<uint32_t> cur_offset_{0};
    };

protected:
    using ReadSomeHandler =
        std::function<void(const boost::system::error_code& error, size_t bytes_transferred)>;
    using WriteSomeHandler =
        std::function<void(const boost::system::error_code& error, size_t bytes_transferred)>;
    TCPChannel(Channel::Type type, const TcpEndpoint& remote_endpoint,
               const std::shared_ptr<TcpSocket>& socket, const ChannelOption& channel_option);
    // for client
    TCPChannel(const std::string& domain, const std::shared_ptr<TcpSocket>& socket,
               const ChannelOption& channel_option);

    virtual void ReadSome(const boost::asio::mutable_buffer& buf, TCPChannel::ReadSomeHandler h);
    virtual void WriteSome(const boost::asio::const_buffer& buf, TCPChannel::WriteSomeHandler h);
    void AsyncWrite(const std::shared_ptr<bytes>& msg, uint32_t offset);
    void AsyncWrite();
    void HandleWrite(const boost::system::error_code& error_code, size_t bytes_transferred);
    void HandleWrite(const boost::system::error_code& error_code, size_t bytes_transferred,
                     const std::shared_ptr<bytes>& msg);
    void AsyncRead(Channel::ReadHandler);
    void ResetCurMsg();


protected:
    TcpEndpoint remote_endpoint_;
    std::string domain_;
    ConnectType conn_type_ = ConnectType::ENDPOINT;

private:
    virtual void ConnectByProxy(Channel::ConnectHandler handler);
    bool DomainResolve();
    void HandleError(const boost::system::error_code& error, const Channel::ReadHandler& handler);
    size_t GetBytesToRead(size_t old_size);
    inline void LogWriteTime(size_t size);

    std::shared_ptr<TcpSocket> socket_;
    PacketHead head_;
    bytes read_buffer_;
    std::queue<std::shared_ptr<bytes>> write_buffer_;
    CurrentWriteCache cur_wcache_;
    Compressor compressor_;
    ChannelOption channel_option_;
    uint32_t msg_received_num_ = 0;
    uint32_t msg_sent_num_ = 0;
    uint64_t msg_received_size_ = 0;
    uint64_t msg_sent_size_ = 0;
    std::atomic<uint64_t> msg_wait_send_size_{0};
    std::chrono::steady_clock::time_point create_time_;
    std::chrono::steady_clock::time_point send_time_;
    TcpEndpoint local_endpoint_;
    std::atomic<uint64_t> task_count_{0};
    // remote node id
    std::string node_id_;
    MemoryStatPtr mem_stat_{nullptr};

    friend std::shared_ptr<Channel> Channel::CreateTCPChannel(
        Channel::Type type, const TcpEndpoint& endpoint, const std::shared_ptr<TcpSocket>& socket,
        const ChannelOption& channel_option);

    friend std::shared_ptr<Channel> Channel::CreateTCPChannel(
        const std::string& domain, const std::shared_ptr<TcpSocket>& socket,
        const ChannelOption& channel_option);
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_TCPCHANNEL_H_
