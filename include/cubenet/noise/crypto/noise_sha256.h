/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SHA256_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SHA256_HPP

#include "include/cubenet/noise/crypto/interfaces.h"
#include "include/cubenet/noise/crypto/noise_crypto_manager.h"

#include "include/cubenet/noise/common/crypto/sha/sha256.hpp"

namespace cubelibp2p::security::noise {

class NoiseSHA256HasherImpl : public NamedHasher {
  public:
    std::shared_ptr<cubelibp2p::crypto::Hasher> hash() override;

    std::string hashName() const override;
};

REGISTER_HASH_ALGO(NoiseSHA256HasherImpl, "SHA256")

}  // namespace cubelibp2p::security::noise

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SHA256_HPP
