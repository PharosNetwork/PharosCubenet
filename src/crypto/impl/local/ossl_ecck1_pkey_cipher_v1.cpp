// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_ecck1_pkey_cipher_v1.h"

#include <utility>
#include <memory>
#include <secp256k1.h>
#include <secp256k1_recovery.h>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {

secp256k1_context const *GetContextC() {
    static std::unique_ptr<secp256k1_context, decltype(&secp256k1_context_destroy)> ctx{
            secp256k1_context_create(SECP256K1_CONTEXT_SIGN | SECP256K1_CONTEXT_VERIFY), &secp256k1_context_destroy};
    return ctx.get();
}

bool OsslEccK1PkeyCipherV1::IsEncryptor() {
    return !pubkey_.empty();
}

bool OsslEccK1PkeyCipherV1::IsDecryptor() {
    return !privkey_.empty();
}

Status OsslEccK1PkeyCipherV1::SetPrivkey(const bytes &key) {
    // check private key != empty && size of raw key equals to 32
    if (!privkey_.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "already has private key set,can't reset private key");
    }
    if (32 != key.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
    }
    privkey_.resize(key.size());
    privkey_ = key;
    return Status::OK;
}

Status OsslEccK1PkeyCipherV1::SetPubkey(const bytes &key) {
    // check public key != empty && size of key equals to 64
    if (!pubkey_.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "can't reset public key");
    }
    if (64 != key.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }
    bytes infinity_point(64);
    if (infinity_point == key) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }
    pubkey_ = key;
    return Status::OK;
}

Status OsslEccK1PkeyCipherV1::SetKeypair(const Keypair& keypair) {
    if (KeyType::KEY_ECCK1_PKCS8 != keypair.type_) {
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

Status OsslEccK1PkeyCipherV1::GetPubkey(bytes &pubkey) {
    if (!IsEncryptor() && !IsDecryptor()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "need private key to generate public key");
    }

    if (!IsEncryptor()) {

        auto *ctx = GetContextC();
        secp256k1_pubkey raw_pubkey;
        if (!secp256k1_ec_pubkey_create(ctx, &raw_pubkey, privkey_.data())) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "ECDSA public key create failed");
        }

        std::array<byte, 65> serialized_pubkey;
        std::size_t serialized_pubkey_size = serialized_pubkey.size();
        secp256k1_ec_pubkey_serialize(ctx, serialized_pubkey.data(), &serialized_pubkey_size, &raw_pubkey,
                                      SECP256K1_EC_UNCOMPRESSED);
        if (serialized_pubkey.size() != serialized_pubkey_size) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to get public key: unmatched key size");
        }
        // The uncompressed public key's single byte header should be 0x04.
        if (serialized_pubkey[0] != 0x04) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "ECDSA public key recovery failed caused by wrong header");
        }
        // Create the public key without the single byte header.
        pubkey_.assign(serialized_pubkey.begin() + 1, serialized_pubkey.end());
    }

    pubkey = pubkey_;
    return Status::OK;
}

// return k -> kQ
Status OsslEccK1PkeyCipherV1::Encrypt(bytes const &plaintext, bytes &ciphertext) {
    int ret;

    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkeyCipher has no private key");
    // plaintext must be 32 bytes
    if (plaintext.size() != 32) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "for ecc-k1, plaintext must be 32-bytes hash");
    }

    EC_GROUP *ec_group = GetCurveByName(NID_secp256k1);

    if (ossl_ec_point_ == nullptr) {
        EC_POINT_Ptr ec_point_ptr(EC_POINT_new(ec_group));
        if (!ec_point_ptr)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ EC_POINT_Ptr ec_point_ptr(EC_POINT_new(ec_group)) ");
        // for K1, pubkey is 64 bytes
        bytes pubkey_bin(65);
        pubkey_bin.at(0) = 0x04;
        std::copy_n(pubkey_.begin(), 64, pubkey_bin.begin() + 1);
        ret = EC_POINT_oct2point(ec_group, ec_point_ptr.get(), pubkey_bin.data(), 65, nullptr);
        if (ret != 1) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ EC_POINT_oct2point (convert oct to EC_POINT. binary)");
        }
        ossl_ec_point_ = std::move(ec_point_ptr);
    }

    BIGNUM_Ptr k_bn(BN_new());
    if (!k_bn)
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ BIGNUM_Ptr k_bn(BN_new())");
    //  k < q will be checked in scalar mul, and it won't affect the correctness even if no check here;
    if (BN_bin2bn(plaintext.data(), 32, k_bn.get()) == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ BN_bin2bn");
    }

    EC_POINT_Ptr kQ_ptr(EC_POINT_new(ec_group));
    if (!kQ_ptr)
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ EC_POINT_Ptr kQ_ptr(EC_POINT_new(ec_group))");
    if (!EC_POINT_mul(ec_group, kQ_ptr.get(), nullptr, ossl_ec_point_.get(), k_bn.get(), nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ EC_POINT_mul");
    }

    ciphertext.resize(65);
    size_t pubkey_bin_len = EC_POINT_point2oct(ec_group, kQ_ptr.get(), POINT_CONVERSION_UNCOMPRESSED,
                                               ciphertext.data(), 65, nullptr);
    if (pubkey_bin_len != 65) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ EC_POINT_point2oct");
    }
    return Status::OK;
}

// return kQ -> kG -> x
Status OsslEccK1PkeyCipherV1::Decrypt(bytes const &ciphertext, bytes &plaintext) {
    int ret;
    if (!IsDecryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkCihper has no private key");

    EC_GROUP *ec_group = GetCurveByName(NID_secp256k1);

    if (ossl_privkey_inverse_ == nullptr) {
        BIGNUM_Ptr privkey_bn(BN_new());
        if (privkey_bn == nullptr)
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ BIGNUM_Ptr privkey_bn(BN_new())");

        if (BN_bin2bn(privkey_.data(), 32, privkey_bn.get()) == nullptr) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ BIGNUM_BN_bin2bn");
        }

        BIGNUM_Ptr privkey_inverse(GetEcInverseModOrder(NID_secp256k1, privkey_bn.get()));
        if (privkey_inverse == nullptr) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ privkey_inverse( get inverse of private key )");
        }

        ossl_privkey_inverse_ = std::move(privkey_inverse);
    }

    EC_POINT_Ptr kQ_ptr(EC_POINT_new(ec_group));
    if (kQ_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ kQ_ptr(EC_POINT_new(ec_group))");
    }

    ret = EC_POINT_oct2point(ec_group, kQ_ptr.get(), ciphertext.data(), 65, nullptr);
    if (ret != 1) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ EC_POINT_oct2point(convert EC_POINT kQ)");
    }
    if (!EC_POINT_mul(ec_group, kQ_ptr.get(), nullptr, kQ_ptr.get(), ossl_privkey_inverse_.get(), nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ EC_POINT_mul(failed to get kG)");
    }
    plaintext.resize(65);
    size_t bin_len = EC_POINT_point2oct(ec_group, kQ_ptr.get(), POINT_CONVERSION_UNCOMPRESSED,
                                        plaintext.data(), plaintext.size(), nullptr);
    if (bin_len != 65) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ EC_POINT_point2oct (Invalid public key or failed to convert EC_POINT to bytes)");
    }

    return Status::OK;
}

}  // namespace mycrypto
}  // namespace cubenet
