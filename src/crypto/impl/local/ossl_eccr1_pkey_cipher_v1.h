// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_OSSL_ECCR1_PKEY_CIPHER_V1_H
#define P2P_SERVICE_OSSL_ECCR1_PKEY_CIPHER_V1_H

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

class OsslEccR1PkeyCipherV1 : public PkeyCipherBase {
public:
    ~OsslEccR1PkeyCipherV1() override = default;
    OsslEccR1PkeyCipherV1() = default;
    OsslEccR1PkeyCipherV1(OsslEccR1PkeyCipherV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::PKEY_CIPHER_ECCR1_LOCAL_V1;
    }

    bool IsEncryptor() override;
    bool IsDecryptor() override;

    Status SetPrivkey(const bytes& key) override;
    Status SetPubkey(const bytes& key) override;
    Status SetKeypair(const Keypair& keypair) override;
    Status GetPubkey(bytes& pubkey) override;

    Status Encrypt(bytes const& plaintext, bytes& ciphertext) override;
    Status Decrypt(bytes const& ciphertext, bytes& plaintext) override;

    EVP_PKEY* GetOsslEvpPkey() {
        return ossl_evp_pkey_.get();
    }

private:
    EVP_PKEY_Ptr ossl_evp_pkey_;
    const EC_KEY* ossl_ec_key_raw_ = nullptr;   /* keep a reference to EC_KEY */
    bytes privkey_;
    bytes pubkey_;
};

using OsslEccR1PkeyCipherV1Ptr = std::shared_ptr<OsslEccR1PkeyCipherV1>;


}  // namespace mycrypto
}  // namespace cubenet

#endif // P2P_SERVICE_OSSL_ECCR1_PKEY_CIPHER_V1_H
