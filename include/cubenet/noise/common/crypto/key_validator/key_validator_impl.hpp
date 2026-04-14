/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_KEY_VALIDATOR_KEY_VALIDATOR_IMPL_HPP
#define CUBELIBP2P_CRYPTO_KEY_VALIDATOR_KEY_VALIDATOR_IMPL_HPP

#include <memory>

#include "include/cubenet/noise/common/crypto/crypto_provider.hpp"
#include "include/cubenet/noise/common/crypto/key_validator.hpp"

namespace cubelibp2p::crypto::validator {
  class KeyValidatorImpl : public KeyValidator {
   public:
    explicit KeyValidatorImpl(std::shared_ptr<CryptoProvider> crypto_provider);

    outcome::result<void> validate(const PrivateKey &key) const override;

    outcome::result<void> validate(const PublicKey &key) const override;

    outcome::result<void> validate(const KeyPair &keys) const override;

   private:
    outcome::result<void> validateRsa(const PrivateKey &key) const;
    outcome::result<void> validateRsa(const PublicKey &key) const;

    outcome::result<void> validateEd25519(const PrivateKey &key) const;
    outcome::result<void> validateEd25519(const PublicKey &key) const;

    outcome::result<void> validateSecp256k1(const PrivateKey &key) const;
    outcome::result<void> validateSecp256k1(const PublicKey &key) const;

    outcome::result<void> validateEcdsa(const PrivateKey &key) const;
    outcome::result<void> validateEcdsa(const PublicKey &key) const;

    std::shared_ptr<CryptoProvider> crypto_provider_;
  };
}  // namespace cubelibp2p::crypto::validator

#endif  // CUBELIBP2P_CRYPTO_KEY_VALIDATOR_KEY_VALIDATOR_IMPL_HPP
