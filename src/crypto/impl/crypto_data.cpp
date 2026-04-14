// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/mycrypto.h"

#include <utility>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {

Keypair::Keypair() : type_(KeyType::UNKNOWN) {

}

Status Keypair::FromBytes(bytes const &in, bool is_public) {
    // 18 = 2 + 16, 16 for 2^128 space
    if (in.size() < 18) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "invalid key length");
    }

    if (type_ != KeyType::UNKNOWN) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "already has key set, can't reset keypair");
    }
    // compatibility for secp256k1
    if (is_public && in.size() == 64) {
        type_ = KeyType::KEY_ECCK1_PKCS8;
        pubkey_id_.resize(64);
        pubkey_id_ = in;
        return Status::OK;
    }

    // decode key type and key data
    type_ = (KeyType)BytesToUInt16(in.data());
    if (is_public) {
        pubkey_id_.resize(in.size() - 2);
        std::copy_n(in.begin() + 2, pubkey_id_.size(), pubkey_id_.begin());
    } else {
        privkey_id_.resize(in.size() - 2);
        std::copy_n(in.begin() + 2, privkey_id_.size(), privkey_id_.begin());
    }

    return Status::OK;
}

Status Keypair::ToBytes(bytes &out, bool is_public) {
    // compatibility for secp256k1
    if (is_public && type_ == KeyType::KEY_ECCK1_PKCS8) {
        out.resize(64);
        out = pubkey_id_;
        return Status::OK;
    }

    // encode key data
    if (is_public) {
        if (pubkey_id_.empty()) {
            return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "no public key");
        }

        out.resize(2 + pubkey_id_.size());
//        UInt16ToBytes(&out, (uint16_t)type_);
        out[0] = uint8_t(((uint16_t)type_ >> 8) & 0xff);
        out[1] = uint8_t((uint16_t)type_  & 0xff);
        std::copy_n(pubkey_id_.begin(), pubkey_id_.size(), out.begin() + 2);
    } else {
        if (privkey_id_.empty()) {
            return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "no private key");
        }

        out.resize(2 + privkey_id_.size());
//        UInt16ToBytes(&out, (uint16_t)type_);
        out[0] = uint8_t(((uint16_t)type_ >> 8) & 0xff);
        out[1] = uint8_t((uint16_t)type_  & 0xff);
        std::copy_n(privkey_id_.begin(), privkey_id_.size(), out.begin() + 2);
    }

    return Status::OK;
}

Status Keypair::SetPublicKey(bytes const &in) {
    return Keypair::FromBytes(in, true);
}

Status Keypair::SetPrivateKey(bytes const &in) {
    return Keypair::FromBytes(in, false);
}

Status Keypair::GetPrivateKey(bytes &out) {
    return Keypair::ToBytes(out, false);
}

Status Keypair::GetPublicKey(bytes &out) {
    return Keypair::ToBytes(out, true);
}

bool Keypair::IsPrivkey() {
    return !privkey_id_.empty();
}

bool Keypair::IsPubkey() {
    return !pubkey_id_.empty();
}

PkeySignature::PkeySignature() : algo_(AlgoId::UNKNOWN) {

}

PkeySignature::PkeySignature(AlgoId algo, const bytes& pubkey, const bytes& sig)
             : algo_(algo), pubkeyfp_(CalcPubkeyFingerprint(pubkey)), sig_(sig) {

}

bytes PkeySignature::CalcPubkeyFingerprint(const PublicKey& pubkey) {
    bytes pubkey_hash(Digester::Digest(pubkey).asBytes());
    return bytes(pubkey_hash.begin(), pubkey_hash.begin() + 4);
}

Status PkeySignature::FromBytes(const bytes &in) {
    if (in.size() <= 2 + 4) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "length of signature is invalid");
    }

    algo_ = (AlgoId)BytesToUInt16(in.data());
    if (AlgoId::UNKNOWN == algo_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Unknown signature type");
    }
    pubkeyfp_.resize(4);
    std::copy_n(in.begin() + 2, 4, pubkeyfp_.begin());
    sig_.resize(in.size() - 6);
    std::copy_n(in.begin() + 6, sig_.size(), sig_.begin());

    return Status::OK;
}

bytes PkeySignature::ToBytes() {
    bytes r(6 + sig_.size());

    r[0] = uint8_t(((uint16_t)algo_ >> 8) & 0xff);
    r[1] = uint8_t((uint16_t)algo_ & 0xff);
    // UInt16ToBytes(&r, (uint16_t)algo_);
    std::copy_n(pubkeyfp_.begin(), 4, r.begin() + 2);
    std::copy_n(sig_.begin(), sig_.size(), r.begin() + 6);

    return r;
}

PkeyCiphertext::PkeyCiphertext() : algo_(AlgoId::UNKNOWN) {

}

PkeyCiphertext::PkeyCiphertext(AlgoId algo, const bytes& pubkey, const bytes& ciphertext)
        : algo_(algo), pubkeyfp_(CalcPubkeyFingerprint(pubkey)), ciphertext_(ciphertext) {

}

