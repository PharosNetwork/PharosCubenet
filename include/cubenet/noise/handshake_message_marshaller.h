// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_MARSHALLER_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_MARSHALLER_HPP

#include <tuple>

#include <gsl/span>

#include "include/cubenet/noise/common/outcome.h"
#include "include/cubenet/noise/handshake_message.h"

namespace cubelibp2p::security::noise {

/**
 * Serializes and deserializes ssz NoiseHandshakePayload message in Noise protocol
 */
class HandshakeMessageMarshaller {
  public:
    virtual ~HandshakeMessageMarshaller() = default;

    /**
     * @param msg handy handshake message to be serialized
     * @return a byte array with ssz representation of the message
     */
    virtual outcome::result<common::ByteArray> marshal(const HandshakeMessage& msg, uint32_t spec_version = 0) const = 0;

    /**
     * @param msg_bytes of ssz representation of the message
     * @return deserialized handy handshake message
     */
    virtual outcome::result<HandshakeMessage> unmarshal(
        gsl::span<const uint8_t> msg_bytes, uint32_t spec_version = 0) const = 0;
};
}  // namespace cubelibp2p::security::noise

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_MARSHALLER_HPP
