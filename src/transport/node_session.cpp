// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/transport/node_session.h"

#include <sstream>
#include <array>
#include <iostream>

#include <third_party/cityhash/city.h>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/channel.h"
#include "include/cubenet/network/net_event_handler.h"
#include "include/cubenet/network/packet.h"
#include "include/cubenet/transport/transport_impl.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

std::shared_ptr<NodeSession> NodeSession::CreateInstance(std::shared_ptr<Channel> channel, NetworkType type, mycrypto::Keypair keypair, bool pubkey_nid_verify) {
    return std::shared_ptr<NodeSession>(new NodeSession(channel, type, keypair, pubkey_nid_verify));
}

std::shared_ptr<NodeSession> NodeSession::CreateInstance(std::shared_ptr<Deliver> deliver, std::shared_ptr<Channel> channel, NetworkType type, mycrypto::Keypair keypair, bool pubkey_nid_verify) {
    return std::shared_ptr<NodeSession>(new NodeSession(deliver, channel, type, keypair, pubkey_nid_verify));
}

void NodeSession::PreHandShake(std::shared_ptr<bytes> prehandshake_msg,
                               std::shared_ptr<NetEventHandler> handler) {
    if (GetChannel()->type() == Channel::Type::CLIENT) {
        CUBE_LOG_INFO("client: send prehandshake and wait prehandshake response, sessionid:%s",
                       GetSessionId().value_.hex().substr(0, 8).c_str());
        WriteMessage(prehandshake_msg, kTransportPreHandshake);
    }
    // client, server wait hand shake
    WaitPreHandShake(handler);
}

void NodeSession::PreHandShake(std::shared_ptr<NetEventHandler> handler) {
    CUBE_LOG_INFO("server: wait prehandshake, sessionid:%s",
                   GetSessionId().value_.hex().substr(0, 8).c_str());
    WaitPreHandShake(handler);
}

void NodeSession::WaitPreHandShake(std::shared_ptr<NetEventHandler> handler) {
    std::shared_ptr<Session> self(std::dynamic_pointer_cast<Session>(shared_from_this()));
    AsyncWaitPreHandShake(
        [handler, self](const boost::system::error_code& error, const Packet& packet) {
            dynamic_cast<NodeSession*>(self.get())->WaitPreHandShakeHandler(error, packet, handler);
        });
}

void NodeSession::WaitPreHandShakeHandler(const boost::system::error_code& error,
                                          const Packet& packet,
                                          std::shared_ptr<NetEventHandler> handler) {
    CUBE_LOG_INFO("recv prehandshake, body size:%lu sessionid:%s", packet.body_->size(),
                  GetSessionId().value_.hex().substr(0, 8).c_str());
    if (error) {
        try {
            CUBE_LOG_ERROR("prehandshake error:%d %s, sessionid:%s", error.value(), error.message(),
                           GetSessionId().value_.hex().substr(0, 8).c_str());
        } catch (std::exception& e) {
            CUBE_LOG_ERROR("prehandshake error:%d, sessionid:%s", error.value(),
                           GetSessionId().value_.hex().substr(0, 8).c_str());
        }
        handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
        return;
    }
    // check prehandleshake message is valid
    types::PreHandshakePayload msg;
    // attention: always using version = 0 to unpack for PreHandshakePayload
    auto err = ssz::SSZObjectView<types::PreHandshakePayload>(
                   ssz::Buffer{packet.body_->data(), packet.body_->size()})
                   .Unpack(msg, 0);
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("prehandshake message ssz unpack failed, sessionid:%s",
                       GetSessionId().value_.hex().substr(0, 8).c_str());
        handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
        return;
    }
    remote_vinfo_.app_version_ = msg.app_version.Acquire();
    remote_vinfo_.spec_version_ = msg.spec_version;
    std::string reserved1{msg.reserved1.Acquire().begin(), msg.reserved1.Acquire().end()};
    remote_vinfo_.reserved1_ = reserved1;
    
    // Check app_version and force spec_version=1 for app_version == 2.6.20
    if (remote_vinfo_.app_version_ == "2.6.20") {
        remote_vinfo_.spec_version_ = 1;
        CUBE_LOG_INFO("prehandshake message: app_version %s == 2.6.20, force spec_version=1, sessionid:%s",
                      remote_vinfo_.app_version_.c_str(),
                      GetSessionId().value_.hex().substr(0, 8).c_str());
    }
    
    CUBE_LOG_INFO(
        "prehandshake message remote version_info app_version:%s spec_version:%u reserved1:%s of "
        "sessionid:%s",
        remote_vinfo_.app_version_, remote_vinfo_.spec_version_,
        reserved1.empty() ? "" : HexEncode(reserved1),
        GetSessionId().value_.hex().substr(0, 8).c_str());
    CalculateCompressType();
    handler->OnPreHandShake(std::dynamic_pointer_cast<Session>(shared_from_this()), packet);
}

