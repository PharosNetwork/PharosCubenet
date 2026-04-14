/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_RSA_PROVIDER_IMPL_HPP
#define CUBELIBP2P_CRYPTO_RSA_PROVIDER_IMPL_HPP

#include <memory>

#include <openssl/rsa.h>
#include "include/cubenet/noise/common/crypto/error.hpp"
#include "include/cubenet/noise/common/crypto/rsa_provider.hpp"

namespace cubelibp2p::crypto::rsa {

  /**
   * @class RSA provider implementation declaration
   */
  class RsaProviderImpl : public RsaProvider {
   public:
    outcome::result<KeyPair> generate(RSAKeyType rsa_bitness) const override;

    outcome::result<PublicKey> derive(
        const PrivateKey &private_key) const override;

    outcome::result<Signature> sign(
        gsl::span<const uint8_t> message,
        const PrivateKey &private_key) const override;

    outcome::result<bool> verify(gsl::span<const uint8_t> message,
                                 const Signature &signature,
                                 const PublicKey &key) const override;

   private:
    /**
     * @brief Convert key to OpenSSL type
     * @param input_key - public key bytes
     * @return Converted key or error code
     */
    static outcome::result<std::shared_ptr<X509_PUBKEY>> getPublicKeyFromBytes(
        const PublicKey &input_key);
  };
};  // namespace cubelibp2p::crypto::rsa

#endif  // CUBELIBP2P_CRYPTO_RSA_PROVIDER_IMPL_HPP
