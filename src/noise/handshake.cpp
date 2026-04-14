// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/noise/handshake.h"

#include <memory>

#include <boost/system/error_code.hpp>

#include "include/cubenet/noise/common/byteutil.h"
#include "include/cubenet/noise/crypto/noise_crypto.h"
#include "include/cubenet/noise/crypto/state.h"
#include "include/cubenet/noise/handshake_message.h"

#include "include/cubenet/common/cubenet_buffer.h"
#include "include/cubenet/common/conversion.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/net_event_handler.h"
#include "include/cubenet/network/session.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/network/packet.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "src/crypto/mycrypto.h"
#include "pamir/cetina/cetina.h"

#ifndef UNIQUE_NAME
#define UNIQUE_NAME(base) base##__LINE__
#endif  // UNIQUE_NAME

// Fixed version (removed all redundant parentheses, cleaner and more modern)
#define IO_OUTCOME_TRY_NAME(var, val, res, cb) \
    auto&& var = res;                          \
    if (var.has_error()) {                     \
        cb(var.error());                       \
        return;                                \
    }                                          \
    auto&& val = var.value();

// Outer macro remains unchanged
#define IO_OUTCOME_TRY(name, res, cb) \
    IO_OUTCOME_TRY_NAME(UNIQUE_NAME(name), name, res, cb)

using cubenet::ABuffer;
using cubenet::toHex;

namespace cubelibp2p::basic {

PacketReadWriter::PacketReadWriter(std::shared_ptr<cubenet::Session> session) : session_(session) {}

PacketReadWriter::~PacketReadWriter() {}

void PacketReadWriter::read(ReadWriter::ReadCallbackFunc cb) {
    session_->AsyncWaitHandShake(
        [cb{std::move(cb)}](const std::error_code& error,
                            const cubenet::Packet& packet) {
            if (error) {
                cb(std::errc::io_error);
            } else {
                cb(std::make_shared<std::vector<uint8_t>>(packet.body_->begin(),
                                                          packet.body_->end()));
            }
        });
}

void PacketReadWriter::write(gsl::span<const uint8_t> buffer, ReadWriter::WriteCallbackFunc cb) {
    ABuffer buf = ABuffer::DeepCopy(buffer.data(), buffer.size());
    cubenet::Packet packet;
    packet.body_ = std::make_shared<cubenet::bytes>(buf.Begin(), buf.End());
    auto ret = session_->WriteMessage(packet.body_, cubenet::MessageType::kNoiseHandshake);
    if (ret) {
        cb(std::errc::io_error);
    } else {
        cb(packet.body_->size());
    }
}

MySigner::MySigner(cubenet::mycrypto::Keypair keypair) : keypair_{keypair} {}

ByteArray MySigner::pubkey() {
    cubenet::bytes pk;
    keypair_.GetPublicKey(pk);
    return ByteArray(pk.begin(), pk.end());
}

// note convert mycrypto Status error
outcome::result<ByteArray> MySigner::sign(gsl::span<const uint8_t> message) {
    auto signer = cubenet::mycrypto::Utils::CreateSigner(keypair_);
    if (!signer) {
        return std::errc::bad_message;
    }
    cubenet::bytes sig;
    auto ret = signer->Sign(
        cubenet::mycrypto::Digester::Digest(
            std::string(reinterpret_cast<const char*>(message.data()), message.size())).asBytes(),
        sig);

    if (ret.ok()) {
        return ByteArray(sig.begin(), sig.end());
    } else {
        return std::errc::bad_message;
    }
}

outcome::result<bool> MySigner::verify(gsl::span<const uint8_t> message,
                                       const ByteArray& signature,
                                       const ByteArray& pubkey) {
    auto ret = cubenet::mycrypto::Utils::DecodeVerify(
        cubenet::bytes(pubkey.begin(), pubkey.end()),
        cubenet::bytes(signature.begin(), signature.end()),
        cubenet::mycrypto::Digester::Digest(
            std::string(reinterpret_cast<const char*>(message.data()), message.size())).asBytes());
    if (ret.ok()) {
        return true;
    } else {
        CUBE_LOG_ERROR("DecodeVerify Error!");
        return false;
    }
}

NoiseCrypto::NoiseCrypto(std::shared_ptr<security::noise::CipherState> enc,
                         std::shared_ptr<security::noise::CipherState> dec)
        : enc_{enc}, dec_{dec} {}

std::shared_ptr<cubenet::bytes> NoiseCrypto::Encrypt(std::shared_ptr<cubenet::bytes> buffer) {
    auto ret = enc_->encrypt(gsl::span(buffer->data(), buffer->size()), {});
    if (ret.has_error()) {
        return nullptr;
    } else {
        return std::make_shared<cubenet::bytes>(ret.value().Begin(), ret.value().End());
    }
}

std::shared_ptr<cubenet::bytes> NoiseCrypto::Decrypt(std::shared_ptr<cubenet::bytes> buffer) {
    auto ret = dec_->decrypt(gsl::span(buffer->data(), buffer->size()), {});
    if (ret.has_error()) {
        return {};
    } else {
        return std::make_shared<cubenet::bytes>(ret.value().Begin(), ret.value().End());
    }
}

}  // namespace cubelibp2p::basic

