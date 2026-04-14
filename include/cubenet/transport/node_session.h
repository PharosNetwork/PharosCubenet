// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_NODE_INFO_NODE_SESSION_H_
#define CUBENET_INCLUDE_NODE_INFO_NODE_SESSION_H_

#include <memory>
#include <array>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/transport/deliver_session.h"
#include "src/crypto/mycrypto.h"

namespace cubenet {


class NodeSession : public DeliverSession {
public:
    virtual ~NodeSession() = default;
    static std::shared_ptr<NodeSession> CreateInstance(std::shared_ptr<Channel> channel,
                                                   NetworkType type, mycrypto::Keypair keypair, bool pubkey_nid_verify);
    static std::shared_ptr<NodeSession> CreateInstance(std::shared_ptr<Deliver> deliver, std::shared_ptr<Channel> channel,
                                                   NetworkType type, mycrypto::Keypair keypair, bool pubkey_nid_verify);
    void PreHandShake(std::shared_ptr<bytes> prehandshake_msg,
                      std::shared_ptr<NetEventHandler> handler) override;
    void PreHandShake(std::shared_ptr<NetEventHandler> handler) override;
    void HandShake(HandShakeMessage& msg, std::shared_ptr<NetEventHandler> handler) override;
    void HandShake(std::shared_ptr<bytes> handshake_msg,
                   std::shared_ptr<NetEventHandler> handler) override;
    void HandShake(std::shared_ptr<NetEventHandler> handler) override;

    bool PubkeyNidVerify(const std::string& pubkey, const std::string& nid) override;

    const std::string GetHexShortNid();
    void UpdateActiveTime();
    void UpdateLastHeartbeatTime();
    bool HeartBeatHealth();
    void SetTimeout(std::chrono::milliseconds timeout);

    uint32_t GetLowerSpecversion() const override;
    uint8_t GetCompressType() override;
    void UpdateDegree(InOutDegree degree);
    void UpdateDegree();
    InOutDegree Degree() override;
    InOutDegree RealDegree() override;
    void GetLocalRemoteVersionInfo(VersionInfo& local_vinfo, VersionInfo& remote_vinfo) override;
public:
    VersionInfo remote_vinfo_;
    VersionInfo local_vinfo_;
    bool old_app_version_exist_{false};

private:
    NodeSession(std::shared_ptr<Channel> channel, NetworkType type, mycrypto::Keypair keypair, bool pubkey_nid_verify);
    NodeSession(std::shared_ptr<Deliver> deliver, std::shared_ptr<Channel> channel, NetworkType type, mycrypto::Keypair keypair, bool pubkey_nid_verify);
    void WaitPreHandShake(std::shared_ptr<NetEventHandler> handler);
    void WaitPreHandShakeHandler(const boost::system::error_code& error, const Packet& packet,
                              std::shared_ptr<NetEventHandler> handler);
    void WaitHandShake(std::shared_ptr<NetEventHandler> handler);
    void WaitHandShakeHandler(const boost::system::error_code& error, const Packet& packet,
                              std::shared_ptr<NetEventHandler> handler);
    void CalculateCompressType();
    std::array<uint32_t, 3> ExtractAppVersion(const std::string& app_version);

private:
    bytes cert_serial_number_;
    std::chrono::milliseconds timeout_{std::chrono::milliseconds(DEFAULT_HEARTBEAT_INTERVAL_MS)};
    std::chrono::steady_clock::time_point last_keep_alive_time_{std::chrono::steady_clock::now()};
    std::chrono::steady_clock::time_point last_heartbeat_time_{std::chrono::steady_clock::now()};
    uint32_t heartbeat_lost_cnt_{0};
    // remote public_ip, why not use tcp_channel->GetRemoteAddr().address().to_string()
    // because may get '0.0.0.0'
    std::string public_ip_;
    uint16_t public_port_;
    uint8_t compress_type_{CompressType::UNKNOWN_TYPE};
    mycrypto::Keypair keypair_;
    bool pubkey_nid_verify_{true};
    // app_version < 2.6.19: degree = real_degree;  app_version >= 2.6.19: degree != real_degree
    InOutDegree degree_{InOutDegree::kInvalidDegree};
    // degree in tcp connection
    InOutDegree real_degree_{InOutDegree::kInvalidDegree};
};

using NodeSessionPtr = std::shared_ptr<NodeSession>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_NODE_INFO_NODE_SESSION_H_
