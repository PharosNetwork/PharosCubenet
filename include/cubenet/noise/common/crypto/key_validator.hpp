/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_KEY_VALIDATOR_HPP
#define CUBELIBP2P_CRYPTO_KEY_VALIDATOR_HPP

#include "include/cubenet/noise/common/outcome.h"
#include "include/cubenet/noise/common/crypto/key.hpp"

namespace cubelibp2p::crypto::validator {

  class KeyValidator {
   public:
    virtual ~KeyValidator() = default;

    /**
     * @brief validates private key
     * @param key const reference to private key
     * @return success if key is valid and error otherwise
     */
    virtual outcome::result<void> validate(const PrivateKey &key) const = 0;

    /**
     * @brief validates public key
     * @param key const reference to public key
     * @return success if key is valid and error otherwise
     */
    virtual outcome::result<void> validate(const PublicKey &key) const = 0;

    /**
     * @brief validates pair of keys
     * @param keys const reference to pair of keys
     * @return success if key pair is valid and error otherwise
     */
    virtual outcome::result<void> validate(const KeyPair &keys) const = 0;
  };

}  // namespace cubelibp2p::crypto::validator

#endif  // CUBELIBP2P_CRYPTO_KEY_VALIDATOR_HPP