namespace cubelibp2p::security::noise {

namespace {
template <typename T>
void unused(T&&) {}
}  // namespace

std::shared_ptr<CipherSuite> defaultCipherSuite() {
    auto dh = std::make_shared<NoiseX25519DiffieHellmanImpl>();
    auto hash = std::make_shared<NoiseSHA256HasherImpl>();
    auto cipher = std::make_shared<NamedCCPImpl>();
    return std::make_shared<CipherSuiteImpl>(std::move(dh), std::move(hash), std::move(cipher));
}

std::shared_ptr<CipherSuite> getCipherSuiteByName(const std::string& suite_name) {
    auto cipher_names = cubenet::Split(suite_name, '_');
    // name of cipher suite should be divided to three part
    if (cipher_names.size() != 3) {
        CUBE_LOG_ERROR("noise Failed to generate cipher suite. Invalid Cipher suite name: %s",
                   suite_name.c_str());
        return nullptr;
    }

    auto dh = NoiseCryptoManager::GetDh(cipher_names[0]);
    if (!dh) {
        CUBE_LOG_ERROR("noise Failed to generate dh impl: %d", dh.error());
        return nullptr;
    }

    auto cipher = NoiseCryptoManager::GetAEAD(cipher_names[1]);
    if (!cipher) {
        CUBE_LOG_ERROR("noise Failed to generate aead cipher impl: %d", cipher.error());
        return nullptr;
    }

    auto hash = NoiseCryptoManager::GetHasher(cipher_names[2]);
    if (!hash) {
        CUBE_LOG_ERROR("noise Failed to generate hash impl: %d", hash.error());
        return nullptr;
    }

    return std::make_shared<CipherSuiteImpl>(std::move(dh.value()),
                                             std::move(hash.value()),
                                             std::move(cipher.value()));
}

Handshake::Handshake(std::unique_ptr<basic::Signer> signer,
                     std::unique_ptr<HandshakeMessageMarshaller> noise_marshaller,
                     std::shared_ptr<cubenet::Session> session,
                     bool is_initiator,
                     std::shared_ptr<cubenet::NetEventHandler> handler,
                     const std::string& cipher_suite_name)
        : signer_(std::move(signer)),
          noise_marshaller_{std::move(noise_marshaller)},
          session_{session},
          initiator_{is_initiator},
          handler_{handler},
          cipher_suite_{getCipherSuiteByName(cipher_suite_name)},
          rw_{std::make_shared<basic::PacketReadWriter>(session_)},
          handshake_state_{std::make_unique<HandshakeState>()} {}

void Handshake::setCipherStates(std::shared_ptr<CipherState> cs1,
                                std::shared_ptr<CipherState> cs2) {
    if (initiator_) {
        enc_ = std::move(cs1);
        dec_ = std::move(cs2);
    } else {
        enc_ = std::move(cs2);
        dec_ = std::move(cs1);
    }
}

outcome::result<std::vector<uint8_t>> Handshake::generateHandshakePayload(
    const DHKey& keypair, const std::array<uint8_t, 32>& nid) {
    // for serverside, GetPriority() is invalid, clientside will not use this priority
    uint32_t priority = session_->GetPriority();
    const auto& prefix = kPayloadPrefix;
    const auto& pubkey = keypair.pub;
    std::vector<uint8_t> to_sign;
    to_sign.reserve(prefix.size() + pubkey.size());
    std::copy(prefix.begin(), prefix.end(), std::back_inserter(to_sign));
    std::copy(pubkey.begin(), pubkey.end(), std::back_inserter(to_sign));

    OUTCOME_TRY(auto sig, signer_->sign(to_sign));
    // add sessionid to extra data
    cubenet::bytes prefix_sid_reserved1{session_->GetSessionId().value_.begin(),
                                        session_->GetSessionId().value_.begin() + 4};
    cubenet::bytes verification_info_reserved2{verification_info_.begin(), verification_info_.end()};
    security::noise::HandshakeMessage payload{nid,
                                              signer_->pubkey(),
                                              std::move(sig),
                                              priority,
                                              network_id_,
                                              prefix_sid_reserved1,
                                              verification_info_reserved2};
    return noise_marshaller_->marshal(payload, session_->GetLowerSpecversion());
}

void Handshake::sendHandshakeMessage(gsl::span<const uint8_t> payload,
                                     basic::ReadWriter::WriteCallbackFunc cb) {
    auto begin = std::chrono::system_clock::now();
    IO_OUTCOME_TRY(write_result, handshake_state_->writeMessage({}, payload), cb);
    CUBE_LOG_INFO("handshake_stage writemessage taking % " PRIi64 " ms", cubenet::TimeTaking(begin));
    auto write_cb = [self{shared_from_this()}, cb{std::move(cb)}, wr{write_result}](
                        outcome::result<size_t> result) {
        IO_OUTCOME_TRY(bytes_written, result, cb);
        if (wr.cs1 and wr.cs2) {
            self->setCipherStates(wr.cs1, wr.cs2);
        }
        cb(bytes_written);
    };
    rw_->write(write_result.data, write_cb);
}

void Handshake::readHandshakeMessage(basic::ReadWriter::ReadCallbackFunc cb) {
    auto read_cb = [self{shared_from_this()}, cb{std::move(cb)}](auto result) {
        IO_OUTCOME_TRY(buffer, result, cb);
        auto begin = std::chrono::system_clock::now();
        IO_OUTCOME_TRY(rr, self->handshake_state_->readMessage({}, *buffer), cb);
        CUBE_LOG_INFO("handshake_stage readmessage taking % " PRIi64 " ms", cubenet::TimeTaking(begin));
        if (rr.cs1 and rr.cs2) {
            self->setCipherStates(rr.cs1, rr.cs2);
        }
        auto shared_data = std::make_shared<ByteArray>();
        shared_data->swap(rr.data);
        cb(std::move(shared_data));
    };
    rw_->read(read_cb);
}

outcome::result<void> Handshake::handleRemoteHandshakePayload(gsl::span<const uint8_t> payload) {
    OUTCOME_TRY(auto msg, noise_marshaller_->unmarshal(payload, session_->GetLowerSpecversion()));
    ByteArray to_verify;
    to_verify.reserve(kPayloadPrefix.size() + msg.pubkey_.size());
    std::copy(kPayloadPrefix.begin(), kPayloadPrefix.end(), std::back_inserter(to_verify));
    OUTCOME_TRY(auto remote_static_key, handshake_state_->remotePeerStaticPubkey());
    std::copy(remote_static_key.begin(), remote_static_key.end(), std::back_inserter(to_verify));
    OUTCOME_TRY(auto ret, signer_->verify(to_verify, msg.sig_, msg.pubkey_));
    if (not ret) {
        CUBE_LOG_ERROR("noise Remote peer's payload signature verification failed");
        return std::errc::owner_dead;
    }
    auto hnid = std::string(msg.nid_.begin(), msg.nid_.end());
    auto hpubkey = std::string(msg.pubkey_.begin(), msg.pubkey_.end());
    std::string rsid_ori{msg.reserved1_.begin(), msg.reserved1_.end()};
    std::string verification_info{msg.reserved2_.begin(), msg.reserved2_.end()};
    std::string rsid = cubenet::HexEncode(rsid_ori);


    if (!session_->PubkeyNidVerify(hpubkey, hnid)) {
        CUBE_LOG_ERROR("noise handshake message invalid, nid equal verify failed, nid:%s sessionid:%s",
            cubenet::HexEncode(hnid).c_str(),
            session_->GetSessionId().value_.hex().substr(0, 8).c_str());
        return std::errc::owner_dead;
    }

    if (!session_->GetNodeId().empty()) {
        // this is client side;
        // usually not happen
        if (session_->GetNodeId() != hnid) {
            CUBE_LOG_ERROR(
                "noise handshake message invalid, old_nid:%s not match new_nid:%s sessionid:%s",
                cubenet::HexEncode(session_->GetNodeId()).c_str(), cubenet::HexEncode(hnid).c_str(),
                session_->GetSessionId().value_.hex().substr(0, 8).c_str());
            return std::errc::permission_denied;
        }
    } else {
        session_->SetNodeId(hnid);
    }
    auto network_id = msg.network_id_;
    if ((network_id != 0) && (network_id != network_id_)) {
        CUBE_LOG_ERROR("noise handshake message invalid, remote network_id:%" PRIu64
                       " not equal local network_id:%" PRIu64 " sessionid:%s",
                       network_id, network_id_,
                       session_->GetSessionId().value_.hex().substr(0, 8).c_str());
        return std::errc::owner_dead;
    }

    if ((!verification_info.empty()) && (!verification_info_.empty())) {
        if (verification_info.size() < verification_info_.size()) {
            if (verification_info_.substr(0, verification_info.size()) != verification_info) {
                CUBE_LOG_ERROR(
                    "noise handshake message invalid, remote verification_info:%s is not substr of local verification_info:%s "
                    "sessionid:%s",
                    cubenet::HexEncode(verification_info).c_str(), cubenet::HexEncode(verification_info_).c_str(),
                    session_->GetSessionId().value_.hex().substr(0, 8).c_str());
                return std::errc::owner_dead;
            }
        } else {
            if (verification_info.substr(0, verification_info_.size()) != verification_info_) {
                CUBE_LOG_ERROR(
                    "noise handshake message invalid, remote verification_info:%s not contain substr of local verification_info:%s "
                    "sessionid:%s",
                    cubenet::HexEncode(verification_info).c_str(), cubenet::HexEncode(verification_info_).c_str(),
                    session_->GetSessionId().value_.hex().substr(0, 8).c_str());
                return std::errc::owner_dead;
            }
        }
    } else {
        CUBE_LOG_INFO(
            "noise handshake message remote verification_info:%s  local verification_info:%s "
            "sessionid:%s",
            cubenet::HexEncode(verification_info).c_str(), cubenet::HexEncode(verification_info_).c_str(),
            session_->GetSessionId().value_.hex().substr(0, 8).c_str());
    }

    session_->SetRemoteSid(rsid);
    session_->SetPubKey(hpubkey);
    if (!initiator_) {
        // server side
        session_->SetPriority(cubenet::NetworkPriority(msg.priority_));
    }
    return outcome::success();
}

outcome::result<void> Handshake::Run(const std::array<uint8_t, 32>& nid, uint64_t network_id, const std::string& verification_info) {
    network_id_ = network_id;
    verification_info_ = verification_info;
    nid_ = std::string(nid.begin(), nid.end());

    // generate local static key
    if (!cipher_suite_) {
        CUBE_LOG_ERROR("network_id:%" PRIu64 " nid:%s sessionid:%s noise msg101 error occured when begin Run(), invalid cipher_suite",
                       network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8));
        return Error::INVALID_CIPHER_SUITE;
    }

