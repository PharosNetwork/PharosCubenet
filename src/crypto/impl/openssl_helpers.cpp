// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/openssl_helpers.h"

#include <string>
#include "src/crypto/crypto_status.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

#include <openssl/rsa.h>  // for RSA_public_decrypt
#include <openssl/pem.h>  // for i2d_PUBKEY
#include <openssl/err.h>

namespace cubenet {
namespace mycrypto {

#ifndef TEE_T
OpensslKeyType GetOpensslKeyType(std::string const& path, std::string const& passwd) {
    if (!FileExists(path)) {
        return OpensslKeyType::UNKNOWN;
    }

    BIO* bio_ptr = BIO_new_file(path.c_str(), "r");
    if (bio_ptr == nullptr) {
        return OpensslKeyType::UNKNOWN;
    }

    EVP_PKEY_Ptr evp_pkey(PEM_read_bio_PrivateKey(bio_ptr, nullptr, nullptr, const_cast<char*>(passwd.data())));
    if (evp_pkey == nullptr) {
        BIO_free(bio_ptr);
        return OpensslKeyType::UNKNOWN;
    }

    BIO_free(bio_ptr);

    int pkey_id = EVP_PKEY_id(evp_pkey.get());

    if (pkey_id == EVP_PKEY_RSA) {
        return OpensslKeyType::RSA;
    } else if (pkey_id == EVP_PKEY_SM2) {
        return OpensslKeyType::SM2;
    } else if (pkey_id == EVP_PKEY_ED25519) {
        return OpensslKeyType::ED25519;
    } else if (pkey_id == EVP_PKEY_EC) {
        const EC_KEY* ec_key_ptr = EVP_PKEY_get0_EC_KEY(evp_pkey.get());
        if (ec_key_ptr == nullptr) {
            return OpensslKeyType::UNKNOWN;
        }

        int curve_id = EC_GROUP_get_curve_name(EC_KEY_get0_group(ec_key_ptr));
        if (curve_id == NID_secp256k1) {
            return OpensslKeyType::SECP256K1;
        } else if (curve_id == NID_X9_62_prime256v1) {
            return OpensslKeyType::PRIME256V1;
        } else {
            return OpensslKeyType::UNKNOWN;
        }
    } else {
        return OpensslKeyType::UNKNOWN;
    }
}
#endif

EC_GROUP* GetCurveByName(int nid) {
    if (nid == NID_secp256k1) {  /* secp256k1 */
        static EC_GROUP* curve_secp256k1 = EC_GROUP_new_by_curve_name(NID_secp256k1);
        return curve_secp256k1;
    } else if (nid == NID_X9_62_prime256v1) {
        static EC_GROUP* curve_secp256r1 = EC_GROUP_new_by_curve_name(NID_X9_62_prime256v1);
        return curve_secp256r1;
    } else if (nid == NID_sm2) {
        static EC_GROUP* curve_secp256r1 = EC_GROUP_new_by_curve_name(NID_sm2);
        return curve_secp256r1;
    } else {
        return nullptr;
    }
}

// only applies to ECDSA curves (see ec_field_inverse_mod_ord())
BIGNUM* GetEcInverseModOrder(int nid, BIGNUM *bn) {

    if (nid != NID_secp256k1 && nid != NID_X9_62_prime256v1) {
        return nullptr;
    }

    EC_GROUP* ec_group = GetCurveByName(nid);
    BN_MONT_CTX* bn_mont_ctx = EC_GROUP_get_mont_data(ec_group);
    if (bn_mont_ctx == nullptr)
        return nullptr;

    /*-
     * We want inverse in constant time, therefore we utilize the fact
     * order must be prime and use Fermats Little Theorem instead.
     */
    BIGNUM_Ptr e(BN_new());
    const BIGNUM* order = EC_GROUP_get0_order(ec_group);
    if (!BN_set_word(e.get(), 2))
        return nullptr;
    if (!BN_sub(e.get(), order, e.get()))
        return nullptr;

    /*-
     * Exponent e is public.
     * No need for scatter-gather or BN_FLG_CONSTTIME.
     */
    BIGNUM_Ptr inverse(BN_new());
    if (inverse == nullptr) {
        return nullptr;
    }
    // BN_ctx is mandatory
    BN_CTX_Ptr bn_ctx_ptr(BN_CTX_secure_new());
    if (!bn_ctx_ptr)
        return nullptr;
    BN_CTX_start(bn_ctx_ptr.get());
    if (!BN_mod_exp_mont(inverse.get(), bn, e.get(), order, bn_ctx_ptr.get(), bn_mont_ctx)) {
        BN_CTX_end(bn_ctx_ptr.get());
        return nullptr;
    }

    BN_CTX_end(bn_ctx_ptr.get());
    return inverse.release();
}

Status EcPoint2Bytes(EC_POINT const* ec_point, int nid, bytes& out) {
    EC_GROUP *curve = GetCurveByName(nid);
    if (ec_point == nullptr || curve == nullptr)
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl GetCurveByName(nid) or ec_point == nullptr");
    out.resize(65);
    size_t len = EC_POINT_point2oct(curve, ec_point, POINT_CONVERSION_UNCOMPRESSED, out.data(), 65, nullptr);
    if (65 != len) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EC_POINT_point2oct");
    }
    return Status::OK;
}

EC_POINT* Bytes2EcPoint(bytes const &pubkey, int nid) {
    int ret;
    // EcPoint length 64 bits
    EC_GROUP *curve = GetCurveByName(nid);
    if (curve == nullptr)
        return nullptr;
    EC_POINT_Ptr pt(EC_POINT_new(curve));
    if (pt == nullptr)
        return nullptr;

    // prepend 0x04
    bytes pubkey_bin(65);
    pubkey_bin.at(0) = 0x04;
    std::copy_n(std::begin(pubkey), 64, std::begin(pubkey_bin) + 1);
    ret = EC_POINT_oct2point(curve, pt.get(), pubkey_bin.data(), 65, nullptr);
    if (ret != 1) {
        return nullptr;
    }
    return pt.release();
}

EC_POINT* EcMultiply(const BIGNUM *bn, int nid) {
    EC_GROUP *curve_ptr = GetCurveByName(nid);
    EC_POINT_Ptr ec_point_ptr(EC_POINT_new(curve_ptr));
    if (ec_point_ptr == nullptr) {
        return nullptr;
    }

    if (!EC_POINT_mul(curve_ptr, ec_point_ptr.get(), bn, nullptr, nullptr, nullptr)) {
        // CUBE_LOG_ERROR("failed to do ec point multiply");
        return nullptr;
    }
    return ec_point_ptr.release();
}

Status Bignum2Bytes(const BIGNUM *bn, bytes& out, size_t len) {

    int bn_len = BN_num_bytes(bn);
    if (bn_len > static_cast<int>(len)) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "BN_num too big for buffer length %lu");
    }
    out.resize(len);
    int bin_len = BN_bn2binpad(bn, out.data(), len);
    if (bin_len != static_cast<int>(len)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed @ openssl BN_bn2binpad");
    }

    return Status::OK;
}

