// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_ecc_envelope_v1.h"
#include "./ossl_ecck1_pkey_cipher_v1.h"

#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"

#include <utility>
#include <vector>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace mycrypto {
// Algoid(2 bytes) || point(65 bytes)
const int SealedKeyLength = 4 + 65;

namespace {

struct SealedK {
    bytes pubkey_fp_;  // pubkey fingerprint
    bytes sealed_skey_;  // 65 bytes each

    Status FromBytes(bytes const &in);
    bytes ToBytes();
};

struct Ciphertext {
    uint16_t count_;
    std::vector<SealedK> sealed_k_list_;   // 69 bytes each
    bytes encrypted_;

//    bool FromBytes(bytes const &in);
    Status FromBytes(bytes const &in);

    bytes ToBytes();
};

Status SealedK::FromBytes(bytes const &in) {
    if (in.size() < 4) {
        return STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, "Invalid key length");
    }

    pubkey_fp_.resize(4);
    std::copy_n(in.begin(), pubkey_fp_.size(), pubkey_fp_.begin());
    sealed_skey_.resize(in.size() - 4);
    std::copy_n(in.begin() + 4, sealed_skey_.size(), sealed_skey_.begin());

    return Status::OK;
}

bytes SealedK::ToBytes() {
    bytes r(pubkey_fp_.size() + sealed_skey_.size());

    std::copy_n(pubkey_fp_.begin(), pubkey_fp_.size(), r.begin());
    std::copy_n(sealed_skey_.begin(), sealed_skey_.size(), r.begin() + pubkey_fp_.size());

    return r;
}

Status Ciphertext::FromBytes(bytes const &in) {
    int offset = 0;

    if (in.size() < 2) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");
    }
    count_ = BytesToUInt16(in.data());
    if (count_ == 0)
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Number of Sealed-keys can't be 0");
    offset = 2;

    if (static_cast<int>(in.size()) < static_cast<int>((2 + count_ * SealedKeyLength + SymCiphertext::min_len_))) {
        return STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, "Invalid ciphertext length");
    }

    for (int index = 0; index < count_; ++index) {
        bytes sealed_k_bytes(in.data() + offset, in.data() + offset + SealedKeyLength);
        offset += SealedKeyLength;
        SealedK sealed_k;
        Status ms = sealed_k.FromBytes(sealed_k_bytes);
        if (!ms.ok()) {
            return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);
        }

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
    bytes r(2 + count_ * SealedKeyLength + encrypted_.size());

    r.at(0) = (uint8_t)(count_ >> 8);
    r.at(1) = (uint8_t)(count_ & 0xFF);
    offset = 2;

    for (int index = 0; index < count_; ++index) {
        offset = 2 + SealedKeyLength * index;
        bytes sealed_k_bytes = sealed_k_list_[index].ToBytes();
        if (SealedKeyLength != sealed_k_bytes.size()) {
            return bytes();
        }
        std::copy_n(sealed_k_bytes.begin(), sealed_k_bytes.size(), r.begin() + offset);
    }
    offset += SealedKeyLength;

    std::copy_n(encrypted_.begin(), encrypted_.size(), r.begin() + offset);

    return r;
}

} // namespace

bool OsslEccEnvelopeV1::IsEncryptor() {
    return !pubkey_list_.empty();
}

bool OsslEccEnvelopeV1::IsDecryptor() {
    return privkey_ != nullptr;
}


Status OsslEccEnvelopeV1::SetPubkeyList(std::vector<bytes> pubkey_list) {
    KeyOperatorPtr key_op = Utils::GetKeyOperator();
    std::vector<PkeyCipherBasePtr> pcipher_list;

    if (pubkey_list.empty() || pubkey_list.size() > 65535) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "Invalid pubkeylist: empty or more than 65535");
    }

    for (auto& pubkey_bytes : pubkey_list) {
        Keypair keypair;
        // check key type first
        if (64 != pubkey_bytes.size()) {
            return STATUS(ErrorCode::CRYPTO_INVALID_PUBKEY, "Invalid public key");
        }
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

Status OsslEccEnvelopeV1::SetPrivkey(Keypair const& keypair) {
    PkeyCipherBasePtr pkcipher = std::make_shared<OsslEccK1PkeyCipherV1>();

    Status ms = pkcipher->SetPrivkey(keypair.privkey_id_);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    pkcipher->SetPubkey(keypair.pubkey_id_);
    privkey_ = std::move(pkcipher);
    return Status::OK;
}

Status OsslEccEnvelopeV1::EnvelopeSeal(bytes const& plaintext, bytes const& secret_key, bytes& ciphertext) {
    // check if all pubkeys are ECC K1/R1
    // int ret;
    Ciphertext ciphertext_st;
    if (!IsEncryptor())
        return STATUS(ErrorCode::CRYPTO_ALGO_NOT_INIT, "PkeyCipher has no private key");
    if (!secret_key.empty()) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "secret key provide by user not supported");
    }

    ciphertext_st.count_ = static_cast<uint16_t>(pubkey_list_.size());

    EC_GROUP* ec_group = GetCurveByName(NID_secp256k1);

    size_t skey_len = ((EC_GROUP_get_degree(ec_group)) + 7) / 8;
    bytes kG_bytes;
    kG_bytes.resize(65);

    // k and kG
    EC_KEY_Ptr ec_key(GenerateEcKey(NID_secp256k1));
    if (ec_key == nullptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ EC_KEY_Ptr ec_key(GenerateEcKey(NID_secp256k1))");
    }