    OUTCOME_TRY(auto static_keypair, cipher_suite_->generate());
    HandshakeStateConfig config(cipher_suite_, handshakeXX, initiator_, static_keypair);
    OUTCOME_TRY(handshake_state_->init(std::move(config)));
    OUTCOME_TRY(auto payload, generateHandshakePayload(static_keypair, nid));
    /*
    const size_t dh25519_len = 32;
    const size_t poly1305_tag_size = 16;
    const size_t length_prefix_size = 2;
    size_t max_msg_size = 2 * dh25519_len + payload.size() + 2 * poly1305_tag_size;
    std::vector<uint8_t> buffer(max_msg_size + length_prefix_size);
    */

    auto begin = std::chrono::system_clock::now();
    if (initiator_) {
        //
        // Outgoing connection. Stage 0
        //
        CUBE_LOG_INFO("network_id:%" PRIu64 " nid:%s sessionid:%s noise Handshake on an outgoing connection. begin noise stage 0",
                      network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str());
        sendHandshakeMessage({}, [this, self{shared_from_this()}, payload{std::move(payload)}, begin](auto result) {
            IO_OUTCOME_TRY(bytes_written, result, self->hscb);
            if (0 == bytes_written) {
                CUBE_LOG_ERROR("network_id:%" PRIu64 " nid:%s sessionid:%s noise msg101 error occured after noise stage 0",
                               network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str());
                return self->hscb(std::errc::bad_message);
            }
            //
            // Outgoing connection. Stage 1
            //
            auto stage1_now = std::chrono::system_clock::now();
            CUBE_LOG_INFO("network_id:%" PRIu64 " nid:%s sessionid:%s noise outgoing connection. noise stage 1. 0-1 stage taking % " PRIi64 " ms",
               network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str(),
               cubenet::TimeTaking(begin));
            self->readHandshakeMessage([this, self, payload, begin, stage1_now](auto result) {
                IO_OUTCOME_TRY(bytes_read, result, self->hscb);
                auto handle_result =
                    self->handleRemoteHandshakePayload(*bytes_read);
                if (handle_result.has_error()) {
                    CUBE_LOG_ERROR("network_id:%" PRIu64 " nid:%s sessionid:%s noise msg101 error occured after noise stage 1.",
                                   network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str());
                    return self->hscb(handle_result.error());
                }
                //
                // Outgoing connection. Stage 2
                //
                auto stage2_now = std::chrono::system_clock::now();
                CUBE_LOG_INFO("network_id:%" PRIu64 " nid:%s sessionid:%s noise outgoing connection. noise stage 2. 1-2 stage taking % " PRIi64 " ms",
                              network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str(),
                              cubenet::TimeTaking(stage1_now));
                self->sendHandshakeMessage(payload,[this, self, to_write(payload.size()), begin, stage2_now](auto result) {
                    IO_OUTCOME_TRY(bytes_written, result, self->hscb);
                    unused(bytes_written);
                    CUBE_LOG_INFO("network_id:%" PRIu64 " nid:%s sessionid:%s noise outgoing connection. end noise stage 2. "
                                  "2-end stage taking % " PRIi64 " ms, 0-end total stage taking % " PRIi64 " ms",
                                  network_id_, cubenet::HexSubstr(nid_).c_str(),
                                  session_->GetSessionId().value_.hex().substr(0, 8).c_str(),
                                  cubenet::TimeTaking(stage2_now),
                                  cubenet::TimeTaking(begin));
                    self->hscb(true);
                }); // end self->sendHandshakeMessage
            }); // end self->readHandshakeMessage
        }); // end sendHandshakeMessage

    } else {

        //
        // Incoming connection. Stage 0
        //
        CUBE_LOG_INFO("network_id:%" PRIu64 " nid:%s sessionid:%s noise Handshake on an incoming connection. begin noise stage 0",
                      network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str());
        readHandshakeMessage([this, self{shared_from_this()}, payload{std::move(payload)}, begin](auto result) {
            IO_OUTCOME_TRY(plaintext, result, self->hscb);
            unused(plaintext);
            /*
             * Seems that plaintext has to be ignored here. Probably we have to
             * check later that it has zero length.
             */
            //
            // Incoming connection. Stage 1
            //
            auto stage1_now = std::chrono::system_clock::now();
            CUBE_LOG_INFO("network_id:%" PRIu64 " nid:%s sessionid:%s noise incoming connection. noise stage 1. 0-1 stage taking % " PRIi64 " ms",
               network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str(),
               cubenet::TimeTaking(begin));
            self->sendHandshakeMessage(payload, [this, self, to_write(payload.size()), begin, stage1_now](auto result) {
                IO_OUTCOME_TRY(bytes_written, result, self->hscb);
                unused(bytes_written);
                //
                // Incoming connection. Stage 2
                //
                auto stage2_now = std::chrono::system_clock::now();
                CUBE_LOG_INFO("network_id:%" PRIu64 " nid:%s sessionid:%s noise incoming connection. noise stage 2. 1-2 stage taking % " PRIi64 " ms",
                              network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str(),
                              cubenet::TimeTaking(stage1_now));
                self->readHandshakeMessage([this, self, begin, stage2_now](auto result) {
                    IO_OUTCOME_TRY(plaintext, result, self->hscb);
                    // may be need to check that plaintext is non empty
                    auto handle_result = self->handleRemoteHandshakePayload(*plaintext);
                    if (handle_result.has_error()) {
                        CUBE_LOG_ERROR("network_id:%" PRIu64 " nid:%s sessionid:%s noise msg101 error occured after noise stage 2",
                                       network_id_, cubenet::HexSubstr(nid_).c_str(), session_->GetSessionId().value_.hex().substr(0, 8).c_str());
                        self->hscb(handle_result.error());
                    }

                    CUBE_LOG_INFO("network_id:%" PRIu64 " nid:%s sessionid:%s noise incoming connection. end noise stage 2. "
                                  "2-end stage taking % " PRIi64 " ms, 0-end total stage taking % " PRIi64 " ms",
                                  network_id_, cubenet::HexSubstr(nid_).c_str(),
                                  session_->GetSessionId().value_.hex().substr(0, 8).c_str(),
                                  cubenet::TimeTaking(stage2_now),
                                  cubenet::TimeTaking(begin));
                    self->hscb(true);
                }); // end self->readHandshakeMessage
            }); // end self->sendHandshakeMessage
        }); // end readHandshakeMessage

    } //  end if (initiator_) {} else {}

