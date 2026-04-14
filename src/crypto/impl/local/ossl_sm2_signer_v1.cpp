// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_sm2_signer_v1.h"

#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"

#include <utility>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {
const int SM2SignatureMaxLen = 78; // ASN1 + algoid + fp
// const int SM2SignatureMinLen = 76; // ASN1
const int SM2DefaultIdLen = 16;
const bytes SM2DefaultId = {0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38,
                            0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38};

bool OsslSm2SignerV1::IsSigner() {
    if (!ossl_evp_pkey_ || !ossl_ec_key_raw_)
        return false;
    return (EC_KEY_get0_private_key(ossl_ec_key_raw_) != nullptr);
}

bool OsslSm2SignerV1::IsVerifier() {
    return !!ossl_evp_pkey_;
}

Status OsslSm2SignerV1::SetPrivkey(const bytes& key) {
    int ret;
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
    // for raw pubkey
Status OsslSm2SignerV1::SetPubkey(const bytes& key) {
    if (65 != key.size() || 0x04 != key[0]) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }

    if (IsVerifier()) {
        pubkey_ = key;
        return Status::OK;
    }
//    bytes infinity_point(65);
//    if (infinity_point == key) {
//        return false;
//    }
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
    pubkey_ = key;

    return Status::OK;
}

Status OsslSm2SignerV1::SetKeypair(const Keypair& keypair) {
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

Status OsslSm2SignerV1::GetPubkey(bytes& pubkey) {
    KeyType type = KeyType::KEY_SM2_PKCS8;
    if (!IsVerifier())
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "no public key");
    pubkey.resize(pubkey_.size() + 2);
    pubkey[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey[1] = uint8_t((uint16_t)type & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey.begin() + 2);
    return Status::OK;
}

Status OsslSm2SignerV1::Sign(bytes const &message, bytes &sig) {
    if (32 != message.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (!IsSigner()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
    }
    // USE EVP_PKEY, so use SM3 again, so hash message twice indeed
    size_t sig_len = 0;
    bytes raw_sig;
    int ret;

    EVP_MD_CTX_Ptr md_ctx(EVP_MD_CTX_new());
    if (nullptr == md_ctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    EVP_PKEY_CTX_Ptr sctx(EVP_PKEY_CTX_new(ossl_evp_pkey_.get(), nullptr));
    if (nullptr == sctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    EVP_MD_CTX_set_pkey_ctx(md_ctx.get(), sctx.get());

    ret = EVP_PKEY_CTX_set1_id(sctx.get(), SM2DefaultId.data(), SM2DefaultIdLen);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EVP_DigestSignInit(md_ctx.get(), nullptr, EVP_sm3(), nullptr, ossl_evp_pkey_.get());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EVP_DigestSign(md_ctx.get(), nullptr, &sig_len, message.data(), message.size());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    raw_sig.resize(sig_len);
    ret = EVP_DigestSign(md_ctx.get(), raw_sig.data(), &sig_len, message.data(), message.size());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    // hard to get here?
    if (raw_sig.size() > sig_len) {
        raw_sig.resize(sig_len);
    }

    AlgoId algo = AlgoId::SIGNER_SM2_LOCAL_V1;
    KeyType type = KeyType::KEY_SM2_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
//    bytes pubkey_fp = PkeySignature::CalcPubkeyFingerprint(pubkey_encoded);
    PkeySignature sig_v1(algo, pubkey_encoded, raw_sig);
    sig = sig_v1.ToBytes();

    return Status::OK;
}

Status OsslSm2SignerV1::Verify(bytes const &sig, bytes const &message) {
    if (32 != message.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (SM2SignatureMaxLen < sig.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Invalid signature");
    }

    if (!IsVerifier()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no public key");
    }

    // No calculate public key fingerprints for performance reason
    Status ms;
    PkeySignature sig_st;
    ms = sig_st.FromBytes(sig);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, ms);
    }

    if (AlgoId::SIGNER_SM2_LOCAL_V1 != sig_st.algo_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Not a SM2 signature");
    }

    KeyType type = KeyType::KEY_SM2_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
    bytes pubkey_hash(Digester::Digest(pubkey_encoded).asBytes());
    if (!std::equal(sig_st.pubkeyfp_.begin(), sig_st.pubkeyfp_.end(), pubkey_hash.begin())) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "PUBLIC KEY NOT MATCH");
    }


    int ret;

    EVP_MD_CTX_Ptr md_ctx(EVP_MD_CTX_new());
    if (nullptr == md_ctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    EVP_PKEY_CTX_Ptr sctx(EVP_PKEY_CTX_new(ossl_evp_pkey_.get(), nullptr));
    if (nullptr == sctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EVP_PKEY_CTX_set1_id(sctx.get(), SM2DefaultId.data(), SM2DefaultIdLen);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }
    EVP_MD_CTX_set_pkey_ctx(md_ctx.get(), sctx.get());

    ret = EVP_DigestVerifyInit(md_ctx.get(), nullptr, EVP_sm3(), nullptr, ossl_evp_pkey_.get());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    bytes raw_sig = sig_st.sig_;
    ret = EVP_DigestVerify(md_ctx.get(), raw_sig.data(), raw_sig.size(), message.data(), message.size());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    return Status::OK;
}

Status OsslSm2SignerV1::Recover(bytes const &sig, bytes const &msg, bytes &pubkey) {
    return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "UNABLE TO RECOVER PUBLICKEY FROM SM2 SIGNATURE, USE PUBLICKEY FINGERPRINT DIRECTLY");
}

}  // namespace mycrypto
}  // namespace cubenet