//    ret = EC_POINT_get_affine_coordinates(ec_group,
//                                          EC_KEY_get0_public_key(ec_key.get()),kG_x.get(), nullptr, nullptr);
//    int skey_bytes_len = BN_bn2binpad(kG_x.get(), skey.data(), skey_len);
    const EC_POINT* kG_ptr = EC_KEY_get0_public_key(ec_key.get());
    if (nullptr == kG_ptr) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed to get kG.");
    }

    size_t kG_bytes_len = EC_POINT_point2oct(ec_group, kG_ptr, POINT_CONVERSION_UNCOMPRESSED,
                                        kG_bytes.data(), kG_bytes.size(), nullptr);
    if (kG_bytes_len != 65) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "fail @ BN_bn2binpad");
    }

    // k will be sealed
    const BIGNUM *k = EC_KEY_get0_private_key(ec_key.get());
    bytes k_bytes(32);
    int k_bytes_len = BN_bn2binpad(k, k_bytes.data(), skey_len);
    if (k_bytes_len != static_cast<int>(skey_len)) {
        return STATUS(ErrorCode::CRYPTO_PROVIDER_ERROR, "Failed to convert k to skey.");
    }

    // hash the skey, first 16 bytes Xor second 16 bytes
    bytes skey(kG_bytes.begin() + 1, kG_bytes.begin() + 65);
    bytes key_aes = Digester::Digest(skey).asBytes();
    for (int i = 0; i < 16; i++) {
        key_aes[i] = key_aes[i] ^ key_aes[i + 16];
    }
    key_aes.resize(16);

    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_AES_GCM_LOCAL_V1);
    if (!cipher) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_AES_GCM_LOCAL_V1 cipher");
    }

    Status ms;
    ms = cipher->SetKey(key_aes);
    if (!ms.ok())
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_SYMMETRICKEY, ms);

    bytes ciphertext_aes;
    ms = cipher->Encrypt(plaintext, ciphertext_aes);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }
    ciphertext_st.encrypted_ = std::move(ciphertext_aes);

    for (int index = 0; index < static_cast<int>(pubkey_list_.size()); ++index) {
        auto &pk = pubkey_list_[index];

        bytes encrypted_k;
        ms = pk->Encrypt(k_bytes, encrypted_k);
        if (!ms.ok())
            return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);

        bytes pubkey_fp = PkeySignature::CalcPubkeyFingerprint(pubkey_bytes_list_[index]);

        SealedK sealed_k;
        sealed_k.pubkey_fp_ = std::move(pubkey_fp);
        sealed_k.sealed_skey_ = std::move(encrypted_k);

        ciphertext_st.sealed_k_list_.push_back(std::move(sealed_k));
    }

    ciphertext = ciphertext_st.ToBytes();
    if (ciphertext.empty()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_INVALID_CIPHERTEXT, ms);
    }
    return Status::OK;
}

Status OsslEccEnvelopeV1::EnvelopeOpen(bytes const& ciphertext, bytes const& secret_key, bytes& plaintext) {
    // int ret;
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

    bytes my_pubkey_fp = PkeySignature::CalcPubkeyFingerprint(my_pubkey);
    bytes my_sealed_k;
    bytes kG_bytes;
    for (auto& seal_k : ciphertext_st.sealed_k_list_) {
        if (seal_k.pubkey_fp_ == my_pubkey_fp) {
            my_sealed_k = seal_k.sealed_skey_;
            ms = privkey_->Decrypt(my_sealed_k, kG_bytes);
            if (ms.ok()) {
                break;
            }
        }
    }

    if (my_sealed_k.empty()) {
        return STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "no matched sealed k");
    }

    bytes skey(kG_bytes.begin() + 1, kG_bytes.begin() + 65);

    // hash the skey, first 16 bytes Xor second 16 bytes
    bytes key_aes = Digester::Digest(skey).asBytes();
    for (int i = 0; i < 16; i++) {
        key_aes[i] = key_aes[i] ^ key_aes[i + 16];
    }
    key_aes.resize(16);
    CipherBasePtr cipher = Utils::CreateCipherByAlgo(AlgoId::CIPHER_AES_GCM_LOCAL_V1);
    if (!cipher) {
        STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, "fail to create CIPHER_AES_GCM_LOCAL_V1)");
    }

    ms = cipher->SetKey(key_aes);
    if (!ms.ok())
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    ms = cipher->Decrypt(ciphertext_st.encrypted_, plaintext);
    if (!ms.ok()) {
        return STACKED_STATUS(ErrorCode::CRYPTO_GENERIC_ERROR, ms);
    }

    return Status::OK;
}

}  // namespace mycrypto
}  // namespace cubenet