bytes PkeyCiphertext::CalcPubkeyFingerprint(const PublicKey& pubkey) {
    bytes pubkey_hash(Digester::Digest(pubkey).asBytes());
    return bytes(pubkey_hash.begin(), pubkey_hash.begin() + 4);
}
// add text length
Status PkeyCiphertext::FromBytes(const bytes &in) {
    if (in.size() <= 2 + 4) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "length of signature is invalid");
    }

    algo_ = (AlgoId)BytesToUInt16(in.data());
    if (AlgoId::UNKNOWN == algo_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "Unknown signature type");
    }
    pubkeyfp_.resize(4);
    std::copy_n(in.begin() + 2, 4, pubkeyfp_.begin());
    ciphertext_.resize(in.size() - 6);
    std::copy_n(in.begin() + 6, ciphertext_.size(), ciphertext_.begin());

    return Status::OK;
}

bytes PkeyCiphertext::ToBytes() {
    bytes r(6 + ciphertext_.size());

    r[0] = uint8_t(((uint16_t)algo_ >> 8) & 0xff);
    r[1] = uint8_t((uint16_t)algo_ & 0xff);
    // UInt16ToBytes(&r, (uint16_t)algo_);
    std::copy_n(pubkeyfp_.begin(), 4, r.begin() + 2);
    std::copy_n(ciphertext_.begin(), ciphertext_.size(), r.begin() + 6);

    return r;
}

SymCiphertext::SymCiphertext(AlgoId algo, const bytes& iv, const bytes& tag, const bytes& encrypted)
             : algo_(algo), iv_(iv), tag_(tag), encrypted_(encrypted) {

}

Status SymCiphertext::FromBytes(const bytes &in) {
    // The min size should be 3?
    if (in.size() <= 2 + 16) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SIGNATURE, "length of ciphertext is invalid, for aes-gcm should be at least Algo + IV + Tag");
    }

    algo_ = (AlgoId)BytesToUInt16(in.data());

    int kDefaultTagLen;
    int kDefaultIVLen;
    if (AlgoId::CIPHER_AES_GCM_LOCAL_V1 == algo_) {
        kDefaultIVLen = 12;
        kDefaultTagLen = 16;
    } else if (AlgoId::CIPHER_SM4_GCM_LOCAL_V1 == algo_) {
        kDefaultIVLen = 12;
        kDefaultTagLen = 16;
    } else if (AlgoId::CIPHER_SM4_CBC_LOCAL_V1 == algo_) {
        kDefaultIVLen = 16;
        kDefaultTagLen = 0;
    } else if (AlgoId::CIPHER_AES_GCM_CRYPTOX_V1 == algo_) {
        kDefaultIVLen = 12;
        kDefaultTagLen = 16;
    } else if (AlgoId::CIPHER_SM4_GCM_CRYPTOX_V1 == algo_) {
        kDefaultIVLen = 12;
        kDefaultTagLen = 16;
    } else if (AlgoId::CIPHER_SM4_CBC_CRYPTOX_V1 == algo_) {
        kDefaultIVLen = 16;
        kDefaultTagLen = 0;
    } else {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "UNKNOWN TYPE CIPHERTEXT");
    }

    if (0 != kDefaultIVLen) {
        iv_.resize(kDefaultIVLen);
        std::copy_n(in.begin() + 2, kDefaultIVLen, iv_.begin());
    }

    if (0 != kDefaultTagLen) {
        tag_.resize(kDefaultTagLen);
        std::copy_n(in.begin() + 2 + kDefaultIVLen, kDefaultTagLen, tag_.begin());
    }

    encrypted_.resize(in.size() - 2 - kDefaultIVLen - kDefaultTagLen);
    std::copy_n(in.begin() + 2 + kDefaultIVLen + kDefaultTagLen, encrypted_.size(), encrypted_.begin());

    return Status::OK;
}

bytes SymCiphertext::ToBytes() {
    int kDefaultTagLen;
    int kDefaultIVLen;
    if (AlgoId::CIPHER_AES_GCM_LOCAL_V1 == algo_) {
        kDefaultIVLen = 12;
        kDefaultTagLen = 16;
    } else if (AlgoId::CIPHER_AES_GCM_CRYPTOX_V1 == algo_) {
        kDefaultIVLen = 12;
        kDefaultTagLen = 16;
    } else if (AlgoId::CIPHER_SM4_CBC_LOCAL_V1 == algo_) {
        kDefaultIVLen = 16;
        kDefaultTagLen = 0;
    } else if (AlgoId::CIPHER_SM4_CBC_CRYPTOX_V1 == algo_) {
        kDefaultIVLen = 16;
        kDefaultTagLen = 0;
    } else {
        bytes unknown;
        return unknown;
    }

    bytes r(2 + kDefaultIVLen + kDefaultTagLen + encrypted_.size());

    r[0] = uint8_t(((uint16_t)algo_ >> 8) & 0xff);
    r[1] = uint8_t((uint16_t)algo_ & 0xff);
    if (0 != kDefaultIVLen) {
        std::copy_n(iv_.begin(), kDefaultIVLen, r.begin() + 2);
    }

    if (0 != kDefaultTagLen) {
        std::copy_n(tag_.begin(), kDefaultTagLen, r.begin() + 2 + kDefaultIVLen);
    }

    std::copy_n(encrypted_.begin(), encrypted_.size(), r.begin() + 2 + kDefaultIVLen + kDefaultTagLen);

    return r;
}

}  // namespace mycrypto
}  // namespace cubenet
