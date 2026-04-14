/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <gsl/util>
#include "include/cubenet/noise/common/crypto/chachapoly/chachapoly_impl.hpp"
#include "include/cubenet/noise/common/crypto/common_functions.hpp"
#include "include/cubenet/noise/common/crypto/error.hpp"

namespace {
const int kTAG_SIZE = 16;
}

namespace cubelibp2p::crypto::chachapoly {

#define IF1(expr, err, result) \
    if (1 != (expr)) {         \
        return (result);       \
    }

ChaCha20Poly1305Impl::ChaCha20Poly1305Impl(Key key)
        : key_{key},
          cipher_{EVP_chacha20_poly1305()},
          block_size_{EVP_CIPHER_block_size(cipher_)} {}

outcome::result<ByteArray> ChaCha20Poly1305Impl::encrypt(const Nonce& nonce,
                                                         gsl::span<const uint8_t> plaintext,
                                                         gsl::span<const uint8_t> aad) {
    std::vector<uint8_t> result(reserve_cipher_size(plaintext.size()), 0u);

    OUTCOME_TRY(auto cipher_size, encrypt(nonce, plaintext, aad, gsl::span<uint8_t>(result)));
    // remove the last block_size bytes if those were not used
    result.resize(cipher_size);
    return result;
}

outcome::result<ByteArray> ChaCha20Poly1305Impl::decrypt(const Nonce& nonce,
                                                         gsl::span<const uint8_t> ciphertext,
                                                         gsl::span<const uint8_t> aad) {
    std::vector<uint8_t> result(reserve_plain_size(ciphertext.size()), 0u);

    OUTCOME_TRY(auto plain_size, decrypt(nonce, ciphertext, aad, gsl::span<uint8_t>(result)));
    // remove the last block_size bytes if those were not used
    result.resize(plain_size);
    return result;
}

size_t ChaCha20Poly1305Impl::reserve_cipher_size(size_t plaintext_size) {
    // just reserving the space, possibly without actual memory allocation:
    // ciphertext length equals to plaintext length
    // one block size for EncryptFinal_ex (usually not required)
    // 16 bytes for the tag
    return plaintext_size + block_size_ + kTAG_SIZE;
}

outcome::result<size_t> ChaCha20Poly1305Impl::encrypt(const Nonce& nonce,
                                                      gsl::span<const uint8_t> plaintext,
                                                      gsl::span<const uint8_t> aad,
                                                      gsl::span<uint8_t> result) {
    const auto init_failure = OpenSslError::FAILED_INITIALIZE_OPERATION;
    auto* ctx = EVP_CIPHER_CTX_new();
    if (nullptr == ctx) {
        return OpenSslError::FAILED_INITIALIZE_CONTEXT;
    }
    auto free_ctx = gsl::finally([ctx] {
        EVP_CIPHER_CTX_free(ctx);
    });

    IF1(EVP_EncryptInit_ex(ctx, cipher_, nullptr, nullptr, nullptr),
        "Failed to initialize EVP encryption.",
        init_failure)

    IF1(EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, 12, nullptr),
        "Cannot set AEAD initialization vector length.",
        init_failure)

    IF1(EVP_EncryptInit_ex(ctx, nullptr, nullptr, key_.data(), nonce.data()),
        "Cannot finalize init of encryption engine.",
        init_failure)

    int len{0};
    IF1(EVP_EncryptUpdate(ctx, nullptr, &len, nullptr, plaintext.size()),
        "Failed to calculate cipher text length.",
        OpenSslError::FAILED_ENCRYPT_UPDATE)

    if (not aad.empty()) {
        IF1(EVP_EncryptUpdate(ctx, nullptr, &len, aad.data(), aad.size()),
            "Failed to apply additional authentication data during encryption.",
            OpenSslError::FAILED_ENCRYPT_UPDATE)
    }

    IF1(EVP_EncryptUpdate(ctx, result.data(), &len, plaintext.data(), plaintext.size()),
        "Plaintext encryption failed.",
        OpenSslError::FAILED_ENCRYPT_UPDATE)
    int ciphertext_len = len;  // without tag size
    IF1(EVP_EncryptFinal_ex(ctx, result.data() + len, &len),
        "Unable to finalize encryption.",
        OpenSslError::FAILED_ENCRYPT_FINALIZE)

    ciphertext_len += len;
    IF1(EVP_CIPHER_CTX_ctrl(ctx,
                            EVP_CTRL_AEAD_GET_TAG,
                            kTAG_SIZE,
                            result.data() + ciphertext_len),  // NOLINT
        "Failed to write tag.",
        OpenSslError::FAILED_ENCRYPT_FINALIZE)

    return ciphertext_len + kTAG_SIZE;
}

size_t ChaCha20Poly1305Impl::reserve_plain_size(size_t cipher_size) {
    // plain text should take less bytes than cipher text,
    // at least it would not contain tag-length bytes (16).
    // single block size for the case when len(in) == len(out)
    return cipher_size + block_size_;
}

outcome::result<size_t> ChaCha20Poly1305Impl::decrypt(const Nonce& nonce,
                                                      gsl::span<const uint8_t> ciphertext,
                                                      gsl::span<const uint8_t> aad,
                                                      gsl::span<uint8_t> result) {
    auto* ctx = EVP_CIPHER_CTX_new();
    auto free_ctx = gsl::finally([ctx] {
        EVP_CIPHER_CTX_free(ctx);
    });

    IF1(EVP_DecryptInit_ex(ctx, cipher_, nullptr, nullptr, nullptr),
        "Failed to initialize decryption engine.",
        OpenSslError::FAILED_INITIALIZE_OPERATION)

    IF1(EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, 12, nullptr),
        "Cannot set AEAD initialization vector length.",
        OpenSslError::FAILED_INITIALIZE_OPERATION)

    IF1(EVP_CIPHER_CTX_ctrl(ctx,
                            EVP_CTRL_AEAD_SET_TAG,
                            kTAG_SIZE,
                            (uint8_t*)ciphertext.data() + ciphertext.size() - kTAG_SIZE),  // NOLINT
        "Failed to specify buffer for further tag reading.",
        OpenSslError::FAILED_DECRYPT_UPDATE)

    IF1(EVP_DecryptInit_ex(ctx, nullptr, nullptr, key_.data(), nonce.data()),
        "Cannot finalize init of decryption engine.",
        OpenSslError::FAILED_INITIALIZE_OPERATION)

    int len{0};
    if (not aad.empty()) {
        IF1(EVP_DecryptUpdate(ctx, nullptr, &len, aad.data(), aad.size()),
            "Failed to apply additional authentication data during decryption.",
            OpenSslError::FAILED_DECRYPT_UPDATE)
    }

    IF1(EVP_DecryptUpdate(ctx,
                          result.data(),
                          &len,
                          ciphertext.data(),
                          ciphertext.size() - kTAG_SIZE),
        "Ciphertext decryption failed.",
        OpenSslError::FAILED_DECRYPT_UPDATE)

    IF1(EVP_DecryptFinal_ex(ctx, result.data() + len, &len),
        "Failed to finalize decryption.",
        OpenSslError::FAILED_DECRYPT_FINALIZE);

    return ciphertext.size() - kTAG_SIZE;
}

}  // namespace cubelibp2p::crypto::chachapoly