Status RsaEvpPkey2Bytes(EVP_PKEY* evp_pkey, bytes& key_bytes, bool is_public) {
    if (is_public) {
        int der_len = i2d_PUBKEY(evp_pkey, nullptr);
        if (der_len < 0) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl i2d_PUBKEY(evp_pkey, nullptr)");
        }
        key_bytes.resize(der_len);
        byte *pubkey_der_ptr = key_bytes.data();
        i2d_PUBKEY(evp_pkey, &pubkey_der_ptr);
    } else {
        PKCS8_PRIV_KEY_INFO_Ptr p8(EVP_PKEY2PKCS8(evp_pkey));
        if (p8 == nullptr) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl p8(EVP_PKEY2PKCS8(evp_pkey))");
        }
        int der_len = i2d_PKCS8_PRIV_KEY_INFO(p8.get(), nullptr);
        if (der_len < 0) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl i2d_PKCS8_PRIV_KEY_INFO(p8.get(), nullptr)");
        }
        key_bytes.resize(der_len);
        byte *privkey_der_ptr = key_bytes.data();
        i2d_PKCS8_PRIV_KEY_INFO(p8.get(), &privkey_der_ptr);
    }
    return Status::OK;
}

EVP_PKEY* RsaKeyBytes2EvpPkey(bytes const& key, bool is_public) {
    EVP_PKEY* evp_pkey = nullptr;
    const byte* key_ptr = key.data();

    if (is_public) {
        evp_pkey = d2i_PUBKEY(nullptr, &key_ptr, static_cast<int64_t>(key.size()));
        // if (evp_pkey == nullptr) {
        //     CUBE_LOG_ERROR("Failed to convert public DER to EVP_PKEY.");
        // }
    } else {
        evp_pkey = d2i_PrivateKey(EVP_PKEY_RSA, nullptr, &key_ptr, static_cast<int64_t>(key.size()));
        // if (evp_pkey == nullptr) {
        //     CUBE_LOG_ERROR("Failed to convert private DER to EVP_PKEY.");
        // }
    }
    return evp_pkey;
}

