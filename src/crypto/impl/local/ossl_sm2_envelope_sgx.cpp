// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_sm2_envelope_sgx.h"
#include "./ossl_sm2_pkey_cipher_v1.h"

#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"
#include <openssl/hmac.h>
#include <openssl/rand.h>

namespace cubenet {
namespace mycrypto {
// Algoid(2 bytes) || fp(4 bytes) || prefix(0x48) || length(1 byte) || 02 || length || x || 02 || y || 04 || length(32) || 04 || encrypted keylen(1 bytes) || encrypted key
static const int SGXSealedKeyMinLen = 2 + 4 + 2 + 2 + 31 + 2 + 31 + 2 + 32 + 2 + 16;
static const int SGXSealedKeyMaxLen = 2 + 4 + 2 + 2 + 33 + 2 + 33 + 2 + 32 + 2 + 16;
static const int SM4_CBC_KEY_LEN = 16;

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
    count_ = in[0] & 0x03;
    if ((uint8_t)(0x01) != count_) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext");
    }

    if ((uint8_t)(0x20) != in[1]) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext");
    }
    offset = 2;

    if (static_cast<int>(in.size()) < static_cast<int>((2 + count_ * SGXSealedKeyMinLen + SymCiphertext::min_len_))) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");
    }

    for (int index = 0; index < count_; ++index) {
        bytes sealed_k_bytes(in.data() + offset, in.data() + offset + 2 + in[offset + 1]);
        offset +=  2 + in[offset + 1];

        AlgoId algoid = AlgoId::PKEY_CIPHER_SM2_LOCAL_V1;
        bytes full_key(6 + sealed_k_bytes.size());
        full_key[0] = uint8_t(((uint16_t)algoid >> 8) & 0xff);
        full_key[1] = uint8_t((uint16_t)algoid & 0xff);
        std::copy_n(sealed_k_bytes.begin(), sealed_k_bytes.size(), full_key.begin() + 6);
        PkeyCiphertext sealed_k;

        Status ms = sealed_k.FromBytes(full_key);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
        }
        sealed_k_list_.push_back(std::move(sealed_k));
    }

    encrypted_.assign(in.data() + offset, in.data() + in.size());
    return Status::OK;
}

bytes Ciphertext::ToBytes() {
    int offset = 0;
    bytes r(2 + count_ * SGXSealedKeyMaxLen + encrypted_.size());

    r.at(0) = (uint8_t)(count_ & 0x03);
    r.at(1) = (uint8_t)(0x20);
    offset = 2;

    for (int index = 0; index < count_; ++index) {
        int sealedk_len = sealed_k_list_[index].ciphertext_.size();
        if (sealedk_len> SGXSealedKeyMaxLen) {
            return bytes();
        }
        std::copy_n(sealed_k_list_[index].ciphertext_.begin(), sealedk_len, r.begin() + offset);
        offset += sealedk_len;
    }

    std::copy_n(encrypted_.begin(), encrypted_.size(), r.begin() + offset);
    r.resize(offset + encrypted_.size());

    return r;
}

} // namespace

bool OsslSm2EnvelopeSGX::IsEncryptor() {
    return !pubkey_list_.empty();
}

bool OsslSm2EnvelopeSGX::IsDecryptor() {
    return privkey_ != nullptr;
}

Status OsslSm2EnvelopeSGX::SetPubkeyList(std::vector<bytes> pubkey_list) {
    KeyOperatorPtr key_op = Utils::GetKeyOperator();
    std::vector<PkeyCipherBasePtr> pcipher_list;

    if (1 != pubkey_list.size()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid pubkeylist");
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
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, ms);
        }
        PkeyCipherBasePtr pcipher = Utils::CreatePkeyCipher(keypair);
        if (!pcipher) {
            return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "failed to convert pubkey bytes to pcipher");
        }
        pcipher_list.push_back(std::move(pcipher));
    }

    pubkey_list_ = std::move(pcipher_list);
    pubkey_bytes_list_ = std::move(pubkey_list);

    return Status::OK;
}

