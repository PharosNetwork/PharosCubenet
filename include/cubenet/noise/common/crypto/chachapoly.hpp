/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_CHACHAPOLY_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_CHACHAPOLY_HPP

#include "include/cubenet/noise/common/byteutil.h"
#include "include/cubenet/noise/common/outcome.h"
#include "include/cubenet/noise/common/types.h"

#include <array>
#include <gsl/span>
#include "include/cubenet/noise/common/crypto/common.hpp"

namespace cubelibp2p::crypto::chachapoly {
using cubelibp2p::common::ByteArray;
const int CHACHAPOLY_NONCE_LENGTH = 12;
const int CHACHAPOLY_PRIVKEY_LENGTH = 32;
using Key = std::array<uint8_t, CHACHAPOLY_PRIVKEY_LENGTH>;
using Nonce = std::array<uint8_t, CHACHAPOLY_NONCE_LENGTH>;

class ChaCha20Poly1305 {
  public:
    virtual ~ChaCha20Poly1305() = default;

    /**
     * Does authenticated encryption with associated data (AEAD)
     * @param plaintext to cipher
     * @param nonce - custom specified nonce bytes
     * @param associated_data - data for message authentication
     * @return ciphertext bytes
     */
    virtual outcome::result<ByteArray> encrypt(const Nonce& nonce,
                                               gsl::span<const uint8_t> plaintext,
                                               gsl::span<const uint8_t> aad) = 0;

    /**
     * Does authenticated decryption with associated data (AEAD)
     * @param ciphertext bytes to decrypt
     * @param nonce - custom specified nonce bytes
     * @param associated_data - data for message authentication
     * @return plaintext bytes
     */
    virtual outcome::result<ByteArray> decrypt(const Nonce& nonce,
                                               gsl::span<const uint8_t> ciphertext,
                                               gsl::span<const uint8_t> aad) = 0;

    virtual size_t reserve_cipher_size(size_t plain_size) = 0;
    virtual outcome::result<size_t> encrypt(const Nonce& nonce,
                                            gsl::span<const uint8_t> plaintext,
                                            gsl::span<const uint8_t> aad,
                                            gsl::span<uint8_t> result) = 0;

    virtual size_t reserve_plain_size(size_t cipher_size) = 0;
    virtual outcome::result<size_t> decrypt(const Nonce& nonce,
                                            gsl::span<const uint8_t> ciphertext,
                                            gsl::span<const uint8_t> aad,
                                            gsl::span<uint8_t> result) = 0;

    /**
     * Convert 64-bit integer to 12-bit long byte sequence with four zero bytes
     * at the beginning
     * @param n - an integer to convert
     * @return - bytes vector
     */
    inline Nonce uint64toNonce(uint64_t n) const {
        ByteArray result(4, 0);
        result.reserve(12);
        cubelibp2p::common::putUint64LE(result, n);
        Nonce nonce;
        std::copy_n(result.begin(), nonce.size(), nonce.begin());
        return nonce;
    }
};

}  // namespace cubelibp2p::crypto::chachapoly

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_CHACHAPOLY_HPP
