// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_PKEY_CIPHER_V1_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_PKEY_CIPHER_V1_H_

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"

namespace cubenet {
namespace mycrypto {

class  OsslRsaPkeyCipherV1 : public PkeyCipherBase{
public:
    ~OsslRsaPkeyCipherV1() override = default;
    OsslRsaPkeyCipherV1() = default;
    OsslRsaPkeyCipherV1(OsslRsaPkeyCipherV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::PKEY_CIPHER_RSA_OAEP_LOCAL_V1;
    }

    bool IsEncryptor() override;
    bool IsDecryptor() override;

    Status SetPrivkey(const bytes& key) override;
    Status SetPubkey(const bytes& key) override;
    Status SetKeypair(const Keypair& keypair) override;
    Status GetPubkey(bytes& pubkey) override;

    Status Encrypt(bytes const& plaintext, bytes& ciphertext) override;
    Status Decrypt(bytes const& ciphertext, bytes& plaintext) override;
private:
    bytes privkey_;
    bytes pubkey_;
    EVP_PKEY_Ptr ossl_evp_pk_ptr_;
};
    // needs to confirm
using  OsslRsaPkeyCipherV1Ptr = std::shared_ptr<OsslRsaPkeyCipherV1>;

} // namespace mycrypto
} // namespace cubenet

#endif // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_PKEY_CIPHER_V1_H_
