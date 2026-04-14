// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_eccr1_signer_v1.h"

namespace cubenet {
namespace mycrypto {

// static const std::string HALF_OF_P256_ORDER = "7fffffff800000007fffffffffffffffde737d56d38bcf4279dce5617e3192a8";
const int ECCR1SignatureMaxLen = 78;
bool OsslEccR1SignerV1::IsSigner() {
    if (!ossl_ec_key_raw_)
        return false;
    return (EC_KEY_get0_private_key(ossl_ec_key_raw_.get()) != nullptr);
}

bool OsslEccR1SignerV1::IsVerifier() {
    return !!ossl_ec_key_raw_;
}

Status OsslEccR1SignerV1::SetPrivkey(const bytes &key) {
    if (32 != key.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
    }
    bytes zero(32);
    if (zero == key) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
    }
    if (IsSigner()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "Already has private key set");
    }

    int ret;

    EC_GROUP *curve_ptr = GetCurveByName(NID_X9_62_prime256v1);
    if (curve_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
    if (ec_key_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    // dup ec group
    ret = EC_KEY_set_group(ec_key_ptr.get(), curve_ptr);
    if (ret != 1) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    ret = EC_KEY_oct2priv(ec_key_ptr.get(), key.data(), key.size());
    if (ret == 1) {
        EC_POINT_Ptr ec_point_ptr(EcMultiply(EC_KEY_get0_private_key(ec_key_ptr.get()), NID_X9_62_prime256v1));
        if (ec_point_ptr)
            ret = EC_KEY_set_public_key(ec_key_ptr.get(), ec_point_ptr.get());
    }
    if (ret != 1) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ossl_ec_key_raw_ = std::move(ec_key_ptr);
    privkey_ = key;
    return Status::OK;
}

Status OsslEccR1SignerV1::SetPubkey(const bytes &key) {
    if (65 != key.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }

    if (IsVerifier()) {
        pubkey_ = key;
        return Status::OK;
    }


    int ret;

    EC_GROUP *curve_ptr = GetCurveByName(NID_X9_62_prime256v1);
    if (curve_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    // dup ec group
    EC_KEY_Ptr ec_key_ptr(EC_KEY_new());
    if (ec_key_ptr == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    ret = EC_KEY_set_group(ec_key_ptr.get(), curve_ptr);
    if (ret != 1) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EC_KEY_oct2key(ec_key_ptr.get(), key.data(), key.size(), nullptr);
    if (ret != 1) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ossl_ec_key_raw_ = std::move(ec_key_ptr);
    pubkey_ = key;

    return Status::OK;
}

Status OsslEccR1SignerV1::SetKeypair(const Keypair& keypair) {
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

Status OsslEccR1SignerV1::GetPubkey(bytes& pubkey) {
    KeyType type = KeyType::KEY_ECCR1_PKCS8;
    if (!IsVerifier())
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "no public key");
    pubkey.resize(pubkey_.size() + 2);
    pubkey[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey[1] = uint8_t((uint16_t)type & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey.begin() + 2);
    return Status::OK;
}

Status OsslEccR1SignerV1::Sign(bytes const &message, bytes &sig) {
    if (32 != message.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (!IsSigner()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
    }
    // There's no hash cause of USING ECDSA_sign
    unsigned int sig_len = 0;
    bytes raw_sig;
    sig_len = ECDSA_size(ossl_ec_key_raw_.get());
    raw_sig.resize(sig_len);
    int ret = ECDSA_sign(0, message.data(), 32, raw_sig.data(), &sig_len, ossl_ec_key_raw_.get());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail to sign");
    }
    if (raw_sig.size() > sig_len) {
        raw_sig.resize(sig_len);
    }

    // Canonicalize
    // may never happen, no need to check again
    if (((uint8_t)(48) != raw_sig[0]) || ((uint8_t)(0x02) != raw_sig[2])
                                      || (static_cast<size_t>(raw_sig[1]) + 2 != raw_sig.size())
                                      || (raw_sig[1] <= raw_sig[3])) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "INVALID SIGNATURE");
    }

    uint8_t offset = 2 + 2 + raw_sig[3];
    if (((uint8_t)(0x02) != raw_sig[offset]) || (raw_sig[1] != 4 + raw_sig[3] + raw_sig[offset + 1])) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "INVALID SIGNATURE");
    }
    bytes s(raw_sig.begin()+ offset + 2, raw_sig.end());
    BIGNUM_Ptr s_bn(BN_new());
    if (!s_bn)
        return Status::UNKNOWN;
    if (nullptr == BN_bin2bn(s.data(), s.size(), s_bn.get())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    const EC_GROUP *group = EC_KEY_get0_group(ossl_ec_key_raw_.get());
    if (nullptr == group) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    const BIGNUM *order(EC_GROUP_get0_order(group));
    BIGNUM_Ptr order_half(BN_new());
    if (nullptr == order_half) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = BN_rshift1(order_half.get(), order);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = BN_ucmp(s_bn.get(), order_half.get());
    if (1 == ret) {
        BIGNUM_Ptr negative_s_bn(BN_new());
        if (!BN_sub(negative_s_bn.get(), order, s_bn.get())) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
        }

        bytes negative_s;
        int bn_len = BN_num_bytes(negative_s_bn.get());
        if (bn_len < 0) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
        }
        negative_s.resize(bn_len);
        int bin_len = BN_bn2binpad(negative_s_bn.get(), negative_s.data(), bn_len);
        if (bn_len > bin_len) {
            negative_s.resize(bin_len);
        }

        if (negative_s[0] > 0x7F) {
            negative_s.insert(negative_s.begin(), 0x00);
        }

        // may never happen
        if (raw_sig[offset + 1] < negative_s.size()) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
        }

