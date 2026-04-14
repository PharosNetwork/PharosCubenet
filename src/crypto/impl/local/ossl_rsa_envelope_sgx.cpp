// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_rsa_envelope_sgx.h"
#include <memory>
#include <vector>
#include "./ossl_rsa_pkey_cipher_v1.h"

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"


#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"
#include <utility>

#include <openssl/evp.h>
#include <openssl/rand.h>

namespace cubenet {
namespace mycrypto {

namespace {

const int AES_128_GCM_KEY_LEN = 16;
const int SealedKeyLength = 256;

struct Ciphertext {
    uint16_t count_;
    std::vector<PkeyCiphertext> sealed_k_list_;   // 256 bytes each
    bytes encrypted_;

    Status FromBytes(bytes const &in);
    bytes ToBytes();
};



Status Ciphertext::FromBytes(bytes const &in) {
    int offset = 0;

    if (in.size() < 4) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");

    }

    count_ = in[0];
    if ((uint8_t)(0x01) != count_)
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Number of SGX Sealed-keys should be 1");

    if ((uint8_t)(0x10) != in[1]) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext");
    }

    offset = 2;

    if (static_cast<int>(in.size()) < static_cast<int>((2 + count_ * SealedKeyLength + SymCiphertext::min_len_))) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");
    }

    for (int index = 0; index < count_; ++index) {
        bytes sealed_k_bytes(in.data() + offset, in.data() + offset + SealedKeyLength);
        offset += SealedKeyLength;

        PkeyCiphertext sealed_k;
        // cause sealed_k_bytes is raw here
        sealed_k.ciphertext_ = sealed_k_bytes;
        sealed_k.algo_ = AlgoId::PKEY_CIPHER_RSA_OAEP_LOCAL_V1;
        sealed_k.pubkeyfp_ = bytes(4);

        sealed_k_list_.push_back(std::move(sealed_k));
    }
//    offset += SealedK::SealedKeyLength;

    if (sealed_k_list_.size() != count_)
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Number of Sealed keys and decoded count are not matched");


    encrypted_.assign(in.data() + offset, in.data() + in.size());
    return Status::OK;
}

bytes Ciphertext::ToBytes() {
    int offset = 0;
    bytes r(2 + SealedKeyLength + encrypted_.size());

    r.at(0) = (uint8_t)(count_ & 0x03);
    r.at(1) = (uint8_t)(0x10);
    offset = 2;

    for (int index = 0; index < count_; ++index) {
        bytes sealed_k_bytes = sealed_k_list_[index].ciphertext_;
        std::copy_n(sealed_k_bytes.begin(), sealed_k_bytes.size(), r.begin() + offset);
        offset += SealedKeyLength;
    }

    std::copy_n(encrypted_.begin(), encrypted_.size(), r.begin() + offset);

    return r;
}

} // namespace

bool OsslRsaEnvelopeSGX::IsEncryptor() {
    return pubkey_list_.size() == 1;
}

bool OsslRsaEnvelopeSGX::IsDecryptor() {
    return privkey_ != nullptr;
}

Status OsslRsaEnvelopeSGX::SetPubkeyList(std::vector<bytes> pubkey_list) {
    KeyOperatorPtr key_op = Utils::GetKeyOperator();
    std::vector<PkeyCipherBasePtr> pcipher_list;

    if (pubkey_list.empty() || pubkey_list.size() != 1) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Invalid SGX pubkeylist: empty or not 1");

    }

    for (auto& pubkey_bytes : pubkey_list) {
        Keypair keypair;
        Status ms = key_op->LoadFromPubkey(pubkey_bytes, keypair);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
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

Status OsslRsaEnvelopeSGX::SetPrivkey(Keypair const& keypair) {
    PkeyCipherBasePtr pkcipher = std::make_shared<OsslRsaPkeyCipherV1>();
    // this shouldn't be used by user directly, so don't set pubkey from private key instead of get signer from keypair

    Status ms = pkcipher->SetPrivkey(keypair.privkey_id_);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    pkcipher->SetPubkey(keypair.pubkey_id_);
    privkey_ = std::move(pkcipher);
    return Status::OK;
}

Status OsslRsaEnvelopeSGX::EnvelopeSeal(bytes const &plaintext, bytes const &secret_key, bytes &ciphertext) {

    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkeyCipher has no private key");


    bytes user_skey(AES_128_GCM_KEY_LEN);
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

    // adapted for sgx
    bytes ciphertext_raw;
    ciphertext_raw.resize(ciphertext_aes.size() - 2);
    std::copy_n(ciphertext_aes.begin() + 2, ciphertext_aes.size() - 2, ciphertext_raw.begin());

    Ciphertext ciphertext_st;
    ciphertext_st.count_ = 1; // to be optimized
    ciphertext_st.encrypted_ = std::move(ciphertext_raw);

    bytes encrypted_k;
    ms = pubkey_list_.at(0)->Encrypt(user_skey, encrypted_k);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }
    PkeyCiphertext sealed_k;
    ms = sealed_k.FromBytes(std::move(encrypted_k));
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
    }
    ciphertext_st.sealed_k_list_.push_back(std::move(sealed_k));

    ciphertext = ciphertext_st.ToBytes();

    return Status::OK;
}

Status OsslRsaEnvelopeSGX::EnvelopeOpen(bytes const &ciphertext, bytes const &secret_key, bytes &plaintext) {
    Ciphertext ciphertext_st;

    if (!IsDecryptor() && secret_key.empty())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkCihper has no private key");

    ciphertext_st.count_ = 1; // to be optimized

    Status ms = ciphertext_st.FromBytes(ciphertext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }

    //    printf("decrypted: %s\n", toHex(ciphertext_st.encrypted_).c_str());

    // adapted for sgx
    AlgoId algoid = AlgoId::CIPHER_AES_GCM_LOCAL_V1;
    bytes aes_ciphertext_encoded;
    aes_ciphertext_encoded.resize(ciphertext_st.encrypted_.size() + 2);
    aes_ciphertext_encoded[0] = uint8_t(((uint16_t)algoid >> 8) & 0xff);
    aes_ciphertext_encoded[1] = uint8_t((uint16_t)algoid  & 0xff);
    std::copy_n(ciphertext_st.encrypted_.begin(), ciphertext_st.encrypted_.size(), aes_ciphertext_encoded.begin() + 2);

    bytes user_skey(AES_128_GCM_KEY_LEN);
    user_skey = secret_key;
    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_AES_GCM_LOCAL_V1);
    if (!cipher) {
        STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_AES_GCM_LOCAL_V1)");
    }

    if (!secret_key.empty()) {
        ms = cipher->SetKey(user_skey);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
        }
        ms = cipher->Decrypt(aes_ciphertext_encoded, plaintext);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);

        }
        return Status::OK;
    }

    bytes my_sealed_k;
    my_sealed_k = ciphertext_st.sealed_k_list_.at(0).ToBytes();

    if (my_sealed_k.empty()) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Fail to get SGX sealed k");
    }

    ms = privkey_->Decrypt(my_sealed_k, user_skey);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);

    }

    ms = cipher->SetKey(user_skey);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    ms = cipher->Decrypt(aes_ciphertext_encoded, plaintext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    return Status::OK;
}

} // namespace mycrypto
} // namespace cubenet
