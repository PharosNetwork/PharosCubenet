/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */
// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_LIBP2P_CRYPTO_KEY_HPP
#define CUBELIBP2P_LIBP2P_CRYPTO_KEY_HPP

#include <functional>

#include "include/cubenet/noise/common/types.h"
#include "include/cubenet/noise/common/outcome.h"

namespace cubelibp2p::crypto {

  using Buffer = cubelibp2p::common::ByteArray;

  struct Key {
    /**
     * Supported types of all keys
     */
    enum class Type {
      UNSPECIFIED = 100,
      RSA = 0,
      Ed25519 = 1,
      Secp256k1 = 2,
      ECDSA = 3
    };

    Type type = Type::UNSPECIFIED;  ///< key type
    std::vector<uint8_t> data{};    ///< key content
  };

  inline bool operator==(const Key &lhs, const Key &rhs) {
    return lhs.type == rhs.type && lhs.data == rhs.data;
  }

  inline bool operator!=(const Key &lhs, const Key &rhs) {
    return !(lhs == rhs);
  }

  struct PublicKey : public Key {};

  struct PrivateKey : public Key {};

  struct KeyPair {
    PublicKey publicKey;
    PrivateKey privateKey;
  };

  inline bool operator==(const KeyPair &a, const KeyPair &b) {
    return a.publicKey == b.publicKey && a.privateKey == b.privateKey;
  }

  /**
   * Result of ephemeral key generation
   */
  struct EphemeralKeyPair {
    Buffer ephemeral_public_key;
    std::function<outcome::result<Buffer>(Buffer)> shared_secret_generator;
  };

  /**
   * Type of the stretched key
   */
  struct StretchedKey {
    Buffer iv;
    Buffer cipher_key;
    Buffer mac_key;
  };

}  // namespace cubelibp2p::crypto

namespace std {
  template <>
  struct hash<cubelibp2p::crypto::Key> {
    size_t operator()(const cubelibp2p::crypto::Key &x) const;
  };

  template <>
  struct hash<cubelibp2p::crypto::PrivateKey> {
    size_t operator()(const cubelibp2p::crypto::PrivateKey &x) const;
  };

  template <>
  struct hash<cubelibp2p::crypto::PublicKey> {
    size_t operator()(const cubelibp2p::crypto::PublicKey &x) const;
  };

  template <>
  struct hash<cubelibp2p::crypto::KeyPair> {
    size_t operator()(const cubelibp2p::crypto::KeyPair &x) const;
  };
}  // namespace std

#endif  // CUBELIBP2P_LIBP2P_CRYPTO_KEY_HPP
