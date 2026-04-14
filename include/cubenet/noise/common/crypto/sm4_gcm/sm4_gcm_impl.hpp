// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_SM4_GCM_IMPL_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_SM4_GCM_IMPL_HPP

#include <openssl/evp.h>

#include "include/cubenet/noise/common/crypto/sm4_gcm.hpp"

namespace cubelibp2p::crypto::sm4gcm {
class Sm4GcmImpl : public Sm4Gcm {
  public:
    explicit Sm4GcmImpl(Key key);

    outcome::result<ByteArray> encrypt(const Nonce& nonce,
                                       gsl::span<const uint8_t> plaintext,
                                       gsl::span<const uint8_t> aad) override;

    outcome::result<ByteArray> decrypt(const Nonce& nonce,
                                       gsl::span<const uint8_t> ciphertext,
                                       gsl::span<const uint8_t> aad) override;

    size_t reserve_cipher_size(size_t plain_size) override;
    outcome::result<size_t> encrypt(const Nonce& nonce,
                                    gsl::span<const uint8_t> plaintext,
                                    gsl::span<const uint8_t> aad,
                                    gsl::span<uint8_t> result) override;

    size_t reserve_plain_size(size_t cipher_size) override;
    outcome::result<size_t> decrypt(const Nonce& nonce,
                                    gsl::span<const uint8_t> ciphertext,
                                    gsl::span<const uint8_t> aad,
                                    gsl::span<uint8_t> result) override;

  private:
    const Key key_;
    const int block_size_;
};
}  // namespace cubelibp2p::crypto::sm4gcm

#endif
