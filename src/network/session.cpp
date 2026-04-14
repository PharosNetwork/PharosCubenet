// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/session.h"

#include <chrono>
#include <sstream>
#include <string>
#include <atomic>

#include "src/crypto/mycrypto.h"
#include "include/cubenet/log/logging.h"
// #include "include/cubenet/network/channel.h"
#include "include/cubenet/network/net_event_handler.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/metrics/metrics.h"
#include "pamir/cetina/cetina.h"
#include "include/cubenet/network/packet.h"
#include "include/cubenet/utils/utils.h"

#include "include/cubenet/network/tcp_channel.h"

using namespace boost;   // NOLINT

namespace cubenet {

Session::Session(std::shared_ptr<Channel> channel, NetworkType type)
    : SessionBase(), handshaked_(false), channel_(channel), type_(type), start_time_(std::chrono::system_clock::now()) {
    UpdateLastActive();
    session_create_counter_.fetch_add(1);
    CUBE_LOG_INFO("msg3003 construct session_create_counter_=%llu session_delete_counter_=%llu diff=%llu",
        session_create_counter_.load(), session_delete_counter_.load(),
        session_create_counter_.load() - session_delete_counter_.load());

    { // metrics
        CETINA_COUNTER_INC(K_CUBENET_SESSION_CREATE_NUM);
        CETINA_GAUGE_SET(K_CUBENET_SESSION_EXIST_NUM, session_create_counter_.load() - session_delete_counter_.load());
    }
}

Session::~Session() {
    Destroy();
    session_delete_counter_.fetch_add(1);
    CUBE_LOG_INFO("msg3004 distruct session_create_counter_=%llu session_delete_counter_=%llu diff=%llu",
        session_create_counter_.load(), session_delete_counter_.load(),
        session_create_counter_.load() - session_delete_counter_.load());

    { // metrics
        CETINA_COUNTER_INC(K_CUBENET_SESSION_DELETE_NUM);
        CETINA_GAUGE_SET(K_CUBENET_SESSION_EXIST_NUM, session_create_counter_.load() - session_delete_counter_.load());
    }
}

bool Session::IsEncryptType(uint32_t type) {
    /*
    switch(type) {
        case MessageType::kTransportHeartBeatReq:
        case MessageType::kTransportHeartBeatRsp:
            return false;
        default:
            return true;
    }
    */
    // Only encrypt application layer message
    if (type >= MessageType::kApplicationMsgBegin) {
        return true;
    }
    return false;
}

uint32_t Session::WriteMessage(std::shared_ptr<bytes> msg, uint32_t cmdid, uint32_t seq) {
    if (channel_->GetStatus() != Channel::Status::CONNECTED) {
        CUBE_LOG_ERROR("write invalid status");
        return CubeErrorCode::kSessionNotOk;
    }
    if (msg->size() == 0) {
        CUBE_LOG_ERROR("write empty message");
        return CubeErrorCode::kBadMessageEmpty;
    } else if (msg->size() > channel_->GetMaxMessageSize()) {
        CUBE_LOG_ERROR("message too large %lu", msg->size());
        return CubeErrorCode::kBadMessageTooLarge;
    }


    std::shared_ptr<Session> self(std::dynamic_pointer_cast<Session>(shared_from_this()));
    auto local_seq = seq;
    auto remote_nid = GetNodeId();
    auto write_callback = [self, this, msg, cmdid, local_seq, remote_nid]() -> uint32_t {
        uint8_t negotiate_compress_type = GetCompressType();
        if (!remote_nid.empty() && mem_stat_) {
            mem_stat_->DecWriteMemory(remote_nid, msg->size());
        }
        channel_->DecreasesCount();
        auto seq = local_seq;
        std::unique_lock<std::mutex> lock(ss_crypto_mutex_);
        // CUBE_LOG_DEBUG("msg105 sessionid:%s writemessage ss_crypto_=%p size=%d cmdid=%d seq=%d",
        //     session_id_.value_.hex().substr(0, 8).c_str(), (void*)ss_crypto_.get(), msg->size(), cmdid, seq);
        if (msg->size() == 0) {
            CUBE_LOG_ERROR("sessionid:%s not allowed to send empty message", session_id_.value_.hex().substr(0, 8).c_str());
            return CubeErrorCode::kBadMessageEmpty;
        }

        auto compress_type = negotiate_compress_type;
        auto tcp_channel = std::dynamic_pointer_cast<TCPChannel>(channel_);
        std::shared_ptr<bytes> out = tcp_channel->Compress(msg, compress_type);
        if (!out) {
            out = msg;
            compress_type = CompressType::UNKNOWN_TYPE;
        }

        std::shared_ptr<bytes> en_msg = nullptr;

        // For debug:
        // add specified sequence number for all transport message so that it's easy to trace msg source and dest
        static std::atomic<uint32_t> seq_base(1000000);
        static int set_seq = 0;
        static int init = 0;
        if (init == 0) {
            char* p = getenv("CUBENET_MSG_SEQ_BASE");
            if (p != nullptr) {
                set_seq = 1;
                seq_base.store(atoi(p));
            }
            init = 1;
        }
        if (set_seq) {
            ++seq_base;
            seq = seq_base.load();
        }

        if (GetNetworkType() == NetworkType::kNOISETCP && IsEncryptType(cmdid) && IsHandshaked()) {
            if (set_seq) {
                CUBE_LOG_DEBUG("sessionid:%s msg101 noise mode ss_crypto_=%p IsHandshaked=%d size=%u compressed_size:%u cmdid=%d seq=%d",
                    session_id_.value_.hex().substr(0, 8).c_str(), (void*)ss_crypto_.get(), IsHandshaked(), msg->size(), out->size(), cmdid, seq);
            }
            if (IsHandshaked() && ss_crypto_) {
                // CUBE_LOG_DEBUG("msg101 do encrypt");
                en_msg = ss_crypto_->Encrypt(out);
                if (en_msg == nullptr) {
                    { // metrics
                        auto label = std::make_pair("type", "encrypt");
                        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_NOISE_ENCRYPT_DECRYPT_ERROR_NUM, label);
                    }
                    CUBE_LOG_ERROR("sessionid:%s noise encrypt failed ss_crypto_=%p size=%d cmdid=%d seq=%d",
                        session_id_.value_.hex().substr(0, 8).c_str(), (void*)ss_crypto_.get(), msg->size(), cmdid, seq);
                    return CubeErrorCode::kBadMessage;
                } else {
                    // //// for debug
                    // if (set_seq) {
                    if (true) {
                        std::stringstream ss;
                        std::stringstream ss_orig;
                        if (en_msg->size() < 300) {
                            for (auto i: *en_msg)  {
                                ss << static_cast<int>(i) << " ";
                            }
                        }
                        if (msg->size() < 300) {
                            for (auto i: *msg)  {
                                ss_orig << static_cast<int>(i) << " ";
                            }
                        }
                        CUBE_LOG_DEBUG("sessionid:%s noise encrypt ok ss_crypto_=%p size_orig=%d compressed_size:%u size=%d cmdid=%d seq=%d data=[%s] data_orig=[%s]",
                            session_id_.value_.hex().substr(0, 8).c_str(), (void*)ss_crypto_.get(), msg->size(), out->size(), en_msg->size(), cmdid, seq, ss.str().c_str(), ss_orig.str().c_str());
                    }
                }
            } else {
                CUBE_LOG_ERROR("sessionid:%s noise encrypt but handshake has not finished IsHandshaked=%d ss_crypto_=%p cmdid=%d seq=%d size=%d",
                    session_id_.value_.hex().substr(0, 8).c_str(), IsHandshaked(), (void*)ss_crypto_.get(), cmdid, seq, msg->size());
                return CubeErrorCode::kSessionNotOk;
            }
        } else {
            if (set_seq) {
                CUBE_LOG_DEBUG("sessionid:%s msg102 send plain message IsHandshaked=%d ss_crypto_=%p cmdid=%d seq=%d size=%d",
                    session_id_.value_.hex().substr(0, 8).c_str(), IsHandshaked(), (void*)ss_crypto_.get(), cmdid, seq, msg->size());
            }
            // not noise protocol, use compressed msg
            en_msg = out;
        } // end if (GetNetworkType() == NetworkType::kNOISETCP && IsEncryptType(cmdid) && IsHandshaked()) {

        { // metrics
            auto label = std::make_pair("msg_type", std::to_string(cmdid));
            CETINA_COUNTER_ADD_WITH_LABEL(K_CUBENET_OUTBOUND_SAVED_PKG_SIZE, (msg->size() - out->size()), label);
            auto compression_ratio = static_cast<double>(msg->size()) / (out->size());
            CETINA_GAUGE_SET(K_CUBENET_OUTBOUND_COMPRESSION_RATIO, compression_ratio);
            auto encrypt_ratio = static_cast<double>(out->size()) / (en_msg->size());
            CETINA_GAUGE_SET(K_CUBENET_OUTBOUND_NOISE_ENCRYPT_RATIO, encrypt_ratio);
        }

        CUBE_LOG_DEBUG("sessionid:%s msg102 write message IsHandshaked=%d ss_crypto_=%p cmdid=%d seq=%d size=%d",
                       session_id_.value_.hex().substr(0, 8).c_str(), IsHandshaked(), (void*)ss_crypto_.get(), cmdid, seq, en_msg->size());
        return channel_->Write(en_msg, cmdid, seq, compress_type);
    };

