// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_SM2_PROVIDER_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_SM2_PROVIDER_HPP

#include "include/cubenet/noise/common/outcome.h"

#include <array>
#include <gsl/span>
#include <vector>

namespace cubelibp2p::crypto::sm2 {
static const size_t kPrivateKeyLength = 121;
static const size_t kPublicKeyLength = 91;

using PrivateKey = std::array<uint8_t, kPrivateKeyLength>;
using PublicKey = std::array<uint8_t, kPublicKeyLength>;

using Signature = std::vector<uint8_t>;

struct KeyPair {
    PrivateKey private_key;
    PublicKey public_key;

    bool operator==(const KeyPair& other) {
        return private_key == other.private_key && public_key == other.public_key;
    }

    bool operator!=(const KeyPair& other) {
        return !operator==(other);
    }
};

class Sm2Provider {
  public:
    virtual ~Sm2Provider() = default;

    virtual outcome::result<KeyPair> generate() const = 0;

    virtual outcome::result<PublicKey> derive(const PrivateKey& private_key) const = 0;

    virtual outcome::result<std::vector<uint8_t>> dh(const PrivateKey& private_key,
                                                     const PublicKey& public_key) const = 0;
};

}  // namespace cubelibp2p::crypto::sm2

#endif