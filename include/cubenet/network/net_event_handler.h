// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_NETEVENTHANDLER_H_
#define CUBE_NET_NETWORK_NETEVENTHANDLER_H_

#include <system_error>
#include <memory>
#include <string>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/enable_shared_from_base.h"
#include "include/cubenet/utils/p2p_utils.h"

namespace cubenet {

class Channel;
class Message;
struct Packet;
class Session;

class NetEventHandler : public enable_shared_from_base {
public:
    NetEventHandler() {
    }
    virtual ~NetEventHandler() {
    }

    virtual void OnMessage(std::shared_ptr<Session> session, const Packet& packet) = 0;  // tcp msg
    virtual void OnMessage(std::shared_ptr<Session> session, std::shared_ptr<Message> msg) = 0; // may be http msg
    virtual std::shared_ptr<Session> OnConnect(std::shared_ptr<Channel> channel, NetworkType type) = 0;
    virtual void OnError(std::shared_ptr<Session> session, const boost::system::error_code& error) = 0;
    virtual std::shared_ptr<Session> OnPreHandShake(std::shared_ptr<Session> session, const Packet& packet) = 0;
    virtual void OnHandShake(std::shared_ptr<Session> session, const Packet& packet) = 0;

    using MsgHandler = std::function<void(std::shared_ptr<Session> session, std::shared_ptr<bytes> msg)>;

private:
    NetEventHandler(const NetEventHandler&) = delete;
    NetEventHandler(const NetEventHandler&&) = delete;
    void operator=(const NetEventHandler&) = delete;
};

class NetAcceptEventHandler : public enable_shared_from_base {
public:
    NetAcceptEventHandler() {
    }
    virtual ~NetAcceptEventHandler() {
    }

    virtual std::shared_ptr<Session> OnConnect(std::shared_ptr<Channel> channel, NetworkType type) = 0;

private:
    NetAcceptEventHandler(const NetAcceptEventHandler&) = delete;
    NetAcceptEventHandler(const NetAcceptEventHandler&&) = delete;
    void operator=(const NetAcceptEventHandler&) = delete;
};


}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_NETEVENTHANDLER_H_