    do {
        if (remote_nid.empty() || !mem_stat_) {
            // post directlly
            break;
        }

        if (!mem_stat_->MemLimitFlag()) {
            // no memory limit, post directlly
            mem_stat_->IncWriteMemory(remote_nid, msg->size());
            break;
        }

        if (mem_stat_->GetChannelTotalWriteMemory(remote_nid) <= mem_stat_->min_one_channel_mem_limit_) {
            // not beyond channel memory limit
            mem_stat_->IncWriteMemory(remote_nid, msg->size());
            break;
        }

        if (mem_stat_->GetTotalWriteMemory() < mem_stat_->max_write_mem_limit_) {
            // not beyond total write memory
            mem_stat_->IncWriteMemory(remote_nid, msg->size());
            break;
        }

        // beyond memory limit, drop this message
        CETINA_COUNTER_ADD(K_CUBENET_TOTAL_DROP_MEMORY, msg->size());

        CUBE_LOG_ERROR("sessionid:%s will drop this message, size=%d cmdid=%d seq=%d, [memory_limit] total_write_memory:%llu beyond max_write_mem_limit:%llu",
            session_id_.value_.hex().substr(0, 8).c_str(), msg->size(), cmdid, seq, mem_stat_->GetTotalWriteMemory(), mem_stat_->max_write_mem_limit_);
        return CubeErrorCode::kNotEnoughWriteMemory;

    } while (0);

