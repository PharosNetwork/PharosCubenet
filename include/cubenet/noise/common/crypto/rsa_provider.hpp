/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_RSA_PROVIDER_HPP
#define CUBELIBP2P_CRYPTO_RSA_PROVIDER_HPP

#include <gsl/span>
#include "include/cubenet/noise/common/crypto/rsa_types.hpp"
#include "include/cubenet/noise/common/outcome.h"

namespace cubelibp2p::crypto::rsa {

  /**
   * @class RSA provider interface
   */
  class RsaProvider {
   public:
    /**
     * @brief Generate private and public keys
     * @return RSA key pair or error code
     */
    virtual outcome::result<KeyPair> generate(RSAKeyType rsa_bitness) const = 0;

    /**
     * @brief Generate public key from private key
     * @param key - private key for deriving public key
     * @return Derived public key or error code
     */
    virtual outcome::result<PublicKey> derive(
        const PrivateKey &private_key) const = 0;

    /**
     * Sign a message using private key. Message digest calculated as SHA512
     * @param message - the source message as bytes sequence
     * @param private_key - private key bytes
     * @return signature as bytes sequence
     */
    virtual outcome::result<Signature> sign(
        gsl::span<const uint8_t> message,
        const PrivateKey &private_key) const = 0;

    /**
     * @brief Verify signature for a message
     * @param message - signed data
     * @param signature - target for verifying
     * @param key - key for signature verifying
     * @return Result of the verification or error code
     */
    virtual outcome::result<bool> verify(gsl::span<const uint8_t> message,
                                         const Signature &signature,
                                         const PublicKey &key) const = 0;

    virtual ~RsaProvider() = default;
  };
};  // namespace cubelibp2p::crypto::rsa

#endif  // CUBELIBP2P_CRYPTO_RSA_PROVIDER_HPP
