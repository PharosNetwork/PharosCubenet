// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_HPP

#include "include/cubenet/noise/common/types.h"

#include "include/cubenet/noise/common/crypto/key.hpp"

namespace cubelibp2p::security::noise {

struct HandshakeMessage {
    std::array<uint8_t, 32> nid_;  // node id is 32 bytes
    common::ByteArray pubkey_;    // node pk
    common::ByteArray sig_;    // signature of payload[prefix+remote_static_key]
    uint32_t priority_;
    uint64_t network_id_;
    common::ByteArray reserved1_;            // extra data
    common::ByteArray reserved2_;            // extra data
    common::ByteArray reserved3_;            // extra data
};
}  // namespace cubelibp2p::security::noise

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_HANDSHAKE_MESSAGE_HPP
