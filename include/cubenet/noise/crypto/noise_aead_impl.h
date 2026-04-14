// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_AEAD_IMPL_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_AEAD_IMPL_HPP

#include "include/cubenet/noise/crypto/interfaces.h"

#include "include/cubenet/noise/common/crypto/aes_gcm.hpp"
#include "include/cubenet/noise/common/crypto/sm4_gcm.hpp"

namespace cubelibp2p::security::noise {

template <class classname>
class NoiseAeadImpl : public AEADCipher {
  public:
    NoiseAeadImpl(Key32 key) : cipher_{std::make_unique<classname>(key)} {}

    outcome::result<ByteArray> encrypt(gsl::span<const uint8_t> precompiled_out,
                                       uint64_t nonce,
                                       gsl::span<const uint8_t> plaintext,
                                       gsl::span<const uint8_t> aad) override {
        auto n = cipher_->uint64toNonce(nonce);
        OUTCOME_TRY(auto enc, cipher_->encrypt(n, plaintext, aad));
        auto res = spanToVec(precompiled_out);
        res.reserve(res.size() + enc.size());
        res.insert(res.end(), enc.begin(), enc.end());
        return res;
    }

    outcome::result<ByteArray> decrypt(gsl::span<const uint8_t> precompiled_out,
                                       uint64_t nonce,
                                       gsl::span<const uint8_t> ciphertext,
                                       gsl::span<const uint8_t> aad) override {
        auto n = cipher_->uint64toNonce(nonce);
        OUTCOME_TRY(auto dec, cipher_->decrypt(n, ciphertext, aad));
        auto res = spanToVec(precompiled_out);
        res.reserve(res.size() + dec.size());
        res.insert(res.end(), dec.begin(), dec.end());
        return res;
    }

    outcome::result<ABuffer> encrypt(uint64_t nonce,
                                     gsl::span<const uint8_t> plaintext,
                                     gsl::span<const uint8_t> aad) override {
        auto result = ABuffer(cipher_->reserve_cipher_size(plaintext.size()));
        OUTCOME_TRY(auto cipher_size,
                    cipher_->encrypt(cipher_->uint64toNonce(nonce),
                                     plaintext,
                                     aad,
                                     gsl::span<uint8_t>(result.Data(), result.Size())));
        result.CutTail(cipher_size);
        return result;
    }

    outcome::result<ABuffer> decrypt(uint64_t nonce,
                                     gsl::span<const uint8_t> ciphertext,
                                     gsl::span<const uint8_t> aad) override {
        auto result = ABuffer(cipher_->reserve_plain_size(ciphertext.size()));
        OUTCOME_TRY(auto plain_size,
                    cipher_->decrypt(cipher_->uint64toNonce(nonce),
                                     ciphertext,
                                     aad,
                                     gsl::span<uint8_t>(result.Data(), result.Size())));
        result.CutTail(plain_size);
        return result;
    }

  private:
    std::unique_ptr<classname> cipher_;
};
}  // namespace cubelibp2p::security::noise

#endif