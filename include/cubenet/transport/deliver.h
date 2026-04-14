// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_TRANSPORT_DELIVER_H_
#define CUBENET_INCLUDE_TRANSPORT_DELIVER_H_

#include <memory>
#include <mutex>
#include <vector>
#include <atomic>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/transport/deliver_session.h"
#include "include/cubenet/node_info/node_info.h"
#include "include/cubenet/network/net_event_handler.h"
#include "include/cubenet/utils/memory_stat.h"

namespace cubenet {

class Transport;
class ConnectionManager;

struct DeliverEventInfo {
    bool is_handshake_{false};
    bool nid_mismatch_{false};
    NetworkType network_type_{kNOISETCP};
    NetworkPriority network_priority_{kLEVEL0};
    SessionId session_id_;
    std::string nid_;

};

// manager muli channel
class Deliver : public NetEventHandler {
public:
    static std::shared_ptr<Deliver> CreateInstance(std::shared_ptr<Transport> transport);
    ~Deliver();

    virtual void Connect(const NodeInfoPtr& remote_node);
    virtual void Connect(const NodeInfoPtr& remote_node,
                         const std::set<NetworkPriority>& priority_list);
    virtual bool SendMessage(const NodeInfoPtr& remote_node, std::shared_ptr<bytes> msg,
                             uint32_t type, uint32_t msg_id);

    virtual bool AddSession(std::shared_ptr<DeliverSession> session);
    virtual void RemoveSession(std::shared_ptr<DeliverSession> session, bool destroy = true);
    virtual void RemoveSession(const std::set<NetworkPriority>& priority_list, bool destroy = true);
    virtual std::shared_ptr<DeliverSession> GetSession(const NodeInfoPtr& node);
    virtual std::shared_ptr<DeliverSession> GetSession(NetworkType type);
    virtual std::shared_ptr<DeliverSession> GetSession(NetworkType type, NetworkPriority priority);
    virtual std::shared_ptr<DeliverSession> GetSession(NetworkPriority priority, bool fail_over = false);
    virtual std::shared_ptr<DeliverSession> GetSession();
    virtual uint32_t GetSessionSize() const;
    virtual uint32_t GetSessionSize(NetworkPriority priority) const;
    virtual uint32_t GetSessionSize(NetworkType type, NetworkPriority priority, const std::string& role = "") const;
    virtual std::vector<std::shared_ptr<DeliverSession>> GetAllSession() const;
    // Check whether sessions of all given priority in priority_list exist or not; return not exist priority_list
    virtual std::set<NetworkPriority> CheckFullSession(const std::set<NetworkPriority>& priority_list);

    virtual std::shared_ptr<Transport> GetTransport() const {
        return transport_.lock();
    }

    virtual void Destroy();
    inline void ResetRttToMax() { rtt_ = DEFAULT_MAX_RTT; }
    inline void SetRtt(float rtt) { rtt_ = rtt; }
    inline float GetRtt() const { return rtt_; }
    bool SetMemoryStat(const MemoryStatPtr& mem_stat);
    MemoryStatPtr GetMemoryStat() const;
    void HandleEvent(const DeliverEventInfo& event_info);

public:
    inline static std::atomic<uint64_t> deliver_create_counter_{0};
    inline static std::atomic<uint64_t> deliver_delete_counter_{0};

    // exist in transport_impl.deliver_map or not?
    std::atomic<bool>  inuse_flag_{false};

protected:
    std::shared_ptr<Session> OnConnect(std::shared_ptr<Channel> channel, NetworkType type,
                                       const NodeInfoPtr& remote_node, uint32_t priority);
    std::shared_ptr<Session> OnConnect(std::shared_ptr<Channel> channel,
                                       NetworkType type) override {
        return OnConnect(channel, type, nullptr, 0);
    }

    void OnHeartBeat(std::shared_ptr<Session> session, const Packet& packet);
    void OnMessage(std::shared_ptr<Session> session, const Packet& packet) override;
    void OnMessage(std::shared_ptr<Session> session, std::shared_ptr<Message> msg) override;
    void OnError(std::shared_ptr<Session> session, const boost::system::error_code& error) override;
    std::shared_ptr<Session> OnPreHandShake(std::shared_ptr<Session> session, const Packet& packet) override;
    void OnHandShake(std::shared_ptr<Session> session, const Packet& packet) override;
    void HandleMessage(std::shared_ptr<Session> session, const Packet& packet, uint32_t start_time);
    void UpdateActiveTime(std::shared_ptr<Session> session);
    void UpdateHeartbeatTime(std::shared_ptr<Session> session);

private:
    explicit Deliver(std::shared_ptr<Transport> transport);
    explicit Deliver(std::shared_ptr<ConnectionManager> conn_mgr);
    void PrintAllSession() const;

private:
    float rtt_{DEFAULT_RTT};  // use the best value
    mutable std::mutex session_list_mutex_;
    std::vector<std::shared_ptr<DeliverSession>> session_list_;
    // role is client
    std::vector<std::shared_ptr<DeliverSession>> client_session_list_;
    // role is server
    std::vector<std::shared_ptr<DeliverSession>> server_session_list_;
    std::weak_ptr<Transport> transport_;
    // mutable std::mutex connect_mutex_;
    MemoryStatPtr mem_stat_{nullptr};
    std::atomic<uint32_t> client_session_index_{0};
    std::atomic<uint32_t> session_index_{0};

    friend class TransportImpl;
    friend class ConnectionManager;
};

using DeliverPtr = std::shared_ptr<Deliver>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_TRANSPORT_DELIVER_H_
