// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_SSLCHANNEL_H_
#define CUBE_NET_NETWORK_SSLCHANNEL_H_

#include <memory>
#include <mutex>
#include <set>
#include <string>

#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/stream.hpp>

#include "include/cubenet/network/tcp_channel.h"

namespace cubenet {
#ifndef SSL_OP_NO_TLSv1_3
#define SSL_OP_NO_TLSv1_3 0x20000000U
#endif
class SSLChannel : public TCPChannel {
public:
    static bool InitSSLOptionForContext(const SSLOption& option, boost::asio::ssl::context* ctx);
    static bool InitSSLContext(const SSLOption& option, const CertVerifyOption& cert_option,
                               boost::asio::ssl::context* ctx, bool auth_client);
    static bool InitClientSSLContext(const SSLOption& option, boost::asio::ssl::context* ctx);
    static void OutputSslError(const boost::system::error_code& err);
    static bool ReadCrlFile(std::string crl_file, std::set<std::string>& revoke_number);
    static bool VerifyCertCnPrefix(X509* cert, std::string cn_prefix);
    static bool VerifyCertSubjectRegex(X509* cert, std::string cn_regex, std::string ou_regex);
    static bool UpdateVerifyCallback(boost::asio::ssl::context* ctx,
                                     std::set<std::string> revoke_number_set,
                                     const CertVerifyOption& cert_option);

    ~SSLChannel();

    int Connect(Channel::ConnectHandler handler) override;
    void Disconnect() override;
    void AsyncWaitError(Channel::WaitHandler handler) override;
    boost::asio::io_context& GetIOContext() override;
    bool RunninginExecutorThread() override;
    void Post(VoidFunctor func) override;
    bytes GetPeerCertSerialNumber() override;
    bytes GetPeerCertPubkey() override;

    bool ExportKeyMaterial(unsigned char* out, size_t olen, const char* label, size_t llen,
                                    const unsigned char* context, size_t contextlen,
                                    int use_context);

protected:
    SSLChannel(Channel::Type type, const TcpEndpoint& endpoint,
               const std::shared_ptr<SslSocket>& socket, const ChannelOption& channel_option);

    // for client
    SSLChannel(const std::string& domain, const std::shared_ptr<SslSocket>& socket,
               const ChannelOption& channel_option);

    void ReadSome(const boost::asio::mutable_buffer& buf, TCPChannel::ReadSomeHandler h) override;
    void WriteSome(const boost::asio::const_buffer& buf, TCPChannel::WriteSomeHandler h) override;

private:
    void ConnectByProxy(Channel::ConnectHandler handler) override;

private:
    std::shared_ptr<SslSocket> ssl_socket_;
    std::atomic<bool> ssl_handshaked_;

    friend std::shared_ptr<Channel> Channel::CreateSSLChannel(
        Channel::Type type, const TcpEndpoint& endpoint, const std::shared_ptr<SslSocket>& socket,
        const ChannelOption& channel_option);
    friend std::shared_ptr<Channel> Channel::CreateSSLChannel(
        const std::string& domain, const std::shared_ptr<SslSocket>& socket,
        const ChannelOption& channel_option);

    static std::string tls1_2_ciphers_;
    static std::string tls1_3_ciphers_;
    static boost::asio::ssl::context::options tls_ctx_options_;
    static std::string tls_kek_curves_;
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_SSLCHANNEL_H_
