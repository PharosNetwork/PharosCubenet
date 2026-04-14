// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <openssl/ec.h>
#include <openssl/err.h>
#include <openssl/evp.h>

#include <gsl/util>
#include "include/cubenet/noise/common/crypto/common_functions.hpp"
#include "include/cubenet/noise/common/crypto/error.hpp"
#include "include/cubenet/noise/common/crypto/sm4_gcm/sm4_gcm_impl.hpp"

namespace cubelibp2p::crypto::sm4gcm {

#define IF1(expr, err, result) \
    if (1 != (expr)) {         \
        return (result);       \
    }

Sm4GcmImpl::Sm4GcmImpl(Key key) : key_{key}, block_size_{EVP_CIPHER_block_size(EVP_sm4_gcm())} {}

outcome::result<ByteArray> Sm4GcmImpl::encrypt(const Nonce& nonce,
                                               gsl::span<const uint8_t> plaintext,
                                               gsl::span<const uint8_t> aad) {
    std::vector<uint8_t> result(reserve_cipher_size(plaintext.size()), 0u);

    OUTCOME_TRY(auto cipher_size, encrypt(nonce, plaintext, aad, gsl::span<uint8_t>(result)));
    result.resize(cipher_size);
    return result;
}

outcome::result<ByteArray> Sm4GcmImpl::decrypt(const Nonce& nonce,
                                               gsl::span<const uint8_t> ciphertext,
                                               gsl::span<const uint8_t> aad) {
    std::vector<uint8_t> result(reserve_plain_size(ciphertext.size()), 0u);

    OUTCOME_TRY(auto plain_size, decrypt(nonce, ciphertext, aad, gsl::span<uint8_t>(result)));
    result.resize(plain_size);
    return result;
}

size_t Sm4GcmImpl::reserve_cipher_size(size_t plain_size) {
    return plain_size + block_size_ + SM4_GCM_AUTH_TAG_LENGTH;
}

outcome::result<size_t> Sm4GcmImpl::encrypt(const Nonce& nonce,
                                            gsl::span<const uint8_t> plaintext,
                                            gsl::span<const uint8_t> aad,
                                            gsl::span<uint8_t> result) {
    auto* ctx = EVP_CIPHER_CTX_new();
    if (ctx == nullptr) {
        return OpenSslError::FAILED_INITIALIZE_CONTEXT;
    }
    auto free_ctx = gsl::finally([ctx] {
        EVP_CIPHER_CTX_free(ctx);
    });
    int len{0};
    int ciphertext_len{0};

    IF1(EVP_EncryptInit_ex(ctx, EVP_sm4_gcm(), nullptr, key_.data(), nonce.data()),
        "Failed to initialize EVP encryption",
        OpenSslError::FAILED_INITIALIZE_OPERATION);

    IF1(EVP_EncryptUpdate(ctx, nullptr, &len, aad.data(), aad.size()),
        "Failed to apply additional authentication data",
        OpenSslError::FAILED_ENCRYPT_UPDATE);

    IF1(EVP_EncryptUpdate(ctx, result.data(), &len, plaintext.data(), plaintext.size()),
        "Failed to encryption plaintext",
        OpenSslError::FAILED_ENCRYPT_UPDATE);
    ciphertext_len = len;

    IF1(EVP_EncryptFinal_ex(ctx, result.data() + len, &len),
        "Failed to finalize encryption ",
        OpenSslError::FAILED_ENCRYPT_FINALIZE);
    ciphertext_len += len;

    IF1(EVP_CIPHER_CTX_ctrl(ctx,
                            EVP_CTRL_GCM_GET_TAG,
                            SM4_GCM_AUTH_TAG_LENGTH,
                            result.data() + ciphertext_len),
        "Failed to write auth tag",
        OpenSslError::FAILED_ENCRYPT_FINALIZE);

    return ciphertext_len + SM4_GCM_AUTH_TAG_LENGTH;
}

size_t Sm4GcmImpl::reserve_plain_size(size_t cipher_size) {
    return cipher_size + block_size_ - SM4_GCM_AUTH_TAG_LENGTH;
}

outcome::result<size_t> Sm4GcmImpl::decrypt(const Nonce& nonce,
                                            gsl::span<const uint8_t> ciphertext,
                                            gsl::span<const uint8_t> aad,
                                            gsl::span<uint8_t> result) {
    auto* ctx = EVP_CIPHER_CTX_new();
    if (ctx == nullptr) {
        return OpenSslError::FAILED_INITIALIZE_CONTEXT;
    }
    auto free_ctx = gsl::finally([ctx] {
        EVP_CIPHER_CTX_free(ctx);
    });
    int len{0};
    int plaintext_len{0};

    IF1(EVP_DecryptInit_ex(ctx, EVP_sm4_gcm(), nullptr, key_.data(), nonce.data()),
        "Failed to initialize decryption engine",
        OpenSslError::FAILED_INITIALIZE_OPERATION);

    IF1(EVP_DecryptUpdate(ctx, nullptr, &len, aad.data(), aad.size()),
        "Failed to apply additional authentication data during decryption",
        OpenSslError::FAILED_DECRYPT_UPDATE);

    IF1(EVP_DecryptUpdate(ctx,
                          result.data(),
                          &len,
                          ciphertext.data(),
                          ciphertext.size() - SM4_GCM_AUTH_TAG_LENGTH),
        "Failed to decryption cipher",
        OpenSslError::FAILED_DECRYPT_UPDATE);
    plaintext_len = len;

    IF1(EVP_CIPHER_CTX_ctrl(
            ctx,
            EVP_CTRL_GCM_SET_TAG,
            SM4_GCM_AUTH_TAG_LENGTH,
            (uint8_t*)ciphertext.data() + ciphertext.size() - SM4_GCM_AUTH_TAG_LENGTH),
        "Failed to set auth tag",
        OpenSslError::FAILED_DECRYPT_FINALIZE);

    IF1(EVP_DecryptFinal_ex(ctx, result.data() + len, &len),
        "Failed to finalize decryption",
        OpenSslError::FAILED_DECRYPT_FINALIZE);
    plaintext_len += len;

    return plaintext_len;
}

}  // namespace cubelibp2p::crypto::sm4gcm