    return outcome::success();
}

void Handshake::hscb(outcome::result<bool> secured) {
    if (secured.has_error()) {
        CUBE_LOG_ERROR("noise handshake failed, %s", secured.error().message().c_str());

        { // metrics
            CETINA_COUNTER_INC(K_CUBENET_NOISE_HANDSHAKE_FAILED_NUM);
        }
        boost::system::error_code error(secured.error().value(), boost::system::generic_category());
        return handler_->OnError(session_, error);
    }
    if (not secured.value()) {
        CUBE_LOG_ERROR("noise handshake failed for unknown reason");
        { // metrics
            CETINA_COUNTER_INC(K_CUBENET_NOISE_HANDSHAKE_FAILED_NUM);
        }
        boost::system::error_code error(secured.error().value(), boost::system::generic_category());
        return handler_->OnError(session_, error);
    }

    session_->SetCrypto(std::unique_ptr<cubenet::SessionCrypto>(
        dynamic_cast<cubenet::SessionCrypto*>(new cubelibp2p::basic::NoiseCrypto(enc_, dec_))));
    cubenet::Packet tmp_packet;
    CUBE_LOG_DEBUG("noise msg102 handshake done, call OnHandShake");
    handler_->OnHandShake(session_, tmp_packet);
}

}  // namespace cubelibp2p::security::noise
