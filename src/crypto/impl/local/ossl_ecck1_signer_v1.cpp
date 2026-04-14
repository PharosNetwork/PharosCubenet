// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_ecck1_signer_v1.h"

#include <utility>
#include <memory>

#include <secp256k1.h>
#include <secp256k1_recovery.h>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"

namespace cubenet {
namespace mycrypto {

static const u256 kSecp256k1N("115792089237316195423570985008687907852837564279074904382605163141518161494337");

secp256k1_context const *GetContext() {
    static std::unique_ptr<secp256k1_context, decltype(&secp256k1_context_destroy)> ctx{
            secp256k1_context_create(SECP256K1_CONTEXT_SIGN | SECP256K1_CONTEXT_VERIFY), &secp256k1_context_destroy};
    return ctx.get();
}

using Signature = h520;

struct SignatureStruct {
    SignatureStruct() = default;

    explicit SignatureStruct(Signature const& sig) {
        *reinterpret_cast<h520*>(this) = sig;
    }

    SignatureStruct(h256 const& r, h256 const& s, byte v) : r_(r), s_(s), v_(v) {
    }

    operator Signature() const {
        return *(h520 const*)this;
    }

//    bool IsValid() const;

    h256 r_;
    h256 s_;
    byte v_ = 0;
};

// bool SignatureStruct::IsValid() const {
//     bool ret = false;
//     try {
//         static const h256 kSMax{"0xfffffffffffffffffffffffffffffffebaaedce6af48a03bbfd25e8cd0364141"};
//         static const h256 kSZero;
//         ret = (v_ <= 1 && r_ > kSZero && s_ > kSZero && r_ < kSMax && s_ < kSMax);
//     } catch (...) {
//         // Do nothing.
//     }
//     return ret;
// }

bool OsslEccK1SignerV1::IsVerifier() {
    return !pubkey_.empty();
}

bool OsslEccK1SignerV1::IsSigner() {
    return !privkey_.empty();
}

Status OsslEccK1SignerV1::SetPrivkey(const bytes& key) {
    // check not empty and size == 32, now it's raw key!
    // this shouldn't be used by user directly, so don't set pubkey from private key instead of get signer from keypair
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

Status OsslEccK1SignerV1::SetPubkey(const bytes &key) {
    // check not empty and size equals to 64, this shouldn't be used by user directly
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

Status OsslEccK1SignerV1::SetKeypair(const Keypair& keypair) {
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

Status OsslEccK1SignerV1::GetPubkey(bytes &pubkey) {

    if (!IsVerifier() && !IsSigner()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "need private key to generate public key");

    }
    if (!IsVerifier()) {

        auto *ctx = GetContext();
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

    // ECCK1 hasn't prefix, don't encode

    pubkey = pubkey_;
    return Status::OK;
}

Status OsslEccK1SignerV1::Sign(bytes const &message, bytes &sig) {
    if (message.size() != 32) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "for ecdsa-k1, msg must be 32-bytes hash.");
    }

    if (!IsSigner()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "signer has no private key");
    }

    auto *ctx = GetContext();
    secp256k1_ecdsa_recoverable_signature raw_sig;
    if (!secp256k1_ecdsa_sign_recoverable(ctx, &raw_sig, message.data(), privkey_.data(), nullptr, nullptr)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "secp256k1_ecdsa_sign_recoverable failed");
    }

    Signature sig_fixed;
    int v = 0;
    secp256k1_ecdsa_recoverable_signature_serialize_compact(ctx, sig_fixed.data(), &v, &raw_sig);
    SignatureStruct &sig_struct = *reinterpret_cast<SignatureStruct *>(&sig_fixed);
    sig_struct.v_ = static_cast<byte>(v);
    if (sig_struct.s_ > kSecp256k1N / 2) {
        sig_struct.v_ = static_cast<byte>(sig_struct.v_ ^ 1);
        sig_struct.s_ = h256(kSecp256k1N - u256(sig_struct.s_));
    }
    if (sig_struct.s_ > kSecp256k1N / 2) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "failed to canonicalize ecdsa signature");
    }

    sig.assign(sig_fixed.begin(), sig_fixed.end());
    return Status::OK;
}

Status OsslEccK1SignerV1::Verify(bytes const &sig, bytes const &msg) {
    if (!IsVerifier())
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "the signer is not a verifier");
    if (32 != msg.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "length of message expect to be 32 bytes");
    }
    bytes pubkey_recovered;
    if (Status::OK != Recover(sig, msg, pubkey_recovered)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR,  "failed to recover pubkey from signature");
    }

    if (pubkey_ != pubkey_recovered) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "Verification failed");
    }
    return Status::OK;
}

Status OsslEccK1SignerV1::Recover(bytes const &sig, bytes const &msg, bytes &pubkey) {
    int v = sig[64];
    if (v > 3) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "ECDSA public key recovery failed caused by wrong recovery byte");
    }

    auto *ctx = GetContext();
    secp256k1_ecdsa_recoverable_signature raw_sig;
    if (!secp256k1_ecdsa_recoverable_signature_parse_compact(ctx, &raw_sig, sig.data(), v)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR,  "ECDSA public key recovery failed during deserialization");
    }

    secp256k1_pubkey raw_pubkey;
    if (!secp256k1_ecdsa_recover(ctx, &raw_pubkey, &raw_sig, msg.data())) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR,  "ECDSA public key recovery failed");
    }

    std::array<byte, 65> serialized_pubkey;
    std::size_t serialized_pubkey_size = serialized_pubkey.size();
    secp256k1_ec_pubkey_serialize(ctx, serialized_pubkey.data(), &serialized_pubkey_size, &raw_pubkey,
                                  SECP256K1_EC_UNCOMPRESSED);
    if (serialized_pubkey.size() != serialized_pubkey_size) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR,  "ECDSA public key recovery failed caused by unmatched key size");
    }
    // The uncompressed public key's single byte header should be 0x04.
    if (serialized_pubkey[0] != 0x04) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR,  "ECDSA public key recovery failed caused by wrong header");
    }
    // Create the public key without the single byte header.
    pubkey.assign(serialized_pubkey.begin() + 1, serialized_pubkey.end());
    return Status::OK;
}

}  // namespace mycrypto
}  // namespace cubenet