void NodeSession::HandShake(HandShakeMessage& msg, std::shared_ptr<NetEventHandler> handler) {
    if (GetChannel()->type() == Channel::Type::CLIENT) {
        std::shared_ptr<bytes> msg_out(new bytes);
        msg.Encode(msg_out.get());
        CUBE_LOG_INFO("send handshake and wait handshake, sessionid:%s",
                  GetSessionId().value_.hex().substr(0, 8).c_str());

        WriteMessage(msg_out, kTransportHandshake);
    }
    // client, server wait hand shake
    WaitHandShake(handler);
}

void NodeSession::HandShake(std::shared_ptr<bytes> handshake_msg,
                            std::shared_ptr<NetEventHandler> handler) {
    if (GetChannel()->type() == Channel::Type::CLIENT) {
        CUBE_LOG_INFO("client: send handshake and wait handshake, sessionid:%s",
                  GetSessionId().value_.hex().substr(0, 8).c_str());

        WriteMessage(handshake_msg, kTransportHandshake);
    }
    // client, server wait hand shake
    WaitHandShake(handler);
}

void NodeSession::HandShake(std::shared_ptr<NetEventHandler> handler) {
    CUBE_LOG_INFO("server: wait handshake, sessionid:%s",
              GetSessionId().value_.hex().substr(0, 8).c_str());
    WaitHandShake(handler);
}

NodeSession::NodeSession(std::shared_ptr<Channel> channel, NetworkType type, mycrypto::Keypair keypair, bool pubkey_nid_verify)
    : DeliverSession(channel, type),
      keypair_(keypair),
      pubkey_nid_verify_(pubkey_nid_verify) {}

NodeSession::NodeSession(std::shared_ptr<Deliver> deliver, std::shared_ptr<Channel> channel, NetworkType type, mycrypto::Keypair keypair, bool pubkey_nid_verify)
    : DeliverSession(deliver, channel, type),
      keypair_(keypair),
      pubkey_nid_verify_(pubkey_nid_verify) {}

void NodeSession::WaitHandShake(std::shared_ptr<NetEventHandler> handler) {
    std::shared_ptr<Session> self(std::dynamic_pointer_cast<Session>(shared_from_this()));
    AsyncWaitHandShake([handler, self](const boost::system::error_code& error, const Packet& packet) {
        dynamic_cast<NodeSession*>(self.get())->WaitHandShakeHandler(error, packet, handler);
    });
}

