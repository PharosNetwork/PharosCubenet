// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_CHANNEL_H_
#define CUBE_NET_NETWORK_CHANNEL_H_

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/system/error_code.hpp>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/memory_stat.h"
#include "include/cubenet/utils/compressor.h"

namespace cubenet {

struct ChannelOption {
    bool enable_compress_ = true;
    CompressType compress_type_ = CompressType::SNAPPY;
    uint32_t compress_size_limit_ = 1024u;
    uint32_t max_message_size_ = 1024u * 1024u * 640;
    uint32_t connect_timeout_ = 5000; // ms
    // proxy for client, default disable
    bool enable_proxy_ = false;
    std::string proxy_ip_ = "";
    uint16_t proxy_port_ = 0;

    // only for noise
    bool isNoise_ = false;
    std::string noise_cipher_suite_{DEFAULT_NOISE_CIPHER_SUITE_DH + "_" +DEFAULT_NOISE_CIPHER_SUITE_AEAD+ "_" + DEFAULT_NOISE_CIPHER_SUITE_HASH};
};

struct SSLOption {
    std::string ca_cert_file_;
    std::string cert_file_;
    std::string key_file_;
    std::string key_passwd_;
};

struct CertVerifyOption {
    bool enable_cert_filter_{false};
    std::string cert_filter_type_;  // 0. cn_prefix, 1. subject_regex
    std::string cert_cn_prefix_;
    std::string crl_file_;
    std::string cert_ou_regex_;
    std::string cert_cn_regex_;
    std::vector<std::string> serial_number_list_;
    // if disable_tls_cert set true, support
    // X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN
    // X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT
    // X509_V_ERR_CERT_SIGNATURE_FAILURE
    bool disable_tls_cert_{false};
};

using TcpSocket = boost::asio::ip::tcp::socket;
using TcpEndpoint = boost::asio::ip::tcp::endpoint;
using SslSocket = boost::asio::ssl::stream<TcpSocket>;

class NetEventHandler;
class Session;
struct Packet;
class EventLoop;

class Channel : public std::enable_shared_from_this<Channel> {
public:
    enum class Type : uint8_t { CLIENT, SERVER };
    enum class Status : uint8_t { INIT, CONNECTED, DISCONNECTED, ERROR };
    using VoidFunctor = std::function<void()>;

    using ConnectHandler = std::function<void(const boost::system::error_code& error,
                                              const std::shared_ptr<Channel>&)>;
    using ReadHandler =
        std::function<void(const boost::system::error_code& error, const Packet& packet)>;
    using HttpReadHandler =
        std::function<void(const boost::system::error_code& error, std::string& body)>;
    using WaitHandler = std::function<void(const boost::system::error_code& error)>;

    virtual ~Channel();
    static std::shared_ptr<Channel> CreateTCPChannel(Type type, const TcpEndpoint& endpoint,
                                                     const std::shared_ptr<TcpSocket>& socket,
                                                     const ChannelOption& channel_option);
    // for client
    static std::shared_ptr<Channel> CreateTCPChannel(const std::string& domain,
                                                     const std::shared_ptr<TcpSocket>& socket,
                                                     const ChannelOption& channel_option);
    static std::shared_ptr<Channel> CreateSSLChannel(Type type, const TcpEndpoint& endpoint,
                                                     const std::shared_ptr<SslSocket>& socket,
                                                     const ChannelOption& channel_option);
    // for client
    static std::shared_ptr<Channel> CreateSSLChannel(const std::string& domain,
                                                     const std::shared_ptr<SslSocket>& socket,
                                                     const ChannelOption& channel_option);

    virtual int Connect(ConnectHandler handler) = 0;
    virtual void Disconnect() = 0;
    virtual int Write(const std::shared_ptr<bytes>& msg, uint32_t cmdid = -1, uint32_t seq = -1, uint8_t compress_type = CompressType::UNKNOWN_TYPE) = 0;
    virtual void AsyncWaitError(WaitHandler handler) = 0;
    virtual void AsyncWaitRead(ReadHandler handler) = 0;
    virtual void AsyncWaitRead(HttpReadHandler handler) = 0;
    virtual bytes GetPeerCertSerialNumber() = 0;
    virtual bytes GetPeerCertPubkey() = 0;
    virtual uint32_t GetMaxMessageSize() = 0;
    virtual uint64_t GetMsgWaitSendSize() = 0;
    virtual bool RunninginExecutorThread() = 0;
    virtual void Post(VoidFunctor func) = 0;

    virtual const TcpEndpoint& GetRemoteAddr() const = 0;
    virtual const TcpEndpoint& GetLocalAddr() const = 0;

    virtual void IncreaseCount() = 0;
    virtual void DecreasesCount() = 0;
    virtual const std::string& GetNodeId() = 0;
    virtual void SetNodeId(const std::string& node_id) = 0;
    virtual bool SetMemoryStat(const MemoryStatPtr& mem_stat) = 0;
    virtual MemoryStatPtr GetMemoryStat() const = 0;

    Type type();
    Status GetStatus();
    void SetStatus(Status status);
    void SetStatus(const boost::system::error_code& error);
    void SetPriority(NetworkPriority priority);
    NetworkPriority GetPriority();
    bool CompareAndSetStatus(Channel::Status status);
    uint64_t GetId() const;

    void UpdateLastAliveTime();
    std::chrono::steady_clock::time_point GetLastAliveTime();

    inline static std::atomic<uint64_t> channel_create_counter_{0};
    inline static std::atomic<uint64_t> channel_delete_counter_{0};

protected:
    explicit Channel(Type type);

private:
    Channel(const Channel&) = delete;
    Channel(const Channel&&) = delete;
    void operator=(const Channel&) = delete;

    std::atomic<Status> status_{Status::INIT};
    Type type_;
    uint64_t id_;
    std::mutex priority_mutex_;
    NetworkPriority priority_{NetworkPriority::kLEVEL0};
    std::chrono::steady_clock::time_point last_alive_time_{std::chrono::steady_clock::now()};
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_CHANNEL_H_