    channel_->Post(write_callback);
    return CubeErrorCode::kSuccess;
}

void Session::HandleRead(const system::error_code& error, const Packet& packet,
                         std::shared_ptr<NetEventHandler> handler) {
    CUBE_LOG_DEBUG("msg106 sessionid:%s handleread IsHandshaked=%d ss_crypto_=%p, size=%d, cmdid=%d, seq=%d, begin",
                session_id_.value_.hex().substr(0, 8).c_str(), IsHandshaked(), (void*)ss_crypto_.get(), packet.body_->size(), packet.cmdid_, packet.seq_);
    // for debug
    static int set_seq = 0;
    static int init = 0;
    if (init == 0) {
        char* p = getenv("CUBENET_MSG_SEQ_BASE");
        if (p != nullptr) {
            set_seq = 1;
        }
        init = 1;
    }
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_onerror_after_onhandshake")) {
        if (nullptr != getenv("cube_ut_after_handshake_flag")) {
            std::cerr << "get cube_ut_force_onerror_after_onhandshake, and get cube_ut_after_handshake_flag 1, will call OnError" << std::endl;
            handler->OnError(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())), error);
            return;
        }
    }
#endif


    if (error) {
        try {
            CUBE_LOG_ERROR("sessionid:%s handle read error %d, %s",
                           session_id_.value_.hex().substr(0, 8).c_str(), error.value(),
                           error.message().c_str());
        } catch (std::exception& e) {
            CUBE_LOG_ERROR("sessionid:%s handle read error %d",
                           session_id_.value_.hex().substr(0, 8).c_str(), error.value());
        }
        handler->OnError(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())), error);
    } else {
        auto tcp_channel = std::dynamic_pointer_cast<TCPChannel>(channel_);
        // UpdateLastActive();
        try {
            Packet final_packet;
            final_packet.cmdid_ = packet.cmdid_;
            final_packet.seq_ = packet.seq_;
            final_packet.version_ = packet.version_;
            final_packet.func_queue_end_time_ = packet.func_queue_end_time_;
            final_packet.send_packet_queue_end_time_ = packet.send_packet_queue_end_time_;
            final_packet.asio_handle_end_time_ = packet.asio_handle_end_time_;
            final_packet.compress_type_ = packet.compress_type_;
            uint32_t original_in_body_size = packet.body_->size();
            if (GetNetworkType() == NetworkType::kNOISETCP && IsEncryptType(packet.cmdid_) && IsHandshaked()) {
                if (set_seq) {
                    CUBE_LOG_DEBUG("sessionid:%s msg101 noise mode do decrypt handshaked=%d ss_crypto_=%p", session_id_.value_.hex().substr(0, 8).c_str(), IsHandshaked(), (void*)ss_crypto_.get());
                }
                if (IsHandshaked() && ss_crypto_) {
                    auto de_body = ss_crypto_->Decrypt(packet.body_);
                    if (!de_body) {
                        // decrypt failed
                        std::stringstream ss;
                        if (packet.body_->size() < 300) {
                            for (auto i: *(packet.body_))  {
                                ss << static_cast<int>(i) << " ";
                            }
                        }
                        {
                            auto label = std::make_pair("type", "decrypt");
                            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_NOISE_ENCRYPT_DECRYPT_ERROR_NUM, label);
                        }
                        CUBE_LOG_ERROR("sessionid:%s noise decrypt failed size=%d, cmdid=%d, seq=%d, will destroy this session. data=[%s]",
                                    session_id_.value_.hex().substr(0, 8).c_str(), packet.body_->size(), packet.cmdid_, packet.seq_, ss.str().c_str());
                        handler->OnError(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())), error);
                        return;
                    }

                    // need uncompress
                    std::shared_ptr<bytes> out  = tcp_channel->UnCompress(de_body, final_packet.compress_type_);
                    if (!out) {
                        out = de_body;
                    }
                    final_packet.body_ = out;

                    {  // monitor
                        auto label = std::make_pair("msg_type", std::to_string(packet.cmdid_));
                        CETINA_COUNTER_ADD_WITH_LABEL(K_CUBENET_INBOUND_SAVED_PKG_SIZE, (final_packet.body_->size() - de_body->size()), label);
                        auto uncompression_ratio = static_cast<double>(final_packet.body_->size()) / de_body->size();
                        CETINA_GAUGE_SET(K_CUBENET_INBOUND_COMPRESSION_RATIO, uncompression_ratio);
                        auto decrypt_ratio = static_cast<double>(de_body->size()) / (packet.body_->size());
                        CETINA_GAUGE_SET(K_CUBENET_INBOUND_NOISE_DECRYPT_RATIO, decrypt_ratio);
                    }

                    // decrypt ok
                    if (set_seq) {
                        CUBE_LOG_DEBUG("sessionid:%s noise decrypt ok size=%d, size_dec=%d uncompressed_size:%u cmdid=%d, seq=%d",
                            session_id_.value_.hex().substr(0, 8).c_str(), packet.body_->size(), de_body->size(), out->size(), packet.cmdid_, packet.seq_);
                    }

                } else {
                    // handshake not finished, should not run here
                    CUBE_LOG_ERROR("sessionid:%s noise decrypt but handshake has not finished IsHandshaked=%d ss_crypto_=%p cmdid=%d seq=%d",
                        session_id_.value_.hex().substr(0, 8).c_str(), IsHandshaked(), (void*)ss_crypto_.get(), packet.cmdid_, packet.seq_);
                    // handler->OnError(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())), error);
                }
            } else {
                // Plain msg
                std::shared_ptr<bytes> out  = tcp_channel->UnCompress(packet.body_, final_packet.compress_type_);
                if (!out) {
                    out = packet.body_;
                }
                final_packet.body_ = out;
                {  // monitor
                    auto label = std::make_pair("msg_type", std::to_string(packet.cmdid_));
                    CETINA_COUNTER_ADD_WITH_LABEL(K_CUBENET_INBOUND_SAVED_PKG_SIZE, (final_packet.body_->size() - original_in_body_size), label);
                    auto uncompression_ratio = static_cast<double>(final_packet.body_->size()) / original_in_body_size;
                    CETINA_GAUGE_SET(K_CUBENET_INBOUND_COMPRESSION_RATIO, uncompression_ratio);
                }

                if (set_seq) {
                    CUBE_LOG_DEBUG("msg203 sessionid:%s read plain message size=%u uncompressed_size:%u IsHandshaked=%d ss_crypto_=%p cmdid=%d seq=%d",
                        session_id_.value_.hex().substr(0, 8).c_str(), packet.body_->size(), out->size(), IsHandshaked(), (void*)ss_crypto_.get(), packet.cmdid_, packet.seq_);
                }
            } // end if (GetNetworkType() == NetworkType::kNOISETCP && IsEncryptType(packet.cmdid_) && IsHandshaked()) {



            handler->OnMessage(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())), final_packet);
            AsyncWaitRead(handler);
        } catch (const system::system_error& ec) {
            CUBE_LOG_ERROR("sessionid:%s handle read exception %d",
                           session_id_.value_.hex().substr(0, 8).c_str(), ec.code().value());
            handler->OnError(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())), error);
        }
    }
}

