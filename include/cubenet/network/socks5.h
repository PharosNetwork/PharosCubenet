// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_NETWORK_SOCKS5_H_
#define CUBE_NET_NETWORK_SOCKS5_H_

#include <string>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>
#include "include/cubenet/common/type_define.h"

namespace cubenet {

class Socks5Handshake {
public:
    Socks5Handshake() = default;
    ~Socks5Handshake() = default;

public:
    void ToBytes(bytes& data);
    bool FromBytes(const bytes& data);

    byte Version();
    byte Count();
private:
    byte ver_ = 0x05;
    byte count_ = 0x01; // currently not support any auth, so methods must be 0x00, method cout
};

class Socks5HandshakeResponse {
public:
    Socks5HandshakeResponse() = default;
    ~Socks5HandshakeResponse() = default;

public:
    void ToBytes(bytes& data);
    bool FromBytes(const bytes& data);

private:
    byte ver_ = 0x05;
    byte method_ = 0x00; // currently not support any auth
};

class Socks5Request {
public:
    explicit Socks5Request(boost::asio::ip::tcp::endpoint ep);
    Socks5Request(std::string domain, uint16_t port);
    ~Socks5Request() = default;

    void ToBytes(bytes& data);
    bool FromBytes(const bytes& data);
private:
    byte ver_ = 0x05;
    byte cmd_ = 0x01; // use CONNECT
    byte rsv_ = 0x00; // reserved
    byte atyp_ = 0x01; // 0x01 -> ipv4, 0x03 -> domain, 0x04 -> ipv6
    boost::asio::ip::tcp::endpoint ep_;
    std::string domain_;
    uint16_t port_ = 0;
};

class Socks5Response {
public:
    Socks5Response() = default;
    explicit Socks5Response(boost::asio::ip::tcp::endpoint ep);
    Socks5Response(std::string domain, uint16_t port);
    ~Socks5Response() = default;

    void ToBytes(bytes& data);
    bool FromBytes(const bytes& data);

    byte GetReply();
private:
    byte ver_ = 0x05;
    byte rep_ = 0x00;
    byte rsv_ = 0x00;
    byte atyp_ = 0x01; // 0x01 -> ipv4, 0x03 -> domain, 0x04 -> ipv6
    boost::asio::ip::tcp::endpoint ep_;
    std::string domain_;
    uint16_t port_ = 0;
};

} // namespace cubenet

#endif // CUBE_NET_NETWORK_SOCKS5_H_
