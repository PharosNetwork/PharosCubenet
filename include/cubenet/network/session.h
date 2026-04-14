// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_SESSION_H_
#define CUBE_NET_NETWORK_SESSION_H_

#include <memory>
#include <atomic>

#include <boost/system/system_error.hpp>

#include "include/cubenet/network/session_base.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/network/channel.h"
#include "include/cubenet/network/session_crypto.h"
#include "include/cubenet/utils/memory_stat.h"


namespace cubenet {


struct HandShakeMessage {
    virtual void Encode(bytes* data) = 0;
    virtual bool Decode(const bytes& data) = 0;
    virtual ~HandShakeMessage() {
    }
};

class NetEventHandler;
struct Packet;

class Session : public SessionBase {
public:
    using HandShakeWaitHandler = std::function<void(const boost::system::error_code& error, const Packet& packet)>;
    using PreHandShakeWaitHandler = std::function<void(const boost::system::error_code& error, const Packet& packet)>;

    virtual ~Session();

    uint32_t WriteMessage(std::shared_ptr<bytes> msg, uint32_t cmdid, uint32_t seq = -1) override;
    void AsyncWaitError(std::shared_ptr<NetEventHandler> handler) override;
    void AsyncWaitMessage(std::shared_ptr<NetEventHandler> handler) override;

    virtual void PreHandShake(std::shared_ptr<bytes> prehandshake_msg, std::shared_ptr<NetEventHandler> handler) = 0;
    virtual void PreHandShake(std::shared_ptr<NetEventHandler> handler) = 0;
    virtual void HandShake(HandShakeMessage& msg, std::shared_ptr<NetEventHandler> handler) = 0;
    virtual void HandShake(std::shared_ptr<bytes> handshake_msg, std::shared_ptr<NetEventHandler> handler) = 0;
    virtual void HandShake(std::shared_ptr<NetEventHandler> handler) = 0;
    virtual uint32_t GetLowerSpecversion() const = 0;
    virtual uint8_t GetCompressType() = 0;

    virtual bool PubkeyNidVerify(const std::string& pubkey, const std::string& nid);
    virtual void Destroy();

    void AsyncWaitPreHandShake(PreHandShakeWaitHandler handler);
    void AsyncWaitHandShake(HandShakeWaitHandler handler);


    bool IsHandshaked();
    void SetHandshaked(bool shaked);
    const SessionId& GetSessionId();
    bool IsActive();
    bool IsEncryptType(uint32_t type);
    std::chrono::steady_clock::time_point GetLastActive();
    NetworkType GetNetworkType();
    std::shared_ptr<Channel> GetChannel();
    void UpdateLastActive();
    void SetSessionFlag(SessionFlag);
    SessionFlag GetSessionFlag();

    const std::string& GetPubKey();
    void SetPubKey(const std::string& pubkey);
    const std::string& GetNodeId();
    void SetNodeId(const std::string& node_id);
    uint64_t GetNetworkId() const;
    void SetNetworkId(uint64_t network_id);
    void SetRemoteSid(const std::string& rsid);
    const std::string& GetRemoteSid();
    void SetPriority(NetworkPriority priority);
    NetworkPriority GetPriority();

    inline void SetCrypto(std::unique_ptr<SessionCrypto> ss_crypto) {
        ss_crypto_ = std::move(ss_crypto);
    }

    bool SetMemoryStat(const MemoryStatPtr& mem_stat);
    MemoryStatPtr GetMemoryStat() const;
    std::chrono::time_point<std::chrono::system_clock> GetStartTime() const { return start_time_; }

protected:
    Session(std::shared_ptr<Channel> channel, NetworkType type);
    void AsyncWaitRead(std::shared_ptr<NetEventHandler> handler);

    std::string pub_key_;
    // remote node id
    std::string node_id_;
    // remote session id
    std::string rsid_;
    uint64_t network_id_{0};
    std::unique_ptr<SessionCrypto> ss_crypto_;
    inline static std::atomic<uint64_t> session_create_counter_{0};
    inline static std::atomic<uint64_t> session_delete_counter_{0};

private:
    Session(const Session&) = delete;
    Session(const Session&&) = delete;
    void operator=(const Session&) = delete;

    void HandleRead(const boost::system::error_code& error, const Packet& packet, std::shared_ptr<NetEventHandler> handler) override;
    void HandleError(const boost::system::error_code& error, std::shared_ptr<NetEventHandler> handler);

    std::mutex mutex_;  // lock for last_active_
    std::atomic_bool handshaked_;
    SessionId session_id_;
    std::chrono::steady_clock::time_point last_active_;
    std::shared_ptr<Channel> channel_;
    NetworkType type_;
    SessionFlag flag_;
    std::mutex priority_mutex_;
    NetworkPriority priority_{NetworkPriority::kLEVEL0};
    std::mutex ss_crypto_mutex_;
    MemoryStatPtr mem_stat_{nullptr};
    std::chrono::time_point<std::chrono::system_clock> start_time_;


    friend class ClientSessionTest;
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_SESSION_H_