Status OsslSm2EnvelopeSGX::SetPrivkey(Keypair const& keypair) {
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

Status OsslSm2EnvelopeSGX::EnvelopeSeal(bytes const& plaintext, bytes const& secret_key, bytes& ciphertext) {
    Ciphertext ciphertext_st;
    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "NO PUBLIC KEY IN PUBLICKEY LIST");

    if (plaintext.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_PLAINTEXT, "INVALID PLAINTEXT");
    }

    bytes user_skey(SM4_CBC_KEY_LEN);
    user_skey = secret_key;
    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_SM4_CBC_LOCAL_V1);
    if (!cipher) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_SM4_CBC_LOCAL_V1 cipher");
    }

    Status ms = cipher->SetKey(user_skey);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }

    bytes hmac_key(32);
    bool ret = Digester::DigestWithType(user_skey, hmac_key, DigestType::SM3);
    if (!ret) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }
    hmac_key.resize(16);

    bytes hmac(32);
    if (nullptr == HMAC(EVP_sm3(), hmac_key.data(), 16, plaintext.data(), plaintext.size(), hmac.data(), nullptr)) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }
    bytes hmac_with_tx(hmac);

    hmac_with_tx.resize(32 + plaintext.size());
    std::copy_n(plaintext.begin(), plaintext.size(), hmac_with_tx.begin() + 32);

    bytes ciphertext_sm4;
    ms = cipher->Encrypt(hmac_with_tx, ciphertext_sm4);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }


    // adapted for sgx
//    bytes ciphertext_raw;
//    ciphertext_raw.resize(ciphertext_aes.size() - 2);
//    std::copy_n(ciphertext_aes.begin() + 2, ciphertext_aes.size() - 2, ciphertext_raw.begin());
    ciphertext_sm4.erase(ciphertext_sm4.begin(), ciphertext_sm4.begin() + 2);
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

Status OsslSm2EnvelopeSGX::EnvelopeOpen(bytes const& ciphertext, bytes const& secret_key, bytes& plaintext) {
    Ciphertext ciphertext_st;
    if (!IsDecryptor() && secret_key.empty()) {
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkCihper has no private key");
    }

    Status ms = ciphertext_st.FromBytes(ciphertext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }

    // adapted for sgx
    AlgoId algoid = AlgoId::CIPHER_SM4_CBC_LOCAL_V1;
    bytes sm4_ciphertext_encoded;
    sm4_ciphertext_encoded.resize(ciphertext_st.encrypted_.size() + 2);
    sm4_ciphertext_encoded[0] = uint8_t(((uint16_t)algoid >> 8) & 0xff);
    sm4_ciphertext_encoded[1] = uint8_t((uint16_t)algoid & 0xff);
    std::copy_n(ciphertext_st.encrypted_.begin(), ciphertext_st.encrypted_.size(), sm4_ciphertext_encoded.begin() + 2);

    bytes hmac_with_tx;
    bytes user_skey(SM4_CBC_KEY_LEN);
    user_skey = secret_key;
    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_SM4_CBC_LOCAL_V1);
    if (!cipher) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_SM4_CBC_LOCAL_V1");
    }

    if (!secret_key.empty()) {
        Status ms = cipher->SetKey(user_skey);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
        }
        ms = cipher->Decrypt(sm4_ciphertext_encoded, hmac_with_tx);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
        }
        bytes tx_data(hmac_with_tx.begin() + 32, hmac_with_tx.end());
        bytes hmac_key(32);
        bool ret = Digester::DigestWithType(user_skey, hmac_key, DigestType::SM3);
        if (!ret) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
        }
        hmac_key.resize(16);

        bytes hmac(32);
        if (nullptr == HMAC(EVP_sm3(), hmac_key.data(), 16, tx_data.data(), tx_data.size(), hmac.data(), nullptr)) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
        }

        bytes hmac_tx(hmac_with_tx.begin(), hmac_with_tx.begin() + 32);
        if (hmac_tx != hmac) {
            return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "MAC NOT MATCH");
        }

        plaintext = std::move(tx_data);

        return Status::OK;
    }

    bytes my_sealed_k;
    for (auto& seal_k : ciphertext_st.sealed_k_list_) {
        my_sealed_k = seal_k.ToBytes();
        ms = privkey_->Decrypt(my_sealed_k, user_skey);
        if (ms.ok()) {
            break;
        }
    }

    if (my_sealed_k.empty()) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "no matched sealed k");
    }

    if (SM4_CBC_KEY_LEN != user_skey.size()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }

    ms = cipher->SetKey(user_skey);
    if (!ms.ok())
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    ms = cipher->Decrypt(sm4_ciphertext_encoded, hmac_with_tx);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    bytes tx_data(hmac_with_tx.begin() + 32, hmac_with_tx.end());
    bytes hmac_key(32);
    bool ret = Digester::DigestWithType(user_skey, hmac_key, DigestType::SM3);
    if (!ret) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }
    hmac_key.resize(16);

    bytes hmac(32);
    if (nullptr == HMAC(EVP_sm3(), hmac_key.data(), 16, tx_data.data(), tx_data.size(), hmac.data(), nullptr)) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    bytes hmac_tx(hmac_with_tx.begin(), hmac_with_tx.begin() + 32);
    if (hmac_tx != hmac) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "MAC NOT MATCH");
    }
    plaintext = std::move(tx_data);

    return Status::OK;
}

} // namespace mycrypto
} // namespace cubenet
