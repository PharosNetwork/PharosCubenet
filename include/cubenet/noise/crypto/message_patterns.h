/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_MESSAGE_PATTERNS_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_MESSAGE_PATTERNS_HPP

#include <string>
#include <vector>

namespace cubelibp2p::security::noise {

enum class MessagePattern : int {  // int required here
    S,
    E,
    DHEE,
    DHES,
    DHSE,
    DHSS,
    PSK  // no elements anymore
};

using MessagePatterns = std::vector<std::vector<MessagePattern>>;

struct HandshakePattern {
    std::string name;
    std::vector<MessagePattern> initiatorPreMessages;
    std::vector<MessagePattern> responderPreMessages;
    MessagePatterns messages;
};

using MP = MessagePattern;

const inline HandshakePattern handshakeXX{
    .name = "XX",
    .initiatorPreMessages = {},
    .responderPreMessages = {},
    .messages = {{MP::E}, {MP::E, MP::DHEE, MP::S, MP::DHES}, {MP::S, MP::DHSE}}};

}  // namespace cubelibp2p::security::noise

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_MESSAGE_PATTERNS_HPP
