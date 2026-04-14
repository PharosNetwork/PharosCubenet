// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_rsa_pkey_cipher_v1.h"

#include <utility>

#include <secp256k1.h>
#include <secp256k1_recovery.h>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {

const int RSA2048_KEY_LEN = 256;
const int OAEP_HASH_LEN = 32;
const int MAX_MESSAGE_LEN = RSA2048_KEY_LEN - 2*OAEP_HASH_LEN - 2;// according to RSAES-OAEP, PKCS#1
// const int SGX_RSA_KEY_LEN = 256;
// const int SGX_IV_LEN = 12;
// const int SGX_AUTHTAG_LEN = 16;

bool OsslRsaPkeyCipherV1::IsEncryptor() {
    return  !pubkey_.empty();
}

bool OsslRsaPkeyCipherV1::IsDecryptor() {
    return  !privkey_.empty();
}

//  from keypair->privkey_, so don't decode.
Status OsslRsaPkeyCipherV1::SetPrivkey(const bytes &key) {
    if (key.size() < 256) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
    }
    privkey_ = key;
    return Status::OK;
}

Status OsslRsaPkeyCipherV1::SetPubkey(const bytes &key) {
    if (key.size() < 256) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }
    bytes zero(256);
    bytes n(key.begin(), key.begin() + 256);
    if (zero == n) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }
    pubkey_ = key;
    return Status::OK;
}

Status OsslRsaPkeyCipherV1::SetKeypair(const Keypair& keypair) {
    if (KeyType::KEY_RSA2048_PKCS8 != keypair.type_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_KEYTYPE, "INVALID KEYTYPE");
    }

    Status ms;
    if (!keypair.privkey_id_.empty()) {
        ms = SetPrivkey(keypair.privkey_id_);
        if (!ms.ok()) {
            return ms;
        }
    }

    if (!keypair.pubkey_id_.empty()) {
        ms = SetPubkey(keypair.pubkey_id_);
        if (!ms.ok()) {
            return ms;
        }
    }
    return Status::OK;
}

Status OsslRsaPkeyCipherV1::GetPubkey(bytes &out) {
    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "No public key");
    out.resize(2);
    out[0] = uint8_t(((uint16_t)KeyType::KEY_RSA2048_PKCS8 >> 8) & 0xff);
    out[1] = uint8_t((uint16_t)KeyType::KEY_RSA2048_PKCS8 & 0xff);
    // printf("pukey1: %s\n", toHex(pubkey_).c_str());
    out.resize(2 + pubkey_.size());
    std::copy_n(pubkey_.begin(), pubkey_.size(), out.begin() + 2);
    return Status::OK;
}

Status OsslRsaPkeyCipherV1::Encrypt(bytes const &plaintext, bytes &ciphertext) {
    if (!IsEncryptor()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "No public key");
    }

    if (plaintext.size() > MAX_MESSAGE_LEN || plaintext.size() <= 0) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "Invalid message length");
    }

    ossl_evp_pk_ptr_.reset(RsaKeyBytes2EvpPkey(pubkey_, true));
    if (!ossl_evp_pk_ptr_) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl ossl_evp_pk_ptr_.reset ( get ossl evp_pkey )");
    }

    EVP_PKEY_CTX_Ptr evp_pkey_ctx(EVP_PKEY_CTX_new(ossl_evp_pk_ptr_.get(), nullptr));
    if (nullptr == evp_pkey_ctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_CTX_new(create evp pkey ctx)");
    }
    if (EVP_PKEY_encrypt_init(evp_pkey_ctx.get()) <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_encrypt_init(initial evp pkey ctx)");
    }

    if (EVP_PKEY_CTX_set_rsa_padding(evp_pkey_ctx.get(), RSA_PKCS1_OAEP_PADDING) <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_CTX_set_rsa_padding");
    }

    if (EVP_PKEY_CTX_set_rsa_oaep_md(evp_pkey_ctx.get(), EVP_sha256()) <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_CTX_set_rsa_oaep_md");
    }

    size_t pkey_len_in = EVP_PKEY_size(ossl_evp_pk_ptr_.get());
    bytes raw_ciphertext(pkey_len_in);
//    ciphertext.resize(pkey_len_in);
    if (EVP_PKEY_encrypt(evp_pkey_ctx.get(), raw_ciphertext.data(), &pkey_len_in, plaintext.data(), plaintext.size()) <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_encrypt");
    }

    // Encode
    AlgoId algo = AlgoId::PKEY_CIPHER_RSA_OAEP_LOCAL_V1;
    KeyType type = KeyType::KEY_RSA2048_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
//    bytes pubkey_fp = PkeyCiphertext::CalcPubkeyFingerprint(pubkey_encoded);
    PkeyCiphertext pkcipher_v1(algo, pubkey_encoded, raw_ciphertext);
    ciphertext = pkcipher_v1.ToBytes();

    return Status::OK;
}

Status OsslRsaPkeyCipherV1::Decrypt(bytes const &ciphertext, bytes &plaintext) {
    if (!IsDecryptor()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkCihper has no private key");
    }

    if (ciphertext.size() < RSA2048_KEY_LEN) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");
    }
    PkeyCiphertext pkeycipher_v1;
    Status ms;
    ms = pkeycipher_v1.FromBytes(ciphertext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }
    bytes raw_ciphertext = pkeycipher_v1.ciphertext_;
    ossl_evp_pk_ptr_.reset(RsaKeyBytes2EvpPkey(privkey_, false));
    if (!ossl_evp_pk_ptr_) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl ossl_evp_pk_ptr_.reset ( get ossl evp_pkey )");
    }


    EVP_PKEY_CTX_Ptr evp_pkey_ctx(EVP_PKEY_CTX_new(ossl_evp_pk_ptr_.get(), nullptr));
    if (nullptr == evp_pkey_ctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_CTX_new(create evp pkey ctx)");
    }
    if (EVP_PKEY_decrypt_init(evp_pkey_ctx.get()) <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_encrypt_init(initial evp pkey ctx)");
    }

    if (EVP_PKEY_CTX_set_rsa_padding(evp_pkey_ctx.get(), RSA_PKCS1_OAEP_PADDING) <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_CTX_set_rsa_padding");
    }

    if (EVP_PKEY_CTX_set_rsa_oaep_md(evp_pkey_ctx.get(), EVP_sha256()) <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ openssl EVP_PKEY_CTX_set_rsa_oaep_md");
    }

    size_t plaintext_len = 256;
    plaintext.resize(256);
    if (EVP_PKEY_decrypt(evp_pkey_ctx.get(), plaintext.data(), &plaintext_len, raw_ciphertext.data(), raw_ciphertext.size()) <= 0) {
        std::string error_msg = "openssl error: " + GetOsslError();
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, error_msg.c_str());
    }
    plaintext.resize(plaintext_len);

    return Status::OK;
}

} // namespace mycrypto
} // namespace cubenet
