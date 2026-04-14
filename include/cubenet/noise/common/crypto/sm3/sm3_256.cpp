// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <openssl/ec.h>
#include <openssl/err.h>
#include <openssl/evp.h>

#include <cstring>
#include "include/cubenet/noise/common/crypto/error.hpp"
#include "include/cubenet/noise/common/crypto/sm3/sm3_256.hpp"

namespace cubelibp2p::crypto {
Sm3_256::Sm3_256() {
    ctx_ = EVP_MD_CTX_new();

    initialized_ = (ctx_ != nullptr && 1 == EVP_DigestInit_ex(ctx_, EVP_sm3(), nullptr));
}

Sm3_256::~Sm3_256() {
    sinkCtx();
}

outcome::result<void> Sm3_256::write(gsl::span<const uint8_t> data) {
    if (not initialized_) {
        return HmacProviderError::FAILED_INITIALIZE_CONTEXT;
    }

    if (1 != EVP_DigestUpdate(ctx_, data.data(), data.size())) {
        return HmacProviderError::FAILED_UPDATE_DIGEST;
    }

    return outcome::success();
}

outcome::result<void> Sm3_256::digestOut(gsl::span<uint8_t> out) const {
    if (not initialized_) {
        return HmacProviderError::FAILED_INITIALIZE_CONTEXT;
    }
    if (out.size() != static_cast<size_t>(digestSize())) {
        return HmacProviderError::WRONG_DIGEST_SIZE;
    }

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (ctx == nullptr || 1 != EVP_MD_CTX_copy(ctx, ctx_)) {
        return HmacProviderError::FAILED_CREATE_CONTEXT;
    }

    unsigned int mdlen = 0;
    if (1 != EVP_DigestFinal_ex(ctx, out.data(), &mdlen)) {
        return HmacProviderError::FAILED_FINALIZE_DIGEST;
    }

    EVP_MD_CTX_free(ctx);
    return outcome::success();
}

outcome::result<void> Sm3_256::reset() {
    sinkCtx();

    ctx_ = EVP_MD_CTX_new();

    if (ctx_ == nullptr || 1 != EVP_DigestInit_ex(ctx_, EVP_sm3(), nullptr)) {
        return HmacProviderError::FAILED_INITIALIZE_CONTEXT;
    }
    initialized_ = true;
    return outcome::success();
}

size_t Sm3_256::digestSize() const {
    return EVP_MD_size(EVP_sm3());
}

size_t Sm3_256::blockSize() const {
    return EVP_MD_block_size(EVP_sm3());
}

void Sm3_256::sinkCtx() {
    if (initialized_) {
        cubelibp2p::common::Hash256 digest;
        unsigned int mdlen = 0;
        EVP_DigestFinal_ex(ctx_, digest.data(), &mdlen);
        memset(digest.data(), 0, digest.size());
        EVP_MD_CTX_free(ctx_);
        initialized_ = false;
    }
}

HashType Sm3_256::hashType() const {
    return HashType::SM3_256;
}

outcome::result<cubelibp2p::common::Hash256> sm3_256(gsl::span<const uint8_t> input) {
    Sm3_256 sm3;
    OUTCOME_TRY(sm3.write(input));
    outcome::result<cubelibp2p::common::Hash256> result{outcome::success()};
    OUTCOME_TRY(sm3.digestOut(result.value()));
    return result;
}

}  // namespace cubelibp2p::crypto