void Session::HandleError(const system::error_code& error, std::shared_ptr<NetEventHandler> handler) {
    if (error) {
        try {
            CUBE_LOG_ERROR("sessionid:%s handle error %d: %s", session_id_.value_.hex().substr(0, 8).c_str(), error.value(),
                  error.message().c_str());
        } catch (std::exception& e) {
            CUBE_LOG_ERROR("sessionid:%s handle error %d", session_id_.value_.hex().substr(0, 8).c_str(), error.value());
        }
        handler->OnError(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())), error);
    } else {
        CUBE_LOG_WARN("sessionid:%s handle result 0 and continue async wait error", session_id_.value_.hex().substr(0, 8).c_str());
        AsyncWaitError(handler);
    }
}

void Session::AsyncWaitMessage(std::shared_ptr<NetEventHandler> handler) {
    AsyncWaitRead(handler);
}

void Session::AsyncWaitRead(std::shared_ptr<NetEventHandler> handler) {
    std::shared_ptr<Session> self(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())));
    channel_->AsyncWaitRead([handler, self](const system::error_code& error, const Packet& packet) {
        self->HandleRead(error, packet, handler);
    });
}

void Session::AsyncWaitError(std::shared_ptr<NetEventHandler> handler) {
    std::shared_ptr<Session> self(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())));
    channel_->AsyncWaitError([handler, self](const system::error_code& error) { self->HandleError(error, handler); });
}