void NodeSession::WaitHandShakeHandler(const boost::system::error_code& error, const Packet& packet,
                                       std::shared_ptr<NetEventHandler> handler) {
    CUBE_LOG_INFO("recv handshake, body size:%lu sessionid:%s", packet.body_->size(), GetSessionId().value_.hex().substr(0, 8).c_str());
    if (error) {
        try {
            CUBE_LOG_ERROR("handshake error:%d %s, sessionid:%s", error.value(), error.message(),
                           GetSessionId().value_.hex().substr(0, 8).c_str());
        } catch (std::exception& e) {
            CUBE_LOG_ERROR("handshake error:%d, sessionid:%s", error.value(),
                           GetSessionId().value_.hex().substr(0, 8).c_str());
        }
        handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
        return;
    }

    // check handleshake message is valid, the core check is signature
    std::string hs_nid;

    types::TransportHandshake hs_msg;
    auto err = ssz::SSZObjectView<types::TransportHandshake>(ssz::Buffer{packet.body_->data(), packet.body_->size()}).Unpack(hs_msg, 0);
    if (err != ssz::SSZError::OK) {
        CUBE_LOG_ERROR("handshake message ssz unpack failed, sessionid:%s",
            GetSessionId().value_.hex().substr(0, 8).c_str());
        handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
        return;
    }

    hs_nid = hs_msg.nid.Acquire();
    if (hs_nid.empty()) {
        CUBE_LOG_ERROR("handshake message invalid nid sessionid:%s", GetSessionId().value_.hex().substr(0, 8).c_str());
        handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
        return;
    }

    if (!GetNodeId().empty()) {
        // usually not happen
        if (GetNodeId() != hs_nid) {
            CUBE_LOG_ERROR("handshake message invalid, old_nid:%s not match new_nid:%s sessionid:%s",
                      HexEncode(GetNodeId()).c_str(), HexEncode(hs_nid).c_str(), GetSessionId().value_.hex().substr(0, 8).c_str());
            handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
            return;
        }
    } else {
        SetNodeId(hs_nid);
    }

    if (hs_msg.network_id != GetNetworkId()) {
        CUBE_LOG_ERROR("handshake message invalid, remote network_id:%" PRIu64
                       " not equal local network_id:%" PRIu64 " sessionid:%s",
                       hs_msg.network_id, GetNetworkId(),
                       GetSessionId().value_.hex().substr(0, 8).c_str());

        handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
        return;
    }

    cert_serial_number_ = GetChannel()->GetPeerCertSerialNumber();
    if (packet.version_ != kProtocolVersion) {
        CUBE_LOG_ERROR("handshake message invalid version:%u sessionid:%s", packet.version_, GetSessionId().value_.hex().substr(0, 8).c_str());
        handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
        return;
    }

    if (GetChannel()->type() != Channel::Type::CLIENT) {
        // only serverside
        SetPriority(NetworkPriority(hs_msg.priority));

        auto deliver = std::dynamic_pointer_cast<Deliver>(handler);
        auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(deliver->GetTransport());

        types::TransportHandshake msg;
        msg.nid = transport_impl->global_host_->GetNid();
        msg.network_id = transport_impl->global_host_->GetNetworkId();
        // msg.priority = xxx // no need do this, because clientside already set

        size_t pack_size = ssz::SSZObjectView<types::TransportHandshake>::PackedSize(msg, GetLowerSpecversion());

        auto msg_data = std::make_shared<bytes>();
        msg_data->resize(pack_size);

        auto view = ssz::SSZObjectView<types::TransportHandshake>(
            ssz::Buffer{msg_data->data(), msg_data->size()});
        auto ssz_error = view.Pack(msg, GetLowerSpecversion());
        if (ssz_error != ssz::SSZError::OK) {
            CUBE_LOG_ERROR("TransportHandshake SerializeToString failed, sessionid:%s", GetSessionId().value_.hex().substr(0, 8).c_str());
            handler->OnError(std::dynamic_pointer_cast<Session>(shared_from_this()), error);
            return;
        }

        WriteMessage(msg_data, kTransportHandshake);
    }

    // call onhandshake handler
    handler->OnHandShake(std::dynamic_pointer_cast<Session>(shared_from_this()), packet);
}

/*
void NodeSession::SetNid(const std::string& nid) {
    GetNodeId() = nid;
}

const std::string& NodeSession::GetNid() {
    return GetNodeId();
}
*/

const std::string NodeSession::GetHexShortNid() {
    return HexSubstr(GetNodeId());
}

void NodeSession::UpdateActiveTime() {
    last_keep_alive_time_ = std::chrono::steady_clock::now();
    heartbeat_lost_cnt_ = 0;
}

void NodeSession::UpdateLastHeartbeatTime() {
    last_heartbeat_time_ = std::chrono::steady_clock::now();
    heartbeat_lost_cnt_ = 0;
}

void NodeSession::SetTimeout(std::chrono::milliseconds timeout) {
    timeout_ = timeout;
    CUBE_LOG_INFO("node_id:%s set sessionid:%s time out:%llu", HexSubstr(GetNodeId()).c_str(),
                 GetSessionId().value_.hex().substr(0, 8).c_str(), (uint64_t)timeout_.count());
}

bool NodeSession::HeartBeatHealth() {
    auto now = std::chrono::steady_clock::now();
    auto diff_active = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_keep_alive_time_);
    auto diff_last_hb = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_heartbeat_time_);
    // check hb failed
    if (diff_active >= timeout_ && diff_last_hb >= timeout_) {
        CUBE_LOG_ERROR("node_id:%s sessionid:%s heartbeat time out %llu, diff_active is %lu diff_last_hb %lu",
            HexSubstr(GetNodeId()).c_str(), GetSessionId().value_.hex().substr(0, 8).c_str(),
            (uint64_t)timeout_.count(), diff_active.count(), diff_last_hb.count());
        return false;
    }
    return true;
}


