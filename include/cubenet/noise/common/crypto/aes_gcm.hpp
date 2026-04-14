// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_AES_GCM_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_AES_GCM_HPP

#include "include/cubenet/noise/common/byteutil.h"
#include "include/cubenet/noise/common/outcome.h"
#include "include/cubenet/noise/common/types.h"

#include <array>
#include <gsl/span>
#include "include/cubenet/noise/common/crypto/common.hpp"

namespace cubelibp2p::crypto::aesgcm {
const int AES_GCM_NONCE_LENGTH = 12;
const int AES_GCM_AUTH_TAG_LENGTH = 16;
const int AES_GCM_KEY_LENGTH = 32;
using cubelibp2p::common::ByteArray;
using Key = std::array<uint8_t, AES_GCM_KEY_LENGTH>;
using Nonce = std::array<uint8_t, AES_GCM_NONCE_LENGTH>;

class AesGcm {
  public:
    virtual ~AesGcm() = default;

    virtual outcome::result<ByteArray> encrypt(const Nonce& nonce,
                                               gsl::span<const uint8_t> plaintext,
                                               gsl::span<const uint8_t> aad) = 0;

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

    inline Nonce uint64toNonce(uint64_t n) const {
        ByteArray result(4, 0);
        result.reserve(AES_GCM_NONCE_LENGTH);
        cubelibp2p::common::putUint64LE(result, n);
        Nonce nonce;
        std::copy_n(result.begin(), nonce.size(), nonce.begin());
        return nonce;
    }
};

}  // namespace cubelibp2p::crypto::aesgcm

#endif