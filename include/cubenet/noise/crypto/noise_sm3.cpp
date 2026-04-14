// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SM3_256_CPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SM3_256_CPP

#include "include/cubenet/noise/crypto/noise_sm3.h"

namespace cubelibp2p::security::noise {
std::string NoiseSM3HasherImpl::hashName() const {
    return "SM3";
}

std::shared_ptr<cubelibp2p::crypto::Hasher> NoiseSM3HasherImpl::hash() {
    return std::make_shared<cubelibp2p::crypto::Sm3_256>();
}

}  // namespace cubelibp2p::security::noise

#endif