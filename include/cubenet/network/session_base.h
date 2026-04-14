// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_NETWORK_SESSION_BASE_H_
#define CUBE_NET_NETWORK_SESSION_BASE_H_

#include <memory>
#include <atomic>

#include <boost/system/system_error.hpp>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/network/channel.h"
#include "include/cubenet/network/session_crypto.h"
#include "include/cubenet/utils/memory_stat.h"


namespace cubenet {

class NetEventHandler;
struct Packet;


#define SESSION_ID_LENGTH 32
class SessionId {
public:
    SessionId();
    SessionId(const SessionId& session_id);
    SessionId(const SessionId&& session_id);
    SessionId& operator=(const SessionId& session_id);
    ~SessionId() = default;

public:
    bool operator<(const SessionId& session_id) const;
    bool operator==(const SessionId& session_id) const;

public:
    h256 value_;
};

class SessionBase : public std::enable_shared_from_this<SessionBase> {
public:
    virtual ~SessionBase() = default;

    virtual uint32_t WriteMessage(std::shared_ptr<bytes> msg, uint32_t cmdid, uint32_t seq = -1) = 0;
    virtual void AsyncWaitError(std::shared_ptr<NetEventHandler> handler) = 0;
    virtual void AsyncWaitMessage(std::shared_ptr<NetEventHandler> handler) = 0;
protected:
    SessionBase() = default;

private:
    SessionBase(const SessionBase&) = delete;
    SessionBase(const SessionBase&&) = delete;
    void operator=(const SessionBase&) = delete;

    virtual void HandleRead(const boost::system::error_code& error, const Packet& packet, std::shared_ptr<NetEventHandler> handler) = 0;
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_SESSION_BASE_H_
