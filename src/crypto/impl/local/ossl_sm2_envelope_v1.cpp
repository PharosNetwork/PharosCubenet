// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_sm2_envelope_v1.h"
#include "./ossl_sm2_pkey_cipher_v1.h"
#include "./ossl_sm4_cbc_cipher_v1.h"

#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"

#include <openssl/evp.h>
#include <openssl/rand.h>

namespace cubenet {
namespace mycrypto {
// Algoid(2 bytes) || fp(4 bytes) || prefix(0x48) || length(1 byte) || 02 || length || x || 02 || y || 04 || length(32) || 04 || encrypted keylen(1 bytes) || encrypted key
const int SealedKeyMinLen = 2 + 4 + 2 + 2 + 31 + 2 + 31 + 2 + 32 + 2 + 16;
const int SealedKeyMaxLen = 2 + 4 + 2 + 2 + 33 + 2 + 33 + 2 + 32 + 2 + 16;
const int SM4_CBC_KEY_LEN = 16;

namespace {

struct Ciphertext {
    uint16_t count_;
    std::vector<PkeyCiphertext> sealed_k_list_;   // r1 : 2 + 65 + 2 + 16 bytes each
    bytes encrypted_;

    Status FromBytes(bytes const &in);

    bytes ToBytes();
};

Status Ciphertext::FromBytes(bytes const &in) {
    int offset = 0;
// note min length adapt: 1 public key
    if (in.size() < 4) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");
    }
    count_ = BytesToUInt16(in.data());
    if (count_ == 0)
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Number of Sealed-keys can't be 0");
    offset = 2;

    if (static_cast<int>(in.size()) < static_cast<int>((2 + count_ * SealedKeyMinLen + SymCiphertext::min_len_))) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");
    }

    for (int index = 0; index < count_; ++index) {
        bytes sealed_k_bytes(in.data() + offset, in.data() + offset + 8 + in[offset + 7]);
        offset +=  8 + in[offset + 7];
        PkeyCiphertext sealed_k;
        Status ms = sealed_k.FromBytes(sealed_k_bytes);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
        }
        if (AlgoId::PKEY_CIPHER_SM2_LOCAL_V1 != sealed_k.algo_) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
        }

        sealed_k_list_.push_back(std::move(sealed_k));
    }
//    offset += SealedK::GetLength();

    encrypted_.assign(in.data() + offset, in.data() + in.size());
    return Status::OK;
}

bytes Ciphertext::ToBytes() {
    int offset = 0;
    bytes r(2 + count_ * SealedKeyMaxLen + encrypted_.size());

    r.at(0) = (uint8_t)(count_ >> 8);
    r.at(1) = (uint8_t)(count_ & 0xFF);
    offset = 2;

    for (int index = 0; index < count_; ++index) {
        bytes sealed_k_bytes = sealed_k_list_[index].ToBytes();
        if (sealed_k_bytes.size() > SealedKeyMaxLen) {
            return bytes();
        }
        std::copy_n(sealed_k_bytes.begin(), sealed_k_bytes.size(), r.begin() + offset);
        offset += 6 + sealed_k_list_[index].ciphertext_.size();
    }

    std::copy_n(encrypted_.begin(), encrypted_.size(), r.begin() + offset);
    r.resize(offset + encrypted_.size());

    return r;
}

} // namespace

bool OsslSm2EnvelopeV1::IsEncryptor() {
    return !pubkey_list_.empty();
}

bool OsslSm2EnvelopeV1::IsDecryptor() {
    return privkey_ != nullptr;
}

Status OsslSm2EnvelopeV1::SetPubkeyList(std::vector<bytes> pubkey_list) {
    KeyOperatorPtr key_op = Utils::GetKeyOperator("local");
    std::vector<PkeyCipherBasePtr> pcipher_list;

    if (pubkey_list.empty() || pubkey_list.size() > 65535) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Invalid pubkeylist: empty or more than 65535");
    }

    for (auto& pubkey_bytes : pubkey_list) {
        Keypair keypair;
        // check key type first
        if (67 != pubkey_bytes.size()) {
            return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
        }
        Status ms = key_op->LoadFromPubkey(pubkey_bytes, keypair);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
        }
        if (KeyType::KEY_SM2_PKCS8 != keypair.type_) {
            return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "invalid key type");
        }
        PkeyCipherBasePtr pcipher = std::make_shared<OsslSm2PkeyCipherV1>();
        if (!pcipher) {
            return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "failed to convert pubkey bytes to pcipher");
        }
        ms = pcipher->SetKeypair(keypair);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, ms);
        }
        pcipher_list.push_back(std::move(pcipher));
    }

    pubkey_list_ = std::move(pcipher_list);
    pubkey_bytes_list_ = std::move(pubkey_list);

    return Status::OK;
}

