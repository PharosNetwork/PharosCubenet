// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_MARSHALLER_IMPL_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_MARSHALLER_IMPL_HPP

#include <vector>

#include "include/cubenet/noise/handshake_message_marshaller.h"

namespace cubelibp2p::security::noise {
class HandshakeMessageMarshallerImpl : public HandshakeMessageMarshaller {
  public:
    virtual ~HandshakeMessageMarshallerImpl() = default;
    enum class Error {
        MESSAGE_SERIALIZING_ERROR = 1,
        MESSAGE_DESERIALIZING_ERROR,
    };

    outcome::result<common::ByteArray> marshal(const HandshakeMessage& msg, uint32_t spec_version = 0) const override;

    outcome::result<HandshakeMessage> unmarshal(gsl::span<const uint8_t> msg_bytes, uint32_t spec_version = 0) const override;
};
}  // namespace cubelibp2p::security::noise

OUTCOME_HPP_DECLARE_ERROR(cubelibp2p::security::noise, HandshakeMessageMarshallerImpl::Error);

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_MARSHALLER_IMPL_HPP
