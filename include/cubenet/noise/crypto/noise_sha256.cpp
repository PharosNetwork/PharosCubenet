/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_SRC_SECURITY_NOISE_CRYPTO_NOISE_SHA256_CPP
#define CUBELIBP2P_SRC_SECURITY_NOISE_CRYPTO_NOISE_SHA256_CPP

#include "include/cubenet/noise/crypto/noise_sha256.h"

namespace cubelibp2p::security::noise {

std::string NoiseSHA256HasherImpl::hashName() const {
    return "SHA256";
}

std::shared_ptr<cubelibp2p::crypto::Hasher> NoiseSHA256HasherImpl::hash() {
    return std::make_shared<cubelibp2p::crypto::Sha256>();
}

}  // namespace cubelibp2p::security::noise

#endif  // CUBELIBP2P_SRC_SECURITY_NOISE_CRYPTO_NOISE_SHA256_CPP
