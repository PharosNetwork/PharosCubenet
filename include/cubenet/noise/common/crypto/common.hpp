/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_COMMON_HPP
#define CUBELIBP2P_CRYPTO_COMMON_HPP

#include <cstdint>
#include <functional>
#include <memory>

namespace cubelibp2p::crypto::common {
/**
 * @struct AesSecret provides key and iv for AES cipher
 * @tparam KeySize key size
 * @tparam IvSize iv size
 */
template <size_t key_size, size_t iv_size>
struct AesSecret {
    std::array<uint8_t, key_size> key;
    std::array<uint8_t, iv_size> iv;
};

const int Aes128KeySize = 16;
const int Aes256KeySize = 32;
const int AesIVSize = 16;

/**
 * Values for AES-128
 */
using Aes128Secret = AesSecret<Aes128KeySize, AesIVSize>;

/**
 * Values for AES-256
 */
using Aes256Secret = AesSecret<Aes256KeySize, AesIVSize>;

/**
 * Supported hash types
 */
enum class HashType {
    SHA256,
    SHA512,
    SM3_256
};

/**
 * Supported types of RSA keys
 */
enum class RSAKeyType {
    RSA1024,
    RSA2048,
    RSA4096
};

/**
 * Supported ECDH curves
 */
enum class CurveType {
    P256,
    P384,
    P521
};

/**
 * Supported cipher types
 */
enum class CipherType {
    AES128,
    AES256
};
}  // namespace cubelibp2p::crypto::common

#endif  // CUBELIBP2P_CRYPTO_COMMON_HPP