void Session::AsyncWaitPreHandShake(PreHandShakeWaitHandler handler) {
    std::shared_ptr<Session> self(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())));
    channel_->AsyncWaitRead(handler);
}

void Session::AsyncWaitHandShake(HandShakeWaitHandler handler) {
    std::shared_ptr<Session> self(std::dynamic_pointer_cast<Session>(std::dynamic_pointer_cast<Session>(shared_from_this())));
    channel_->AsyncWaitRead(handler);
}

void Session::Destroy() {
    CUBE_LOG_INFO("msg30050 session destroy sessionid:%s channelid:%llu channel_(%p) status: %u",
        session_id_.value_.hex().substr(0, 8).c_str(), channel_->GetId(), (void*)channel_.get(), (uint32_t)channel_->GetStatus());
    if (channel_ && channel_->GetStatus() != Channel::Status::DISCONNECTED) {
        try {
            CUBE_LOG_INFO("session destroy sessionid:%s channelid:%llu", session_id_.value_.hex().substr(0, 8).c_str(),
                           channel_->GetId());
            channel_->Disconnect();
        } catch (std::exception& error) {
            CUBE_LOG_WARN("msg3006 session destroy failed with exception sessionid:%s channelid:%llu exception: %s",
                session_id_.value_.hex().substr(0, 8).c_str(), channel_->GetId(), error.what());
        }
    } else {
        CUBE_LOG_WARN("msg3005 session destroy sessionid:%s channelid:%llu but channel_(%p) is null or status is not DISCONNECTED: %u",
            session_id_.value_.hex().substr(0, 8).c_str(), channel_->GetId(), (void*)channel_.get(), (uint32_t)channel_->GetStatus());
    }
}