EVP_PKEY* EccKeyBytes2EvpPkey(bytes const& key, int nid, bool is_public) {
    int ret;

    EC_GROUP *curve_ptr = GetCurveByName(nid);
    if (curve_ptr == nullptr) {
        return nullptr;
    }

    EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
    if (ec_key_ptr == nullptr) {
        return nullptr;
    }

    // dup ec group
    ret = EC_KEY_set_group(ec_key_ptr.get(), curve_ptr);
    if (ret != 1) {
        // CUBE_LOG_ERROR("Failed to set group. ret: %d", ret);
        return nullptr;
    }

    if (is_public) {
        ret = EC_KEY_oct2key(ec_key_ptr.get(), key.data(), key.size(), nullptr);
    } else {
        ret = EC_KEY_oct2priv(ec_key_ptr.get(), key.data(), key.size());
        if (ret == 1) {
            EC_POINT_Ptr ec_point_ptr(EcMultiply(EC_KEY_get0_private_key(ec_key_ptr.get()), nid));
            if (ec_point_ptr)
                ret = EC_KEY_set_public_key(ec_key_ptr.get(), ec_point_ptr.get());
        }
    }
    if (ret != 1) {
        // CUBE_LOG_ERROR("invalid key bytes: %s", toHex(key).c_str());
        return nullptr;
    }

    EVP_PKEY_Ptr evp_pkey_ptr(EVP_PKEY_new());
    if (evp_pkey_ptr == nullptr) {
        return nullptr;
    }

    //
    ret = EVP_PKEY_set1_EC_KEY(evp_pkey_ptr.get(), ec_key_ptr.get());
    if (ret != 1) {
        // CUBE_LOG_ERROR("failed to set EC key for EVP_PKEY");
        return nullptr;
    }

    return evp_pkey_ptr.release();
}

EC_KEY *GenerateEcKey(int nid) {
    int ret;
    EC_GROUP *curve_ptr = GetCurveByName(nid);

    EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
    if (ec_key_ptr == nullptr) {
        return nullptr;
    }

    // will dup a EC_GROUP
    ret = EC_KEY_set_group(ec_key_ptr.get(), curve_ptr);
    if (ret != 1) {
        return nullptr;
    }

    ret = EC_KEY_generate_key(ec_key_ptr.get());
    if (ret != 1) {
        // CUBE_LOG_ERROR("Failed to generate new EC_KEY, nid: %d", nid);
        return nullptr;
    }

    return ec_key_ptr.release();
}

const EVP_CIPHER *OsslGetAesGcmCipherByKeylen(int keylen) {
    if (keylen == 128 / 8) {
        return EVP_aes_128_gcm();
    } else if (keylen == 192 / 8) {
        return EVP_aes_192_gcm();
    } else if (keylen == 256 / 8) {
        return EVP_aes_256_gcm();
    } else {
        return nullptr;
    }
}