        std::copy_n(negative_s.begin(), negative_s.size(), raw_sig.begin() + offset + 2);
        if (raw_sig[offset + 1] > negative_s.size()) {
            raw_sig[offset + 1] = (uint8_t)(negative_s.size());
            raw_sig[1] = 4 + raw_sig[3] + raw_sig[offset + 1];
            raw_sig.resize(raw_sig[1] + 2);
        }
    }

    // Encode
    AlgoId algo = AlgoId::SIGNER_ECCR1_LOCAL_V1;
    KeyType type = KeyType::KEY_ECCR1_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
//    bytes pubkey_fp = PkeySignature::CalcPubkeyFingerprint(pubkey_encoded);
    PkeySignature sig_v1(algo, pubkey_encoded, raw_sig);
    sig = sig_v1.ToBytes();

    return Status::OK;
}

Status OsslEccR1SignerV1::Verify(bytes const &sig, bytes const &message) {
    if (32 != message.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (ECCR1SignatureMaxLen < sig.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "INVALID SIGNATURE");
    }

    if (!IsVerifier()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "SIGNER HAS NO PUBLICKEY");
    }

    // No calculate public key fingerprints for performance reason
    Status ms;
    PkeySignature sig_st;
    ms = sig_st.FromBytes(sig);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, ms);
    }

    if (AlgoId::SIGNER_ECCR1_LOCAL_V1 != sig_st.algo_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "NOT A ECCR1 SIGNATURE");
    }
    bytes raw_sig = sig_st.sig_;

    KeyType type = KeyType::KEY_ECCR1_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
    bytes pubkey_hash(Digester::Digest(pubkey_encoded).asBytes());
    if (!std::equal(sig_st.pubkeyfp_.begin(), sig_st.pubkeyfp_.end(), pubkey_hash.begin())) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "PUBLIC KEY NOT MATCH");
    }

    // check canonicalization
    uint8_t offset = 2 + 2 + raw_sig[3];
    bytes s(raw_sig.begin()+ offset + 2, raw_sig.end());

    const EC_GROUP *group = EC_KEY_get0_group(ossl_ec_key_raw_.get());
    if (nullptr == group) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    const BIGNUM *order(EC_GROUP_get0_order(group));
    BIGNUM_Ptr order_half(BN_new());
    if (nullptr == order_half) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    int ret = BN_rshift1(order_half.get(), order);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    BIGNUM_Ptr s_bn(BN_new());

    if (nullptr == BN_bin2bn(s.data(), 32, s_bn.get())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = BN_ucmp(order_half.get(), s_bn.get());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "VERIFY FAILED");
    }

    ret = ECDSA_verify(0, message.data(), 32, raw_sig.data(), raw_sig.size(), ossl_ec_key_raw_.get());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "VERIFY FAILED");
    }

    return Status::OK;
}

Status OsslEccR1SignerV1::Recover(bytes const &sig, bytes const &msg, bytes &pubkey) {
    return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "PLEASE USE PUBLICKEY FINGERPRINT DIRECTLY");
}

}  // namespace mycrypto
}  // namespace cubenet
