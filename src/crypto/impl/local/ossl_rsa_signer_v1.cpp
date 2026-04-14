// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_rsa_signer_v1.h"

#include <utility>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {

const int EncodedRSA2048SignatureLen = 262;
const int DefaultSignatureLen = 256; // ASN1

OsslRsaKeypairV1::OsslRsaKeypairV1(EVP_PKEY_Ptr &ossl_evp_pkey)
        : ossl_evp_pkey_(std::move(ossl_evp_pkey)) {

}

bool OsslRsaKeypairV1::IsVerifier() {
    return !!ossl_evp_pkey_;
}

bool OsslRsaKeypairV1::IsSigner() {
    return !privkey_.empty();
}
    // for raw key
Status OsslRsaKeypairV1::SetPrivkey(const bytes& key) {
    if (key.size() < 256) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "Invalid private key");
    }
    ossl_evp_pkey_.reset(RsaKeyBytes2EvpPkey(key, false));
    if (ossl_evp_pkey_ == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to convert bytes to EVP_PKEY");
    }
    privkey_ = key;
    bytes pubkey;
    Status ms = GetPubkey(pubkey);
    if (!ms.ok()) {
        return ms;
    }
    bytes raw_pubkey(pubkey.begin() + 2, pubkey.end());
    pubkey_ = std::move(raw_pubkey);
    return Status::OK;
}

    // for raw key
Status OsslRsaKeypairV1::SetPubkey(const bytes& key) {
    if (key.size() < 256) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
    }
    if (!ossl_evp_pkey_) {
        ossl_evp_pkey_.reset(RsaKeyBytes2EvpPkey(key, true));
        if (ossl_evp_pkey_ == nullptr) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error");
        }
    }

    pubkey_ = key;
    return Status::OK;
}

Status OsslRsaKeypairV1::SetKeypair(const Keypair& keypair) {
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

Status OsslRsaKeypairV1::GetPubkey(bytes& pubkey) {
    KeyType type = KeyType::KEY_RSA2048_PKCS8;
    if (!IsVerifier())
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "no public key");
    if (pubkey_.empty()) {
        int der_len = i2d_PUBKEY(ossl_evp_pkey_.get(), nullptr);
        if (der_len < 0) {
            return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "open ssl error:fail to get pubkey-der");
        }
        pubkey_.resize(der_len);
        byte *pubkey_ptr = pubkey_.data();
        i2d_PUBKEY(ossl_evp_pkey_.get(), &pubkey_ptr);
    }
    pubkey.resize(pubkey_.size() + 2);
    pubkey[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey[1] = uint8_t((uint16_t)type & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey.begin() + 2);
    return Status::OK;
}

Status OsslRsaKeypairV1::Sign(bytes const &message, bytes &sig) {
    if (32 != message.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (!IsSigner()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
    }
    // USE EVP_PKEY, so hash message twice indeed
    size_t sig_len = DefaultSignatureLen;
    bytes raw_sig;
    int ret;

    EVP_PKEY_CTX_Ptr ctx(EVP_PKEY_CTX_new(ossl_evp_pkey_.get(), nullptr));
    if (nullptr == ctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EVP_PKEY_sign_init(ctx.get());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    ret = EVP_PKEY_CTX_set_rsa_padding(ctx.get(), RSA_PKCS1_PADDING);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

//    ret = EVP_PKEY_CTX_set_signature_md(ctx.get(), EVP_sha256());
//    if (1 != ret) {
//        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
//    }

//    ret = EVP_PKEY_sign(ctx, nullptr, &sig_len, message.data(), 32);
//    if (1 != ret) {
//        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
//    }

    raw_sig.resize(sig_len);
    ret = EVP_PKEY_sign(ctx.get(), raw_sig.data(), &sig_len, message.data(), 32);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Sign failed");
    }
    if (DefaultSignatureLen != sig_len) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Sign failed");
    }

    AlgoId algo = AlgoId::SIGNER_RSA_LOCAL_V1;
    KeyType type = KeyType::KEY_RSA2048_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
//    bytes pubkey_fp = PkeySignature::CalcPubkeyFingerprint(pubkey_encoded);
    PkeySignature sig_v1(algo, pubkey_encoded, raw_sig);
    sig = sig_v1.ToBytes();

    return Status::OK;
}

Status OsslRsaKeypairV1::Verify(bytes const &sig, bytes const &message) {
    if (32 != message.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "message to be signed must be 32-bytes.");
    }

    if (EncodedRSA2048SignatureLen != sig.size()) {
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

    if (AlgoId::SIGNER_RSA_LOCAL_V1 != sig_st.algo_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Not a RSA signature");
    }

    KeyType type = KeyType::KEY_RSA2048_PKCS8;
    bytes pubkey_encoded(2 + pubkey_.size());
    pubkey_encoded[0] = uint8_t(((uint16_t)type >> 8) & 0xff);
    pubkey_encoded[1] = uint8_t((uint16_t)type  & 0xff);
    std::copy_n(pubkey_.begin(), pubkey_.size(), pubkey_encoded.begin() + 2);
    bytes pubkey_hash(Digester::Digest(pubkey_encoded).asBytes());
    if (!std::equal(sig_st.pubkeyfp_.begin(), sig_st.pubkeyfp_.end(), pubkey_hash.begin())) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "PUBLIC KEY NOT MATCH");
    }

    EVP_PKEY_CTX_Ptr ctx(EVP_PKEY_CTX_new(ossl_evp_pkey_.get(), nullptr));
    if (nullptr == ctx) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

    int ret;
    ret = EVP_PKEY_verify_init(ctx.get());
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
    }

//    ret = EVP_PKEY_CTX_set_signature_md(ctx.get(), EVP_sha256());
//    if (1 != ret) {
//        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "UNKNOWN ERROR");
//    }

    bytes raw_sig = sig_st.sig_;
    ret = EVP_PKEY_verify(ctx.get(), raw_sig.data(), raw_sig.size(), message.data(), 32);
    if (1 != ret) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "VERIFY FAILED");
    }


    return Status::OK;

}

Status OsslRsaKeypairV1::Recover(bytes const &sig, bytes const &msg, bytes &pubkey) {
    return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "NOT SUPPORTED,  USE PUBLICKEY FINGERPRINT DIRECTLY");
}

}  // namespace mycrypto
}  // namespace cubenet