Status OsslAesGcmEncrypt(bytes const& plaintext,
                          bytes const& iv,
                          bytes const& key,
                          bytes& ciphertext,
                          bytes& authtag,
                          int authtag_len) {
    const EVP_CIPHER *ossl_cipher = OsslGetAesGcmCipherByKeylen(key.size());

    if (plaintext.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PLAINTEXT, "empty plain text");
    }

    authtag.resize(static_cast<int>(authtag_len));

    EVP_CIPHER_CTX_Ptr evp_cipher_ctx(EVP_CIPHER_CTX_new());
    if (evp_cipher_ctx == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl evp_cipher_ctx(EVP_CIPHER_CTX_new())");
    }

    if (1 != EVP_EncryptInit_ex(evp_cipher_ctx.get(), ossl_cipher, nullptr, nullptr, nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_EncryptInit_ex");
    }

    // only call when IV is not default value (12)
    if (iv.size() != 12 &&
        1 != EVP_CIPHER_CTX_ctrl(evp_cipher_ctx.get(), EVP_CTRL_AEAD_SET_IVLEN, static_cast<int>(12), nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ set IVlen, openssl EVP_CIPHER_CTX_ctrl");
    }

    if (1 != EVP_EncryptInit_ex(evp_cipher_ctx.get(), nullptr, nullptr, key.data(), iv.data())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_EncryptInit_ex");
    }

    // we skip the set AAD step
    // bytes gcm_aad { xxx };
    // EVP_EncryptUpdate(evp_cipher_ctx.get(), nullptr, &outlen, gcm_aad.data(), gcm_aad.size());

    int len, ciphertext_encrypted_len;

    // add extra 64 as safe assurance
    ciphertext.resize(plaintext.size() + 64);
    authtag.resize(static_cast<int>(authtag_len));

    if (1 != EVP_EncryptUpdate(evp_cipher_ctx.get(), ciphertext.data(), &len, plaintext.data(), plaintext.size())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_EncryptUpdate");
    }
    ciphertext_encrypted_len = len;

    if (1 != EVP_EncryptFinal_ex(evp_cipher_ctx.get(), ciphertext.data() + len, &len)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_EncryptFinal_ex");
    }
    ciphertext_encrypted_len += len;

    if (1 !=
        EVP_CIPHER_CTX_ctrl(evp_cipher_ctx.get(), EVP_CTRL_AEAD_GET_TAG, static_cast<int>(authtag_len), authtag.data())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_CIPHER_CTX_ctrl");
    }

    // CUBE_LOG_DEBUG("AES-GCM encrypted, ciphertext length: %d plaintext length: %lu\n",
    //           ciphertext_encrypted_len,
    //           plaintext.size());
    ciphertext.resize(ciphertext_encrypted_len);

    return Status::OK;
}

Status OsslAesGcmDecrypt(bytes const& ciphertext,
                          bytes const& iv,
                          bytes const& authtag,
                          bytes const& key,
                          bytes& plaintext) {
    const EVP_CIPHER *ossl_cipher = OsslGetAesGcmCipherByKeylen(key.size());

    if (ciphertext.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "empty cipher text");
    }

    if (authtag.size() != DEFAULT_AES_GCM_TAG_LEN) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "tag length not match");
    }

    EVP_CIPHER_CTX_Ptr evp_cipher_ctx(EVP_CIPHER_CTX_new());
    if (evp_cipher_ctx == nullptr)
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "(decrypt)failed @ openssl evp_cipher_ctx(EVP_CIPHER_CTX_new())");

    if (1 != EVP_DecryptInit_ex(evp_cipher_ctx.get(), ossl_cipher, nullptr, nullptr, nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_DecryptInit_ex");
    }

    // only call when IV is not default value (12)
    if (iv.size() != DEFAULT_AES_IV_LEN &&
        1 != EVP_CIPHER_CTX_ctrl(evp_cipher_ctx.get(), EVP_CTRL_AEAD_SET_IVLEN, static_cast<int>(iv.size()), nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_CIPHER_CTX_ctrl");
    }

    if (1 != EVP_DecryptInit_ex(evp_cipher_ctx.get(), nullptr, nullptr, key.data(), iv.data())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_DecryptInit_ex");
    }

    // we skip the set AAD step
    // bytes gcm_aad { xxx };
    // EVP_DecryptUpdate(evp_cipher_ctx.get(), nullptr, &outlen, gcm_aad.data(), gcm_aad.size());

    int len, plaintext_decrypted_len;

    plaintext.resize(ciphertext.size());

    if (1 != EVP_DecryptUpdate(evp_cipher_ctx.get(), plaintext.data(), &len, ciphertext.data(), ciphertext.size())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_DecryptUpdate");
    }
    plaintext_decrypted_len = len;

    if (1 != EVP_CIPHER_CTX_ctrl(evp_cipher_ctx.get(), EVP_CTRL_AEAD_SET_TAG, authtag.size(),
                                 const_cast<bytes &>(authtag).data())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_CIPHER_CTX_ctrl set authtag.");

    }

    if (1 != EVP_DecryptFinal_ex(evp_cipher_ctx.get(), plaintext.data() + len, &len)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_DecryptFinal_ex.");
    }
    plaintext_decrypted_len += len;

    // CUBE_LOG_DEBUG("AES-GCM decrypted, ciphertext length: %lu plaintext length: %d\n",
    //           ciphertext.size(),
    //           plaintext_decrypted_len);
    plaintext.resize(plaintext_decrypted_len);
    return Status::OK;
}

Status OsslSm4CbcEncrypt(bytes const& plaintext,
                         bytes const& iv,
                         bytes const& key,
                         bytes& ciphertext) {
//    const EVP_CIPHER *ossl_cipher = OsslGetAesGcmCipherByKeylen(key.size());

    if (plaintext.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PLAINTEXT, "empty plain text");
    }

    EVP_CIPHER_CTX_Ptr evp_cipher_ctx(EVP_CIPHER_CTX_new());
    if (evp_cipher_ctx == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl evp_cipher_ctx(EVP_CIPHER_CTX_new())");
    }

    if (1 != EVP_EncryptInit_ex(evp_cipher_ctx.get(), EVP_sm4_cbc(), nullptr, nullptr, nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_EncryptInit_ex");
    }

    // only call when IV is not default value (12)
    if (iv.size() != 16 &&
        1 != EVP_CIPHER_CTX_ctrl(evp_cipher_ctx.get(), EVP_CTRL_AEAD_SET_IVLEN, static_cast<int>(iv.size()), nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ set IVlen, openssl EVP_CIPHER_CTX_ctrl");
    }

    if (1 != EVP_EncryptInit_ex(evp_cipher_ctx.get(), nullptr, nullptr, key.data(), iv.data())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_EncryptInit_ex");
    }

    // we skip the set AAD step
    // bytes gcm_aad { xxx };
    // EVP_EncryptUpdate(evp_cipher_ctx.get(), nullptr, &outlen, gcm_aad.data(), gcm_aad.size());

    int len, ciphertext_encrypted_len;

    // add extra 64 as safe assurance
    ciphertext.resize(plaintext.size() + 64);

    if (1 != EVP_EncryptUpdate(evp_cipher_ctx.get(), ciphertext.data(), &len, plaintext.data(), plaintext.size())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_EncryptUpdate");
    }
    ciphertext_encrypted_len = len;

    if (1 != EVP_EncryptFinal_ex(evp_cipher_ctx.get(), ciphertext.data() + len, &len)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_EncryptFinal_ex");
    }
    ciphertext_encrypted_len += len;

    ciphertext.resize(ciphertext_encrypted_len);

    return Status::OK;
}

Status OsslSm4CbcDecrypt(bytes const& ciphertext,
                         bytes const& iv,
                         bytes const& key,
                         bytes& plaintext) {
    if (ciphertext.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "empty cipher text");
    }

    EVP_CIPHER_CTX_Ptr evp_cipher_ctx(EVP_CIPHER_CTX_new());
    if (evp_cipher_ctx == nullptr)
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "(decrypt)failed @ openssl evp_cipher_ctx(EVP_CIPHER_CTX_new())");

    if (1 != EVP_DecryptInit_ex(evp_cipher_ctx.get(), EVP_sm4_cbc(), nullptr, nullptr, nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_DecryptInit_ex");
    }

    // only call when IV is not default value (16)
    if (iv.size() != DEFAULT_SM4_IV_LEN &&
        1 != EVP_CIPHER_CTX_ctrl(evp_cipher_ctx.get(), EVP_CTRL_AEAD_SET_IVLEN, static_cast<int>(iv.size()), nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_CIPHER_CTX_ctrl");
    }

    if (1 != EVP_DecryptInit_ex(evp_cipher_ctx.get(), nullptr, nullptr, key.data(), iv.data())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_DecryptInit_ex");
    }

    int len, plaintext_decrypted_len;

    plaintext.resize(ciphertext.size());

    if (1 != EVP_DecryptUpdate(evp_cipher_ctx.get(), plaintext.data(), &len, ciphertext.data(), ciphertext.size())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_DecryptUpdate");
    }
    plaintext_decrypted_len = len;

    if (1 != EVP_DecryptFinal_ex(evp_cipher_ctx.get(), plaintext.data() + len, &len)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed @ openssl EVP_DecryptFinal_ex.");
    }
    plaintext_decrypted_len += len;

    plaintext.resize(plaintext_decrypted_len);
    return Status::OK;
}

std::string GetOsslError() {
    static const int kBufSize = 256;
    char buf[kBufSize];
    ERR_error_string_n(ERR_get_error(), buf, kBufSize - 1);
    buf[kBufSize - 1] = 0;
    return std::string(buf);
}

} // namespace mycrypto
} // namespace cubenet
