/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_SECP256K1_PROVIDER_IMPL_HPP
#define CUBELIBP2P_CRYPTO_SECP256K1_PROVIDER_IMPL_HPP

#include <memory>

#include <openssl/ec.h>
#include "include/cubenet/noise/common/crypto/secp256k1_provider.hpp"

namespace cubelibp2p::crypto::secp256k1 {
  class Secp256k1ProviderImpl : public Secp256k1Provider {
   public:
    outcome::result<KeyPair> generate() const override;

    outcome::result<PublicKey> derive(const PrivateKey &key) const override;

    outcome::result<Signature> sign(gsl::span<const uint8_t> message,
                                    const PrivateKey &key) const override;

    outcome::result<bool> verify(gsl::span<const uint8_t> message,
                                 const Signature &signature,
                                 const PublicKey &key) const override;

   private:
    /**
     * @brief Convert secp256k1 private key bytes to OpenSSL EC_KEY structure
     * @param input - private key bytes
     * @return OpenSSL EC_KEY structure or error code
     */
    static outcome::result<std::shared_ptr<EC_KEY>> bytesToPrivateKey(
        const PrivateKey &input);

    /**
     * @brief Convert secp256k1 public key bytes to OpenSSL EC_KEY structure
     * @param input - private key bytes
     * @return OpenSSL EC_KEY structure or error code
     */
    static outcome::result<std::shared_ptr<EC_KEY>> bytesToPublicKey(
        const PublicKey &input);
  };
}  // namespace cubelibp2p::crypto::secp256k1

#endif  // CUBELIBP2P_CRYPTO_SECP256K1_PROVIDER_IMPL_HPP
