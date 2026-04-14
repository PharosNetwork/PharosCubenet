// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "src/crypto/impl/local/ossl_ecck1_envelope_sgx.h"
#include "./ossl_aes_gcm_cipher_v1.h"

#include "src/crypto/impl/openssl_helpers.h"
#include "src/crypto/mycrypto.h"

#include <openssl/evp.h>
#include <openssl/rand.h>

namespace cubenet {
namespace mycrypto {
//    R||tag||msg
const int SealedKeyLen = 65 + 12 + 16 + 16;
const int AES_128_KEY_LEN = 16;

namespace {

struct Ciphertext {
    uint16_t count_;
    std::vector<bytes> sealed_k_list_;  // r1 : 2 + 65 + 2 + 16 bytes each
    bytes encrypted_;

    Status FromBytes(bytes const& in);

    bytes ToBytes();
};

Status Ciphertext::FromBytes(bytes const& in) {
    int offset = 0;
    // note min length adapt: 1 public key
    if (in.size() < 4) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext");
    }
    count_ = in[0] & 0x03;
    if ((uint8_t)(0x01) != count_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext");
    }

    if ((uint8_t)(0x40) != in[1]) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext");
    }

    offset = 2;

    // wj107526 modify, waiting to comfirm by wenzhang
    if (static_cast<int>(in.size()) < static_cast<int>((offset + count_ * SealedKeyLen + SymCiphertext::min_len_))) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");
    }

    for (int index = 0; index < count_; ++index) {
        bytes sealed_k(in.data() + offset, in.data() + offset + SealedKeyLen);
        offset += SealedKeyLen;
        sealed_k_list_.push_back(std::move(sealed_k));
    }
    //    offset += SealedK::GetLength();
    encrypted_.assign(in.data() + offset, in.data() + in.size());
    return Status::OK;
}

bytes Ciphertext::ToBytes() {
    int offset = 0;
    bytes r(2 + count_ * SealedKeyLen + encrypted_.size());

    r.at(0) = (uint8_t)(count_ & 0x03);
    r.at(1) = (uint8_t)(0x40);
    offset = 2;

    for (int index = 0; index < count_; ++index) {
        bytes sealed_k_bytes = sealed_k_list_[index];
        if (SealedKeyLen != sealed_k_bytes.size()) {
            return bytes();
        }
        std::copy_n(sealed_k_bytes.begin(), sealed_k_bytes.size(), r.begin() + offset);
        offset += SealedKeyLen;
    }

    std::copy_n(encrypted_.begin(), encrypted_.size(), r.begin() + offset);

    return r;
}

}  // namespace

bool OsslEccK1EnvelopeSGX::IsEncryptor() {
    return !pubkey_list_.empty();
}

bool OsslEccK1EnvelopeSGX::IsDecryptor() {
    return !privkey_.empty();
}

Status OsslEccK1EnvelopeSGX::SetPubkeyList(std::vector<bytes> pubkey_list) {
    KeyOperatorPtr key_op = Utils::GetKeyOperator();

    if (1 != pubkey_list.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid pubkeylist");
    }

    if (64 != pubkey_list[0].size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid pubkeylist");
    }
    pubkey_list_ = std::move(pubkey_list);

    return Status::OK;
}

Status OsslEccK1EnvelopeSGX::SetPrivkey(Keypair const& keypair) {
    bytes key = keypair.privkey_id_;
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
    ossl_evp_pkey_.reset(EccKeyBytes2EvpPkey(key, NID_secp256k1, false));
    if (!ossl_evp_pkey_) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed to convert bytes to EVP_PKEY");
    }

    ossl_ec_key_raw_ = EVP_PKEY_get0_EC_KEY(ossl_evp_pkey_.get());
    privkey_ = key;
    return Status::OK;
}

