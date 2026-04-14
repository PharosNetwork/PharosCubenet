/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/noise/crypto/noise_ccp1305.h"

namespace cubelibp2p::security::noise {

NoiseCCP1305Impl::NoiseCCP1305Impl(Key32 key)
        : ccp_{std::make_unique<crypto::chachapoly::ChaCha20Poly1305Impl>(key)} {}

outcome::result<ByteArray> NoiseCCP1305Impl::encrypt(gsl::span<const uint8_t> precompiled_out,
                                                     uint64_t nonce,
                                                     gsl::span<const uint8_t> plaintext,
                                                     gsl::span<const uint8_t> aad) {
    auto n = ccp_->uint64toNonce(nonce);
    OUTCOME_TRY(auto enc, ccp_->encrypt(n, plaintext, aad));
    auto res = spanToVec(precompiled_out);
    res.reserve(res.size() + enc.size());
    res.insert(res.end(), enc.begin(), enc.end());
    return res;
}

outcome::result<ByteArray> NoiseCCP1305Impl::decrypt(gsl::span<const uint8_t> precompiled_out,
                                                     uint64_t nonce,
                                                     gsl::span<const uint8_t> ciphertext,
                                                     gsl::span<const uint8_t> aad) {
    auto n = ccp_->uint64toNonce(nonce);
    OUTCOME_TRY(auto dec, ccp_->decrypt(n, ciphertext, aad));
    auto res = spanToVec(precompiled_out);
    res.reserve(res.size() + dec.size());
    res.insert(res.end(), dec.begin(), dec.end());
    return res;
}

outcome::result<ABuffer> NoiseCCP1305Impl::encrypt(uint64_t nonce,
                                                   gsl::span<const uint8_t> plaintext,
                                                   gsl::span<const uint8_t> aad) {
    auto result = ABuffer(ccp_->reserve_cipher_size(plaintext.size()));
    OUTCOME_TRY(auto cipher_size,
                ccp_->encrypt(ccp_->uint64toNonce(nonce),
                              plaintext,
                              aad,
                              gsl::span<uint8_t>(result.Data(), result.Size())));
    result.CutTail(cipher_size);
    return std::move(result);
}

outcome::result<ABuffer> NoiseCCP1305Impl::decrypt(uint64_t nonce,
                                                   gsl::span<const uint8_t> ciphertext,
                                                   gsl::span<const uint8_t> aad) {
    auto result = ABuffer(ccp_->reserve_plain_size(ciphertext.size()));
    OUTCOME_TRY(auto plain_size,
                ccp_->decrypt(ccp_->uint64toNonce(nonce),
                              ciphertext,
                              aad,
                              gsl::span<uint8_t>(result.Data(), result.Size())));
    result.CutTail(plain_size);
    return std::move(result);
}

std::shared_ptr<AEADCipher> NamedCCPImpl::cipher(Key32 key) {
    return std::make_shared<NoiseCCP1305Impl>(key);
}

std::string NamedCCPImpl::cipherName() const {
    return "ChaCha20Poly1305";
}
}  // namespace cubelibp2p::security::noise
