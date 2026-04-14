// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <gsl/util>
#include "include/cubenet/noise/common/crypto/aes_gcm/aes_gcm_impl.hpp"
#include "include/cubenet/noise/common/crypto/common_functions.hpp"
#include "include/cubenet/noise/common/crypto/error.hpp"

namespace cubelibp2p::crypto::aesgcm {
#define IF1(expr, err, result) \
    if (1 != (expr)) {         \
        return (result);       \
    }

AesGcmImpl::AesGcmImpl(Key key)
        : key_{key}, block_size_{EVP_CIPHER_block_size(EVP_aes_256_gcm())} {}

outcome::result<ByteArray> AesGcmImpl::encrypt(const Nonce& nonce,
                                               gsl::span<const uint8_t> plaintext,
                                               gsl::span<const uint8_t> aad) {
    std::vector<uint8_t> result(reserve_cipher_size(plaintext.size()), 0u);

    OUTCOME_TRY(auto cipher_size, encrypt(nonce, plaintext, aad, gsl::span<uint8_t>(result)));
    result.resize(cipher_size);
    return result;
}

outcome::result<ByteArray> AesGcmImpl::decrypt(const Nonce& nonce,
                                               gsl::span<const uint8_t> ciphertext,
                                               gsl::span<const uint8_t> aad) {
    std::vector<uint8_t> result(reserve_plain_size(ciphertext.size()), 0u);

    OUTCOME_TRY(auto plain_size, decrypt(nonce, ciphertext, aad, gsl::span<uint8_t>(result)));
    result.resize(plain_size);
    return result;
}

size_t AesGcmImpl::reserve_cipher_size(size_t plain_size) {
    return plain_size + block_size_ + AES_GCM_AUTH_TAG_LENGTH;
}

outcome::result<size_t> AesGcmImpl::encrypt(const Nonce& nonce,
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

    IF1(EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr),
        "Failed to initialize EVP encryption",
        OpenSslError::FAILED_INITIALIZE_OPERATION);

    IF1(EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, AES_GCM_NONCE_LENGTH, nullptr),
        "Failed to set GCM initialization vector length",
        OpenSslError::FAILED_INITIALIZE_OPERATION);

    IF1(EVP_EncryptInit_ex(ctx, nullptr, nullptr, key_.data(), nonce.data()),
        "Failed to set key and nonce",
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
                            AES_GCM_AUTH_TAG_LENGTH,
                            result.data() + ciphertext_len),
        "Failed to write auth tag",
        OpenSslError::FAILED_ENCRYPT_FINALIZE);

    return ciphertext_len + AES_GCM_AUTH_TAG_LENGTH;
}

size_t AesGcmImpl::reserve_plain_size(size_t cipher_size) {
    return cipher_size + block_size_ - AES_GCM_AUTH_TAG_LENGTH;
}

outcome::result<size_t> AesGcmImpl::decrypt(const Nonce& nonce,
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

    IF1(EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr),
        "Failed to initialize decryption engine",
        OpenSslError::FAILED_INITIALIZE_OPERATION);

    IF1(EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, AES_GCM_NONCE_LENGTH, nullptr),
        "Failed to set aes gcm nonce length",
        OpenSslError::FAILED_INITIALIZE_OPERATION);

    IF1(EVP_DecryptInit_ex(ctx, nullptr, nullptr, key_.data(), nonce.data()),
        "Failed to set key and nonce",
        OpenSslError::FAILED_INITIALIZE_OPERATION);

    IF1(EVP_DecryptUpdate(ctx, nullptr, &len, aad.data(), aad.size()),
        "Failed to apply additional authentication data during decryption",
        OpenSslError::FAILED_DECRYPT_UPDATE);

    IF1(EVP_DecryptUpdate(ctx,
                          result.data(),
                          &len,
                          ciphertext.data(),
                          ciphertext.size() - AES_GCM_AUTH_TAG_LENGTH),
        "Failed to decryption cipher",
        OpenSslError::FAILED_DECRYPT_UPDATE);
    plaintext_len = len;

    IF1(EVP_CIPHER_CTX_ctrl(
            ctx,
            EVP_CTRL_GCM_SET_TAG,
            AES_GCM_AUTH_TAG_LENGTH,
            (uint8_t*)ciphertext.data() + ciphertext.size() - AES_GCM_AUTH_TAG_LENGTH),
        "Failed to set auth tag",
        OpenSslError::FAILED_DECRYPT_FINALIZE);

    IF1(EVP_DecryptFinal_ex(ctx, result.data() + len, &len),
        "Failed to finalize decryption",
        OpenSslError::FAILED_DECRYPT_FINALIZE);
    plaintext_len += len;

    return plaintext_len;
}

}  // namespace cubelibp2p::crypto::aesgcm