uint32_t NodeSession::GetLowerSpecversion() const {
    if (local_vinfo_.spec_version_ <= remote_vinfo_.spec_version_) {
        return local_vinfo_.spec_version_;
    }
    return remote_vinfo_.spec_version_;
}

uint8_t NodeSession::GetCompressType() {
    return compress_type_;
}

std::array<uint32_t, 3> NodeSession::ExtractAppVersion(const std::string& app_version) {
    auto session_id = GetSessionId().value_.hex();

    std::array<uint32_t, 3> result = {0, 0, 0}; // Default value: 0.0.0
    if (app_version.empty()) {
        return result; // Empty string returns 0.0.0
    }

    std::stringstream ss(app_version);
    std::string segment;
    int index = 0;

    // Split version number by '.'
    while (std::getline(ss, segment, '.') && index < 3) {
        // Remove trailing spaces (handling cases like "2.5.")
        while (!segment.empty() && std::isspace(segment.back())) {
            segment.pop_back();
        }
        if (segment.empty()) {
            break; // Empty segment (like "2..") ends immediately
        }
        try {
            size_t pos = 0;
            int num = std::stoi(segment, &pos);
            if (pos != segment.size()) {
                throw std::invalid_argument("Invalid app_version segment: " + segment);
            }
            if (num < 0) {
                throw std::invalid_argument("Negative app_version number: " + segment);
            }
            result[index++] = num;
        } catch (const std::exception& e) {
            // throw std::invalid_argument("Failed to parse version segment: " + segment);
            CUBE_LOG_ERROR("extract_version:%s failed, catch exception:%s, sessionid:%s",
                app_version.c_str(), e.what(), session_id.substr(0, 8).c_str());
        }
    }

    return result;
}

void NodeSession::CalculateCompressType() {
    auto session_id = GetSessionId().value_.hex();
    std::array<uint32_t, 3> local_app_version = ExtractAppVersion(local_vinfo_.app_version_);
    std::array<uint32_t, 3> remote_app_version = ExtractAppVersion(remote_vinfo_.app_version_);

    auto ch = GetChannel();
    if (!ch) {
        CUBE_LOG_ERROR("CalculateCompressType failed, get channel failed, sessionid:%s", session_id.substr(0, 8).c_str());
        return;
    }

    std::shared_ptr<TCPChannel> tcp_ch = std::dynamic_pointer_cast<TCPChannel>(ch);
    if (!tcp_ch) {
        CUBE_LOG_ERROR("CalculateCompressType failed, get channel failed, sessionid:%s", session_id.substr(0, 8).c_str());
        return;
    }

    auto is_version_gte_2_6 = [](const std::array<uint32_t, 3>& version) {
        return version[0] > 2 || (version[0] == 2 && version[1] >= 6);
    };

    if (is_version_gte_2_6(local_app_version) && is_version_gte_2_6(remote_app_version)) {
        // local and remote both can compress
        if (tcp_ch->IsCompressEnable()) {
            compress_type_ = tcp_ch->GetCompressType();
            CUBE_LOG_INFO("CalculateCompressType compress_type:%u, sessionid:%s", (uint32_t)compress_type_, session_id.substr(0, 8).c_str());
            return;
        }
        return;
    }

    // remote lower 2.6, do not compress
    return;
}

void NodeSession::UpdateDegree(InOutDegree degree) {
    degree_ = degree;
    real_degree_ = degree;
}

