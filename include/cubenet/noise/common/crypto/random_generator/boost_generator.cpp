/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/noise/common/crypto/random_generator/boost_generator.hpp"

namespace cubelibp2p::crypto::random {

uint8_t BoostRandomGenerator::randomByte() {
    return distribution_(generator_);
}

std::vector<uint8_t> BoostRandomGenerator::randomBytes(size_t len) {
    std::vector<uint8_t> buffer(len, 0);
    for (size_t i = 0; i < len; ++i) {
        unsigned char byte = BoostRandomGenerator::randomByte();
        buffer[i] = byte;
    }
    return buffer;
}
}  // namespace cubelibp2p::crypto::random