Status OsslEccK1EnvelopeSGX::EnvelopeSeal(bytes const& plaintext, bytes const& secret_key, bytes& ciphertext) {
    Ciphertext ciphertext_st;
    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "NO PUBLIC KEY IN PUBLICKEY LIST");
    // encrypt transaction data
    bytes user_skey(AES_128_KEY_LEN);
    user_skey = secret_key;
    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_AES_GCM_LOCAL_V1);
    if (!cipher) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_AES_GCM_LOCAL_V1 cipher");
    }

    Status ms = cipher->SetKey(user_skey);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }

    bytes ciphertext_aes;
    ms = cipher->Encrypt(plaintext, ciphertext_aes);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    // remove prefix for sgx
    bytes ciphertext_raw;
    ciphertext_raw.resize(ciphertext_aes.size() - 2);
    std::copy_n(ciphertext_aes.begin() + 2, ciphertext_aes.size() - 2, ciphertext_raw.begin());

    ciphertext_st.encrypted_ = std::move(ciphertext_raw);
    ciphertext_st.count_ = pubkey_list_.size();

    bytes encrypted_k;

    EC_GROUP* ec_group = GetCurveByName(NID_secp256k1);

    bytes R_bytes;
    R_bytes.resize(65);

    // k and R = kG
    EC_KEY_Ptr ec_key(GenerateEcKey(NID_secp256k1));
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

    size_t R_bytes_len =
        EC_POINT_point2oct(ec_group, R_ptr, POINT_CONVERSION_UNCOMPRESSED, R_bytes.data(), R_bytes.size(), nullptr);
    if (R_bytes_len != 65) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    // Get k
    const BIGNUM* k = EC_KEY_get0_private_key(ec_key.get());

    // Get kQ
    bytes kQ;
    EC_POINT_Ptr kQ_ptr(EC_POINT_new(ec_group));
    bytes pubkey = pubkey_list_[0];
    EC_POINT_Ptr Q_pt(Bytes2EcPoint(pubkey, NID_secp256k1));
    if (nullptr == Q_pt) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "INVALID PUBLICKEY");
    }
    int ret = EC_POINT_mul(ec_group, kQ_ptr.get(), nullptr, Q_pt.get(), k, nullptr);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ms = EcPoint2Bytes(kQ_ptr.get(), NID_secp256k1, kQ);
    if (!ms.ok()) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    if ((65 != kQ.size()) || (0x04 != kQ[0])) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    bytes z(kQ.begin() + 1, kQ.begin() + 33);
    z.resize(32 + 4);
    bytes counter = fromHex("0x00000001");
    std::copy_n(counter.begin(), 4, z.begin() + 32);
    h256 hash = Digester::DigestWithType(z, DigestType::SHA256);
    bytes hash_bytes = hash.asBytes();
    bytes inter_skey(hash_bytes.begin(), hash_bytes.begin() + 16);
    ms = cipher->SetKey(inter_skey);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }
    bytes sealedk_aes;
    ms = cipher->Encrypt(user_skey, sealedk_aes);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    // adapted for sgx
    bytes sealedk_aes_full(R_bytes);
    sealedk_aes_full.resize(SealedKeyLen);
    std::copy_n(sealedk_aes.begin() + 2, 12 + 16 + 16, sealedk_aes_full.begin() + 65);
    ciphertext_st.sealed_k_list_.push_back(sealedk_aes_full);

    ciphertext = ciphertext_st.ToBytes();
    if (ciphertext.empty()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }

    return Status::OK;
}

Status OsslEccK1EnvelopeSGX::EnvelopeOpen(bytes const& ciphertext, bytes const& secret_key, bytes& plaintext) {
    Ciphertext ciphertext_st;
    if (!IsDecryptor() && secret_key.empty())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkCihper has no private key");

    Status ms = ciphertext_st.FromBytes(ciphertext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }

    // adapted for sgx
    AlgoId algoid = AlgoId::CIPHER_AES_GCM_LOCAL_V1;
    bytes aes_ciphertext_encoded;
    aes_ciphertext_encoded.resize(ciphertext_st.encrypted_.size() + 2);
    aes_ciphertext_encoded[0] = uint8_t(((uint16_t)algoid >> 8) & 0xff);
    aes_ciphertext_encoded[1] = uint8_t((uint16_t)algoid & 0xff);
    std::copy_n(ciphertext_st.encrypted_.begin(), ciphertext_st.encrypted_.size(), aes_ciphertext_encoded.begin() + 2);

    bytes user_skey(AES_128_KEY_LEN);
    user_skey = secret_key;
    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_AES_GCM_LOCAL_V1);
    if (!cipher) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_AES_GCM_LOCAL_V1)");
    }

    if (!secret_key.empty()) {
        Status ms = cipher->SetKey(user_skey);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
        }
        ms = cipher->Decrypt(aes_ciphertext_encoded, plaintext);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
        }
        return Status::OK;
    }

    bytes raw_ciphertext = ciphertext_st.sealed_k_list_[0];

    bytes R_bytes(raw_ciphertext.begin(), raw_ciphertext.begin() + 65);
    bytes raw_sealed_aesk(raw_ciphertext.begin() + 65, raw_ciphertext.end());
    bytes sealed_aesk;
    sealed_aesk.resize(raw_sealed_aesk.size() + 2);
    sealed_aesk[0] = uint8_t(((uint16_t)algoid >> 8) & 0xff);
    sealed_aesk[1] = uint8_t((uint16_t)algoid & 0xff);
    std::copy_n(raw_sealed_aesk.begin(), raw_sealed_aesk.size(), sealed_aesk.begin() + 2);
    int ret;
    EC_GROUP* curve = GetCurveByName(NID_secp256k1);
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

    bytes z(kQ_bytes.begin() + 1, kQ_bytes.begin() + 33);
    z.resize(32 + 4);
    bytes counter = fromHex("0x00000001");
    std::copy_n(counter.begin(), 4, z.begin() + 32);
    h256 hash = Digester::DigestWithType(z, DigestType::SHA256);
    bytes hash_bytes = hash.asBytes();
    bytes inter_skey(hash_bytes.begin(), hash_bytes.begin() + 16);

    ms = cipher->SetKey(inter_skey);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }

    bytes key_aes;
    ms = cipher->Decrypt(sealed_aesk, key_aes);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    if (AES_128_KEY_LEN != key_aes.size()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }

    ms = cipher->SetKey(key_aes);
    if (!ms.ok())
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    ms = cipher->Decrypt(aes_ciphertext_encoded, plaintext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    return Status::OK;
}

}  // namespace mycrypto
}  // namespace cubenet
