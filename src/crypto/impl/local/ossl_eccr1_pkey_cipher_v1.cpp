// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "src/crypto/impl/local/ossl_eccr1_pkey_cipher_v1.h"

#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"

#include <utility>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {

const int RLength = 3 + 65;
const int ASN1Short = 127;

bool OsslEccR1PkeyCipherV1::IsEncryptor() {
    return !pubkey_.empty();
}

bool OsslEccR1PkeyCipherV1::IsDecryptor() {
    if (!ossl_evp_pkey_ || !ossl_ec_key_raw_)
        return false;
    return (EC_KEY_get0_private_key(ossl_ec_key_raw_) != nullptr);
}

Status OsslEccR1PkeyCipherV1::SetPrivkey(const bytes& key) {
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
    ossl_evp_pkey_.reset(EccKeyBytes2EvpPkey(key, NID_X9_62_prime256v1, false));
    if (!ossl_evp_pkey_) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed to convert bytes to EVP_PKEY");
    }

    ossl_ec_key_raw_ = EVP_PKEY_get0_EC_KEY(ossl_evp_pkey_.get());
    privkey_ = key;
    return Status::OK;
}

Status OsslEccR1PkeyCipherV1::SetPubkey(const bytes& key) {
    if (IsEncryptor()) {
        return Status::OK;
    }
    if (65 != key.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }
//    bytes infinity_point(65);
//    if (infinity_point == key) {
//        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
//    }
    // check whether private key has been set
    if (!IsDecryptor()) {
        ossl_evp_pkey_.reset(EccKeyBytes2EvpPkey(key, NID_X9_62_prime256v1, true));
        if (!ossl_evp_pkey_) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed to convert bytes to EVP_PKEY");
        }
    }

    pubkey_ = key;

    return Status::OK;
}

