/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_ECDSA_PROVIDER_HPP
#define CUBELIBP2P_CRYPTO_ECDSA_PROVIDER_HPP

#include "include/cubenet/noise/common/outcome.h"

#include <gsl/span>
#include "include/cubenet/noise/common/crypto/ecdsa_types.hpp"

namespace cubelibp2p::crypto::ecdsa {
class EcdsaProvider {
  public:
    /**
     * @brief Generate private and public keys
     * @return ECDSA key pair or error code
     */
    virtual outcome::result<KeyPair> generate() const = 0;

    /**
     * @brief Generate ECDSA public key from private key
     * @param key - ECDSA private key
     * @return Generated public key or error code
     */
    virtual outcome::result<PublicKey> derive(const PrivateKey& key) const = 0;

    /**
     * @brief Create a signature for a message
     * @param message - data to signing
     * @param privateKey - key for signing
     * @return ECDSA signature or error code
     */
    virtual outcome::result<Signature> sign(gsl::span<const uint8_t> message,
                                            const PrivateKey& key) const = 0;

    /**
     * @brief Create a signature for already prehashed message
     * @param message - prehashed message aka digest
     * @param key - key for signing
     * @return a signature or an error
     */
    virtual outcome::result<Signature> signPrehashed(const PrehashedMessage& message,
                                                     const PrivateKey& key) const = 0;

    /**
     * @brief Verify signature for a message
     * @param message - signed data
     * @param signature - target for verifying
     * @param publicKey - key for signature verifying
     * @return Result of the verification or error code
     */
    virtual outcome::result<bool> verify(gsl::span<const uint8_t> message,
                                         const Signature& signature,
                                         const PublicKey& public_key) const = 0;

    /**
     * @brief Verify message signature
     * @param message - prehashed message aka digest
     * @param signature - signature to verify
     * @param public_key - a key to verify against
     * @return true - when signature matches, false - otherwise
     */
    virtual outcome::result<bool> verifyPrehashed(const PrehashedMessage& message,
                                                  const Signature& signature,
                                                  const PublicKey& public_key) const = 0;

    virtual outcome::result<std::vector<uint8_t>> dh(const PrivateKey& private_key,
                                                     const PublicKey& public_key) const = 0;

    virtual ~EcdsaProvider() = default;
};
};  // namespace cubelibp2p::crypto::ecdsa

#endif  // CUBELIBP2P_CRYPTO_ECDSA_PROVIDER_HPP
