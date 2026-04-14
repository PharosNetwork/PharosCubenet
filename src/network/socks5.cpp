// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include "include/cubenet/network/socks5.h"

using namespace cubenet;   // NOLINT

void Socks5Handshake::ToBytes(bytes& data) {
    data.clear();
    data.push_back(ver_);
    data.push_back(count_);
    data.push_back(0x00); // no auth
}

bool Socks5Handshake::FromBytes(const bytes& data) {
    if (data.size() < 3) return false;
    ver_ = data[0];
    count_ = data[1];
    return true;
}

byte Socks5Handshake::Version() {
    return ver_;
}

byte Socks5Handshake::Count() {
    return count_;
}

void Socks5HandshakeResponse::ToBytes(bytes& data) {
    data.clear();
    data.push_back(ver_);
    data.push_back(method_);
}

bool Socks5HandshakeResponse::FromBytes(const bytes& data) {
    if (data.size() != 2) return false;
    ver_ = data[0];
    method_ = data[1];
    return true;
}

Socks5Request::Socks5Request(boost::asio::ip::tcp::endpoint ep) : atyp_(0x01), ep_(ep) {
}

Socks5Request::Socks5Request(std::string domain, uint16_t port) : atyp_(0x03), domain_(domain), port_(port) {
}

void Socks5Request::ToBytes(bytes& data) {
    data.clear();
    data.push_back(ver_);
    data.push_back(cmd_);
    data.push_back(rsv_);
    data.push_back(atyp_);
    if (atyp_ == 0x01) { // 0x01 means ipv4 address
        auto address = ep_.address().to_v4().to_bytes();
        boost::asio::mutable_buffer addr = boost::asio::buffer(address);
        data.resize(addr.size() + 4);
        std::copy(static_cast<uint8_t*>(addr.data()), static_cast<uint8_t*>(addr.data()) + addr.size(), data.data() + 4);
        uint16_t port = ep_.port();
        data.push_back((port >> 8) & 0xff);
        data.push_back(port & 0xff);
    } else if (atyp_ == 0x03) { // 0x03 means domain address
        // one byte for domain address length
        uint8_t length = domain_.size();
        data.push_back(length);
        data.resize(length + 5);
        std::copy(domain_.data(), domain_.data() + length, data.data() + 5);
        data.push_back((port_ >> 8) & 0xff);
        data.push_back(port_ & 0xff);
    } else { // 0x04 means ipv6 address

    }
}

bool Socks5Request::FromBytes(const bytes& data) {
    if (data.size() < 10) return false;
    ver_ = data[0];
    cmd_ = data[1];
    rsv_ = data[2];
    atyp_ = data[3];
    if (atyp_ == 0x01) {
        boost::asio::ip::address_v4::bytes_type addr_data = {data[4], data[5], data[6], data[7]};
        boost::asio::ip::address_v4 addr_v4 = boost::asio::ip::make_address_v4(addr_data);
        boost::asio::ip::address addr(addr_v4);
        uint16_t port = 0;
        port = ((uint16_t)data[8] << 8);
        port += data[9];
        ep_.address(addr);
        ep_.port(port);
    } else if (atyp_ == 0x03) {
        uint8_t length = data[4];
        if (data.size() != static_cast<size_t>(length + 7)) return false;
        domain_.clear();
        domain_.assign(reinterpret_cast<const char*>(data.data()) + 5, length);
        port_ = 0;
        port_ = ((uint16_t)data[length + 5] << 8);
        port_ += data[length + 6];
    } else if (atyp_ == 0x04) {

    } else {
        return false;
    }
    return true;
}

Socks5Response::Socks5Response(boost::asio::ip::tcp::endpoint ep) : atyp_(0x01), ep_(ep) {

}

Socks5Response::Socks5Response(std::string domain, uint16_t port) : atyp_(0x03), domain_(domain), port_(port) {

}

void Socks5Response::ToBytes(bytes& data) {
    data.clear();
    data.push_back(ver_);
    data.push_back(rep_);
    data.push_back(rsv_);
    data.push_back(atyp_);
    if (atyp_ == 0x01) { // 0x01 means ipv4 address
        auto address = ep_.address().to_v4().to_bytes();
        boost::asio::mutable_buffer addr = boost::asio::buffer(address);
        data.resize(addr.size() + 4);
        std::copy(static_cast<uint8_t*>(addr.data()), static_cast<uint8_t*>(addr.data()) + addr.size(), data.data() + 4);
        uint16_t port = ep_.port();
        data.push_back((port >> 8) & 0xff);
        data.push_back(port & 0xff);
    } else if (atyp_ == 0x03) { // 0x03 means domain
        // one byte for domain address length
        uint8_t length = domain_.size();
        data.push_back(length);
        data.resize(length + 5);
        std::copy(domain_.data(), domain_.data() + length, data.data() + 5);
        data.push_back((port_ >> 8) & 0xff);
        data.push_back(port_ & 0xff);
    } else { // currently 0x04, means ipv6 address

    }
}

bool Socks5Response::FromBytes(const bytes& data) {
    if (data.size() < 10) return false;
    ver_ = data[0];
    rep_ = data[1];
    rsv_ = data[2];
    atyp_ = data[3];
    if (atyp_ == 0x01) {
        boost::asio::ip::address_v4::bytes_type addr_data = {data[4], data[5], data[6], data[7]};
        boost::asio::ip::address_v4 addr_v4 = boost::asio::ip::make_address_v4(addr_data);
        boost::asio::ip::address addr(addr_v4);
        uint16_t port = 0;
        port = ((uint16_t)data[8] << 8);
        port += data[9];
        ep_.address(addr);
        ep_.port(port);
    } else if (atyp_ == 0x03) {
        uint8_t length = data[4];
        if (data.size() != static_cast<size_t>(length + 7)) return false;
        domain_.clear();
        domain_.assign(reinterpret_cast<const char*>(data.data()) + 5, length);
        port_ = 0;
        port_ = ((uint16_t)data[length + 5] << 8);
        port_ += data[length + 6];
    } else if (atyp_ == 0x04) {

    } else {
        return false;
    }
    return true;
}

byte Socks5Response::GetReply() {
    return rep_;
}