Status OsslEccR1PkeyCipherV1::SetKeypair(const Keypair& keypair) {
    if (KeyType::KEY_ECCR1_PKCS8 != keypair.type_) {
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

Status OsslEccR1PkeyCipherV1::GetPubkey(bytes& pubkey) {
    KeyType type = KeyType::KEY_ECCR1_PKCS8;
    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "no public key");
    pubkey.resize(pubkey_.size() + 2);
    pubkey[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey[1] = uint8_t((uint16_t)type & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey.begin() + 2);
    return Status::OK;
}

Status OsslEccR1PkeyCipherV1::Encrypt(bytes const &plaintext, bytes &ciphertext) {
    if (plaintext.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (plaintext.size() > ASN1Short - RLength - 2) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PLAINTEXT, "PLAINTEXT TOO LONG ");
    }

    if (!IsEncryptor()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
    }

    EC_GROUP* ec_group = GetCurveByName(NID_X9_62_prime256v1);

    bytes R_bytes;
    R_bytes.resize(65);

    // k and R = kG
    EC_KEY_Ptr ec_key(GenerateEcKey(NID_X9_62_prime256v1));
    if (ec_key == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

//    ret = EC_POINT_get_affine_coordinates(ec_group,
//                                          EC_KEY_get0_public_key(ec_key.get()),kG_x.get(), nullptr, nullptr);
//    int skey_bytes_len = BN_bn2binpad(kG_x.get(), skey.data(), skey_len);
    const EC_POINT* R_ptr = EC_KEY_get0_public_key(ec_key.get());
    if (nullptr == R_ptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    size_t R_bytes_len = EC_POINT_point2oct(ec_group, R_ptr, POINT_CONVERSION_UNCOMPRESSED,
                                             R_bytes.data(), R_bytes.size(), nullptr);
    if (R_bytes_len != 65) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    // Get k
    const BIGNUM *k = EC_KEY_get0_private_key(ec_key.get());

    // Get kQ
    bytes kQ;
    EC_POINT_Ptr kQ_ptr(EC_POINT_new(ec_group));
//    const EC_POINT* Q_pt = EC_KEY_get0_public_key(ossl_ec_key_raw_);
    EC_POINT_Ptr Q_ptr(EC_POINT_new(ec_group));
    int ret = EC_POINT_oct2point(ec_group, Q_ptr.get(), pubkey_.data(), 65, nullptr);
    if (ret != 1) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    ret = EC_POINT_mul(ec_group, kQ_ptr.get(), nullptr, Q_ptr.get(), k, nullptr);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    Status ms;
    ms = EcPoint2Bytes(kQ_ptr.get(), NID_X9_62_prime256v1, kQ);
    if (!ms.ok()) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    if ((65 != kQ.size())|| (0x04 != kQ[0])) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    // raw ciphertext: 0x30 || raw_ciphertext_length || R(suppose to be 65 bytes) || 0x04 || payload length(<= 64) || payload
    auto payload_len = plaintext.size();
//    if (payload_len > 255) {
//        return STATUS(ErrorCode::CRYPTO_INVALID_PLAINTEXT, "PAYLOAD TOO LONG");
//    }
    bytes raw_ciphertext(2 + RLength + 2 + payload_len);
    raw_ciphertext[0] = (uint8_t)(0x30);
    raw_ciphertext[1] = (uint8_t)(RLength + 2 + payload_len);
    raw_ciphertext[2] = (uint8_t)(0x03);
    raw_ciphertext[3] = (uint8_t)(0x42);
    raw_ciphertext[4] = (uint8_t)(0x00);
    std::copy_n(R_bytes.begin(), 65, raw_ciphertext.begin() + 2 + 3);
    raw_ciphertext[2 + RLength] = (uint8_t)(0x04);
    raw_ciphertext[2 + RLength + 1] = (uint8_t)(payload_len);

    // KDF && MASK
    int count = (uint8_t)(payload_len)  >> 5;
    int reminder = (uint8_t)(payload_len) & 0x1F;
    bytes mask;
    bytes message = std::move(kQ);
    message.resize(65 + 1);
    h256 hash;
    for (int i = 0; i < count; i++) {
        message[65] = i;
        hash = Digester::Digest(message);
        mask = hash.asBytes();

        for (int j = 0; j < 32; j++) {
            raw_ciphertext[2 + RLength + 2 + i * 32 + j] = plaintext[i * 32 + j] ^ mask[j];
        }
    }
    message[65] = count;
    hash = Digester::Digest(message);
    mask = hash.asBytes();
    for (int i = 0; i < reminder; i++) {
        raw_ciphertext[2 + RLength + 2 + count * 32 + i] = plaintext[count * 32 + i] ^ mask[i];
    }

    // Encode
    AlgoId algo = AlgoId::PKEY_CIPHER_ECCR1_LOCAL_V1;
    KeyType type = KeyType::KEY_ECCR1_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
//    bytes pubkey_fp = PkeyCiphertext::CalcPubkeyFingerprint(pubkey_encoded);
    PkeyCiphertext pkcipher_v1(algo, pubkey_encoded, raw_ciphertext);
    ciphertext = pkcipher_v1.ToBytes();

    return Status::OK;
}

Status OsslEccR1PkeyCipherV1::Decrypt(bytes const &ciphertext, bytes &plaintext) {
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

    if (AlgoId::PKEY_CIPHER_ECCR1_LOCAL_V1 != pkeycipher_v1.algo_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Not a ECCR1 ciphertext");
    }

    bytes raw_ciphertext = pkeycipher_v1.ciphertext_;
    // || (raw_ciphertext[1] > 65 + 2 + 255) keep for length extention
    if (0x30 != raw_ciphertext[0]) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "INVALID CIPHERTEXT");
    }

    bytes R_bytes(raw_ciphertext.begin() + 2 + 3, raw_ciphertext.begin() + 2 + 3 + 65);
    int ret;
    EC_GROUP *curve = GetCurveByName(NID_X9_62_prime256v1);
    if (curve == nullptr)
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    EC_POINT_Ptr R_pt(EC_POINT_new(curve));
    if (R_pt == nullptr)
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");

    ret = EC_POINT_oct2point(curve, R_pt.get(), R_bytes.data(), 65, nullptr);
    if (ret != 1) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    EC_POINT_Ptr kQ_pt(EC_POINT_new(curve));
    if (kQ_pt == nullptr)
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");

    BIGNUM_Ptr privkey_bn(BN_new());
    if (!privkey_bn)
        return Status::UNKNOWN;
    if (nullptr == BN_bin2bn(privkey_.data(), 32, privkey_bn.get())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EC_POINT_mul(curve, kQ_pt.get(), nullptr, R_pt.get(), privkey_bn.get(), nullptr);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    bytes kQ_bytes(65);
    size_t len = EC_POINT_point2oct(curve, kQ_pt.get(), POINT_CONVERSION_UNCOMPRESSED, kQ_bytes.data(), 65, nullptr);
    if (65 != len) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    auto plaintext_length = raw_ciphertext[2 + RLength + 1];
    // Explicit < 256
    plaintext.resize(plaintext_length);

//    for (int i = 0; i < plaintext_length; i++) {
//        plaintext[i] = raw_ciphertext[2 + 65 + 2 + i] ^ kQ_bytes[1 + i];
//    }
    // KDF && MASK
    int count = (uint8_t)(plaintext_length)  >> 5;
    int reminder = (uint8_t)(plaintext_length) & 0x1F;
    bytes mask;
    bytes message = std::move(kQ_bytes);
    message.resize(65 + 1);
    h256 hash;
    for (int i = 0; i < count; i++) {
        message[65] = i;
        hash = Digester::Digest(message);
        mask = hash.asBytes();

        for (int j = 0; j < 32; j++) {
            plaintext[i * 32 + j] = raw_ciphertext[2 + RLength + 2 + i * 32 + j] ^ mask[j];
        }
    }
    message[65] = count;
    hash = Digester::Digest(message);
    mask = hash.asBytes();
    for (int i = 0; i < reminder; i++) {
        plaintext[count * 32 + i] = raw_ciphertext[2 + RLength + 2 + count * 32 + i] ^ mask[i];
    }

    return Status::OK;

}

} // namespace mycrypto
} // namespace cubenet
