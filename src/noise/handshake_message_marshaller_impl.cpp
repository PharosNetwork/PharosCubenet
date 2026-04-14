// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/noise/handshake_message_marshaller_impl.h"

#include "include/cubenet/common/conversion.h"
#include "include/cubenet/log/logging.h"
#include "src/schema/cubenet.ssz.h"

OUTCOME_CPP_DEFINE_CATEGORY(cubelibp2p::security::noise, HandshakeMessageMarshallerImpl::Error, e) {
    using E = cubelibp2p::security::noise::HandshakeMessageMarshallerImpl::Error;
    std::string ret = "Unknow error";
    switch (e) {
        case E::MESSAGE_SERIALIZING_ERROR: {
            ret = "Unable to serialize handshake payload message to protobuf";
            break;
        }
        case E::MESSAGE_DESERIALIZING_ERROR: {
            ret = "Unable to deserialize handshake payload message from protobuf";
            break;
        }
        default: {
            break;
        }
    }
    return ret;
}

namespace cubelibp2p::security::noise {

outcome::result<common::ByteArray> HandshakeMessageMarshallerImpl::marshal(
    const HandshakeMessage& msg, uint32_t spec_version) const {
    cubenet::types::NoiseHandshakePayload proto_msg;

    std::string nid_str(msg.nid_.begin(), msg.nid_.end());
    proto_msg.nid = std::move(nid_str);
    std::string pubkey_str(reinterpret_cast<const char*>(msg.pubkey_.data()), msg.pubkey_.size());
    proto_msg.pubkey = std::move(pubkey_str);
    std::string sig_str(reinterpret_cast<const char*>(msg.sig_.data()), msg.sig_.size());
    proto_msg.sig = std::move(sig_str);
    proto_msg.priority = msg.priority_;
    proto_msg.network_id = msg.network_id_;
    std::string reserved1_str(reinterpret_cast<const char*>(msg.reserved1_.data()), msg.reserved1_.size());
    proto_msg.reserved1 = std::move(reserved1_str);
    std::string reserved2_str(reinterpret_cast<const char*>(msg.reserved2_.data()), msg.reserved2_.size());
    proto_msg.reserved2 = std::move(reserved2_str);
    std::string reserved3_str(reinterpret_cast<const char*>(msg.reserved3_.data()), msg.reserved3_.size());
    proto_msg.reserved3 = std::move(reserved3_str);

    size_t pack_size = ssz::SSZObjectView<cubenet::types::NoiseHandshakePayload>::PackedSize(proto_msg, spec_version);

    std::vector<uint8_t> out_msg(pack_size);
    ssz::SSZObjectView<cubenet::types::NoiseHandshakePayload> view{ssz::Buffer{out_msg.data(), out_msg.size()}};
    auto error = view.Pack(proto_msg, spec_version);
    if (error != ssz::SSZError::OK) {
        return Error::MESSAGE_SERIALIZING_ERROR;
    }
    return out_msg;
}

outcome::result<HandshakeMessage> HandshakeMessageMarshallerImpl::unmarshal(
    gsl::span<const uint8_t> msg_bytes, uint32_t spec_version) const {
    cubenet::types::NoiseHandshakePayload proto_msg;
    auto error = ssz::SSZObjectView<cubenet::types::NoiseHandshakePayload>(
    ssz::Buffer{const_cast<uint8_t*>(msg_bytes.data()), msg_bytes.size()}).Unpack(proto_msg, spec_version);
    if (error != ssz::SSZError::OK) {
        return Error::MESSAGE_DESERIALIZING_ERROR;
    }
    HandshakeMessage shake_msg;

    // Security fix: validate nid length before copying to prevent buffer overflow
    // nid must be exactly 32 bytes as defined in handshake_message.h
    const auto& nid_data = proto_msg.nid.Acquire();
    if (nid_data.size() != shake_msg.nid_.size()) {
        CUBE_LOG_ERROR("Invalid nid length: expected %zu, got %zu",
                       shake_msg.nid_.size(), nid_data.size());
        return Error::MESSAGE_DESERIALIZING_ERROR;
    }
    std::copy(nid_data.begin(), nid_data.end(), shake_msg.nid_.begin());

    shake_msg.pubkey_ = {proto_msg.pubkey.Acquire().begin(), proto_msg.pubkey.Acquire().end()};
    shake_msg.sig_ = {proto_msg.sig.Acquire().begin(), proto_msg.sig.Acquire().end()};
    shake_msg.priority_ = proto_msg.priority;
    shake_msg.network_id_ = proto_msg.network_id;
    shake_msg.reserved1_ = {proto_msg.reserved1.Acquire().begin(), proto_msg.reserved1.Acquire().end()};
    shake_msg.reserved2_ = {proto_msg.reserved2.Acquire().begin(), proto_msg.reserved2.Acquire().end()};
    shake_msg.reserved3_ = {proto_msg.reserved3.Acquire().begin(), proto_msg.reserved3.Acquire().end()};
    return shake_msg;
}

}  // namespace cubelibp2p::security::noise