Status OsslSm2EnvelopeV1::SetPrivkey(Keypair const& keypair) {
    if (KeyType::KEY_SM2_PKCS8 != keypair.type_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PRIVKEY, "INVALID PRIVATE KEY");
    }

    PkeyCipherBasePtr pkcipher = std::make_shared<OsslSm2PkeyCipherV1>();
    Status ms = pkcipher->SetPrivkey(keypair.privkey_id_);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    pkcipher->SetPubkey(keypair.pubkey_id_);
    privkey_ = std::move(pkcipher);
    return Status::OK;
}

Status OsslSm2EnvelopeV1::EnvelopeSeal(bytes const& plaintext, bytes const& secret_key, bytes& ciphertext) {
    Ciphertext ciphertext_st;
    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "NO PUBLIC KEY IN PUBLICKEY LIST");

    bytes user_skey(SM4_CBC_KEY_LEN);
    user_skey = secret_key;
    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_SM4_CBC_LOCAL_V1);
    if (!cipher) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_AES_GCM_LOCAL_V1 cipher");
    }

    Status ms = cipher->SetKey(user_skey);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }

    bytes ciphertext_sm4;
    ms = cipher->Encrypt(plaintext, ciphertext_sm4);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    // adapted for sgx
//    bytes ciphertext_raw;
//    ciphertext_raw.resize(ciphertext_aes.size() - 2);
//    std::copy_n(ciphertext_aes.begin() + 2, ciphertext_aes.size() - 2, ciphertext_raw.begin());

    ciphertext_st.encrypted_ = std::move(ciphertext_sm4);
    ciphertext_st.count_ = static_cast<uint16_t>(pubkey_list_.size());

    bytes encrypted_k;

    for (int index = 0; index < static_cast<int>(pubkey_list_.size()); ++index) {
        ms = pubkey_list_.at(index)->Encrypt(user_skey, encrypted_k);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
        }
        PkeyCiphertext sealed_k;
        ms = sealed_k.FromBytes(encrypted_k);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
        }
        ciphertext_st.sealed_k_list_.push_back(std::move(sealed_k));
    }

    ciphertext = ciphertext_st.ToBytes();
    if (ciphertext.empty()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }

    return Status::OK;
}

Status OsslSm2EnvelopeV1::EnvelopeOpen(bytes const& ciphertext, bytes const& secret_key, bytes& plaintext) {
    Ciphertext ciphertext_st;
    if (!IsDecryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkCihper has no private key");

    if (!secret_key.empty()) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "secret key provide by user not supported");
    }

    Status ms = ciphertext_st.FromBytes(ciphertext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }

    bytes my_pubkey;
    ms = privkey_->GetPubkey(my_pubkey);
    if (!ms.ok())
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);

    bytes my_pubkey_fp = PkeyCiphertext::CalcPubkeyFingerprint(my_pubkey);
    bytes my_sealed_k;
    bytes key_sm4;
    for (auto& seal_k : ciphertext_st.sealed_k_list_) {
        if (seal_k.pubkeyfp_ == my_pubkey_fp) {
            my_sealed_k = seal_k.ToBytes();

            ms = privkey_->Decrypt(my_sealed_k, key_sm4);
            if (ms.ok()) {
                break;
            }
        }
    }

    if (my_sealed_k.empty()) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "no matched sealed k");
    }

    if (SM4_CBC_KEY_LEN != key_sm4.size()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }

    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_SM4_CBC_LOCAL_V1);
    if (!cipher) {
        STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_SM4_CBC_LOCAL_V1)");
    }

    ms = cipher->SetKey(key_sm4);
    if (!ms.ok())
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    ms = cipher->Decrypt(ciphertext_st.encrypted_, plaintext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    return Status::OK;
}

} // namespace mycrypto
} // namespace cubenet
