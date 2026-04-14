/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_RSA_TYPES_HPP
#define CUBELIBP2P_CRYPTO_RSA_TYPES_HPP

#include <vector>

#include "include/cubenet/noise/common/crypto/common.hpp"

namespace cubelibp2p::crypto::rsa {
  /**
   * @brief Common types
   */
  using PrivateKey = std::vector<uint8_t>; /**< RSA private key */
  using PublicKey = std::vector<uint8_t>;  /**< RSA public key */
  using Signature = std::vector<uint8_t>;  /**< RSA signature of a message */
  using cubelibp2p::crypto::common::RSAKeyType;

  struct KeyPair {
    PrivateKey private_key; /**< RSA private key */
    PublicKey public_key;   /**< RSA public key */

    /**
     * @brief Comparing keypairs
     * @param other - second keypair to compare
     * @return true, if keypairs are equal
     */
    bool operator==(const KeyPair &other) {
      return other.private_key == private_key && other.public_key == public_key;
    }

    /**
     * @brief Comparing keypairs
     * @param other - second keypair to compare
     * @return true, if keypairs aren't equal
     */
    bool operator!=(const KeyPair &other) {
      return !operator==(other);
    }
  };
};  // namespace cubelibp2p::crypto::rsa

#endif  // CUBELIBP2P_CRYPTO_RSA_TYPES_HPP