bool Session::IsHandshaked() {
    return handshaked_.load();
}

void Session::SetHandshaked(bool shaked) {
    handshaked_.store(shaked);
}

const SessionId& Session::GetSessionId() {
    return session_id_;
}

bool Session::IsActive() {
    return channel_->type() == Channel::Type::CLIENT;
}

std::chrono::steady_clock::time_point Session::GetLastActive() {
    return last_active_;
}

void Session::UpdateLastActive() {
    {
        std::lock_guard<std::mutex> guard(mutex_);
        last_active_ = std::chrono::steady_clock::now();
    }
}

NetworkType Session::GetNetworkType() {
    return type_;
}

std::shared_ptr<Channel> Session::GetChannel() {
    return channel_;
}

void Session::SetSessionFlag(SessionFlag flag) {
    flag_ = flag;
}

SessionFlag Session::GetSessionFlag() {
    return flag_;
}

const std::string& Session::GetPubKey() {
    return pub_key_;
}

void Session::SetPubKey(const std::string& pub_key) {
    pub_key_ = pub_key;
}

const std::string& Session::GetNodeId() {
    return node_id_;
}

void Session::SetNodeId(const std::string& node_id) {
    node_id_ = node_id;
    channel_->SetNodeId(node_id);
}

void Session::SetNetworkId(uint64_t network_id) {
    network_id_ = network_id;
}

uint64_t Session::GetNetworkId() const {
    return network_id_;
}

void Session::SetRemoteSid(const std::string& rsid) {
    rsid_ = rsid;
}

const std::string& Session::GetRemoteSid() {
    return rsid_;
}

void Session::SetPriority(NetworkPriority priority) {
    std::unique_lock<std::mutex> lock(priority_mutex_);
    priority_ = priority;
    channel_->SetPriority(priority);
}

NetworkPriority Session::GetPriority() {
    std::unique_lock<std::mutex> lock(priority_mutex_);
    return priority_;
}

bool Session::SetMemoryStat(const MemoryStatPtr& mem_stat) {
    if (mem_stat_) {
        CUBE_LOG_WARN("Session set mem_stat failed, already setted");
        return false;
    }

    mem_stat_ = mem_stat;
    return true;
}

MemoryStatPtr Session::GetMemoryStat() const {
    return mem_stat_;
}

bool Session::PubkeyNidVerify(const std::string& pubkey, const std::string& nid) {
    return true;
}

}  // namespace cubenet