void NodeSession::UpdateDegree() {
    auto session_id = GetSessionId().value_.hex();
    std::array<uint32_t, 3> local_app_version = ExtractAppVersion(local_vinfo_.app_version_);
    std::array<uint32_t, 3> remote_app_version = ExtractAppVersion(remote_vinfo_.app_version_);

    auto is_version_gte_2_6_19 = [](const std::array<uint32_t, 3>& version) {
        return version[0] > 2 || (version[0] == 2 && version[1] >= 7) || (version[0] == 2 && version[1] == 6 && version[2] >= 19);
    };

    if (is_version_gte_2_6_19(local_app_version) && is_version_gte_2_6_19(remote_app_version)) {
        auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(GetDeliver()->GetTransport());
        auto local_nid = transport_impl->global_host_->GetNid();
        auto remote_nid = GetNodeId();

        std::string unique_str;
        if (local_nid < remote_nid) {
            unique_str = local_nid + remote_nid;
        } else {
            unique_str = remote_nid + local_nid;
        }
        auto hash32 = CityHash32(unique_str.data(), unique_str.size());

        if (hash32 % 2 == 0) {
            if (local_nid < remote_nid) {
                degree_ = InOutDegree::kInDegree;
            } else {
                degree_ = InOutDegree::kOutDegree;
            }
        } else {
            if (local_nid < remote_nid) {
                degree_ = InOutDegree::kOutDegree;
            } else {
                degree_ = InOutDegree::kInDegree;
            }
        }
        CUBE_LOG_INFO("same app_version: local_app_version:%s remote_app_version:%s degree:%u sessionid:%s",
            local_vinfo_.app_version_.c_str(),
            remote_vinfo_.app_version_.c_str(),
            static_cast<uint16_t>(degree_),
            session_id.substr(0, 8).c_str());
    } else {
        // using tcp degree
        old_app_version_exist_ = true;
        CUBE_LOG_INFO(
            "found old app_version: local_app_version:%s remote_app_version:%s "
            "use tcp degree, set old_app_version_exist:%u sessionid:%s",
            local_vinfo_.app_version_.c_str(), remote_vinfo_.app_version_.c_str(),
            old_app_version_exist_, session_id.substr(0, 8).c_str());
    }
}

InOutDegree NodeSession::Degree() {
    return degree_;
}

InOutDegree NodeSession::RealDegree() {
    return real_degree_;
}

void NodeSession::GetLocalRemoteVersionInfo(VersionInfo& local_vinfo, VersionInfo& remote_vinfo) {
    local_vinfo = local_vinfo_;
    remote_vinfo = remote_vinfo_;
}

bool NodeSession::PubkeyNidVerify(const std::string& pubkey, const std::string& nid) {
    if (!pubkey_nid_verify_) {
        // not verify
        return true;
    }
    // pubkey with type
    std::string real_pubkey{pubkey.begin()+2, pubkey.end()};

    // EVP_PKEY_RSA:: [KeyType::KEY_RSA2048_PKCS8]
    // EVP_PKEY_EC:: [KeyType::KEY_ECCK1_PKCS8, KeyType::KEY_ECCR1_PKCS8, KeyType::KEY_SM2_PKCS8]
    std::string hex_final_pubkey;
    auto keypair_type = keypair_.type_;
    if (keypair_type == mycrypto::KeyType::KEY_RSA2048_PKCS8) {
        // EVP_PKEY_RSA
        hex_final_pubkey = std::string("1023") + HexEncode(real_pubkey);
    } else if ((keypair_type == mycrypto::KeyType::KEY_ECCK1_PKCS8)
        || (keypair_type == mycrypto::KeyType::KEY_ECCR1_PKCS8)
        || (keypair_type == mycrypto::KeyType::KEY_SM2_PKCS8)) {
        // EVP_PKEY_EC
        hex_final_pubkey = std::string("1003") + HexEncode(real_pubkey);
    } else {
        CUBE_LOG_ERROR("nid equal verify failed, key type:%u not supported", uint32_t(keypair_type));
        return false;
    }

    std::string final_pubkey = HexDecode(hex_final_pubkey);
    auto temp_nid_str = mycrypto::Digester::Digest(final_pubkey).asString();
    auto temp_nid_str2 = mycrypto::Digester::Digest(real_pubkey).asString();
    if ((temp_nid_str != nid) && (temp_nid_str2 != nid)) {
        CUBE_LOG_ERROR(
            "nid equal verify failed, nid:%s pubkey_nid:%s pubkey_nid2:%s from "
            "pubkey:%s sessionid:%s",
            HexEncode(nid).c_str(), HexEncode(temp_nid_str).c_str(),
            HexEncode(temp_nid_str2).c_str(), hex_final_pubkey.c_str(),
            GetSessionId().value_.hex().substr(0, 8).c_str());
        return false;
    }

    return true;
}

}  // namespace cubenet
