// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "src/crypto/impl/local/ossl_sm2_pkey_cipher_v1.h"

#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"

#include <utility>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {

bool OsslSm2PkeyCipherV1::IsEncryptor() {
    return (!!ossl_evp_pkey_);
}

bool OsslSm2PkeyCipherV1::IsDecryptor() {
    if (!ossl_evp_pkey_ || !ossl_ec_key_raw_)
        return false;
    return (EC_KEY_get0_private_key(ossl_ec_key_raw_) != nullptr);
}

Status OsslSm2PkeyCipherV1::SetPrivkey(const bytes& key) {
    int ret;
    if (32 != key.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
    }
    bytes zero(32);
    if (zero == key) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
    }
    if (IsDecryptor()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "Already has private key set");
    }
    ossl_evp_pkey_.reset(EccKeyBytes2EvpPkey(key, NID_sm2, false));
    if (!ossl_evp_pkey_) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed to convert bytes to EVP_PKEY");
    }
    ossl_ec_key_raw_ = EVP_PKEY_get0_EC_KEY(ossl_evp_pkey_.get());
    // openssl's ugly hack: EVP_PKEY_set_alias_type is designed to set an alias for key type,
    // but we use it to force OpenSSL to treat this EC key as SM2. Since standard OpenSSL
    // doesn't support SM2, this hack tricks OpenSSL into accepting SM2 keys. Only works
    // properly with BABSSL (Ant's OpenSSL fork with SM2 support).
    ret = EVP_PKEY_set_alias_type(ossl_evp_pkey_.get(), EVP_PKEY_SM2);
    if (ret != 1) {
        // shoud not happen
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKOWN ERROR");
    }
    privkey_ = key;
    return Status::OK;
}

Status OsslSm2PkeyCipherV1::SetPubkey(const bytes& key) {
    if (IsEncryptor() && !pubkey_.empty()) {
        return Status::OK;
    }
    if (65 != key.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }
//    bytes infinity_point(65);
//    if (infinity_point == key) {
//        return false;
//    }
    // check whether private key has been set
    if (!IsDecryptor()) {
        int ret;
        EC_GROUP_Ptr ec_group_ptr(EC_GROUP_new_by_curve_name(NID_sm2));
        if (!ec_group_ptr)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");
        EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
        if (!ec_key_ptr)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");
        ret = EC_KEY_set_group(ec_key_ptr.get(), ec_group_ptr.get());
        if (ret != 1)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");
        ret = EC_KEY_oct2key(ec_key_ptr.get(), key.data(), key.size(), nullptr);
        if (ret != 1)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");

        EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
        if (!ec_key_ptr)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");

        ret = EVP_PKEY_set1_EC_KEY(evp_pkey_ptr.get(), ec_key_ptr.get());
        if (ret != 1)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");

        // openssl's ugly hack: same as in SetPrivkey, force OpenSSL to treat this key as SM2
        ret = EVP_PKEY_set_alias_type(evp_pkey_ptr.get(), EVP_PKEY_SM2);
        if (ret != 1)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");

        ossl_evp_pkey_ = std::move(evp_pkey_ptr);
    }

    pubkey_ = key;

    return Status::OK;
}

Status OsslSm2PkeyCipherV1::SetKeypair(const Keypair& keypair) {
    if (KeyType::KEY_SM2_PKCS8 != keypair.type_) {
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

Status OsslSm2PkeyCipherV1::GetPubkey(bytes& pubkey) {
    KeyType type = KeyType::KEY_SM2_PKCS8;
    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "no public key");
    pubkey.resize(pubkey_.size() + 2);
    pubkey[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey[1] = uint8_t((uint16_t)type & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey.begin() + 2);
    return Status::OK;
}

Status OsslSm2PkeyCipherV1::Encrypt(bytes const &plaintext, bytes &ciphertext) {
    if (plaintext.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (!IsEncryptor()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
    }

    size_t ciphertext_length;
    int ret;

    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new(ossl_evp_pkey_.get(), nullptr);
    if (nullptr == ctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EVP_PKEY_encrypt_init(ctx);
    if (ret <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EVP_PKEY_encrypt(ctx, nullptr, &ciphertext_length, plaintext.data(), plaintext.size());
    if (ret <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    bytes raw_ciphertext;
    raw_ciphertext.resize(ciphertext_length);

    ret = EVP_PKEY_encrypt(ctx, raw_ciphertext.data(), &ciphertext_length, plaintext.data(), plaintext.size());
    if (ret <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    if (raw_ciphertext.size() > ciphertext_length) {
        raw_ciphertext.resize(ciphertext_length);
    }

    AlgoId algo = AlgoId::PKEY_CIPHER_SM2_LOCAL_V1;
    KeyType type = KeyType::KEY_SM2_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
    PkeySignature pkcipher_v1(algo, pubkey_encoded, raw_ciphertext);
    ciphertext = pkcipher_v1.ToBytes();

    return Status::OK;
}

Status OsslSm2PkeyCipherV1::Decrypt(bytes const &ciphertext, bytes &plaintext) {
    if (ciphertext.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (!IsDecryptor()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
    }

    PkeyCiphertext pkeycipher_v1;
    Status ms;
    ms = pkeycipher_v1.FromBytes(ciphertext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }

    if (AlgoId::PKEY_CIPHER_SM2_LOCAL_V1 != pkeycipher_v1.algo_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Not a SM2 ciphertext");
    }

    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new(ossl_evp_pkey_.get(), nullptr);
    if (nullptr == ctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    int ret;
    ret = EVP_PKEY_decrypt_init(ctx);
    if (ret <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }



    bytes raw_ciphertext = pkeycipher_v1.ciphertext_;
    size_t plaintext_length;
    ret = EVP_PKEY_decrypt(ctx, nullptr, &plaintext_length, raw_ciphertext.data(), ciphertext.size());
    if (ret <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    plaintext.resize(plaintext_length);
    ret = EVP_PKEY_decrypt(ctx, plaintext.data(), &plaintext_length, raw_ciphertext.data(), ciphertext.size());
    if (ret <= 0) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    if (plaintext.size() > plaintext_length) {
        plaintext.resize(plaintext_length);
    }
    return Status::OK;

}

} // namespace mycrypto
} // namespace cubenet
