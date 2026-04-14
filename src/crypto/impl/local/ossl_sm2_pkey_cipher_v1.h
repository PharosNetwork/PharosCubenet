// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_OSSL_SM2_PKEY_CIPHER_V1_H
#define P2P_SERVICE_OSSL_SM2_PKEY_CIPHER_V1_H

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

class OsslSm2PkeyCipherV1 : public PkeyCipherBase {
public:
    ~OsslSm2PkeyCipherV1() override = default;
    OsslSm2PkeyCipherV1() = default;
//    explicit OsslSm2PkeyCipherV1(EVP_PKEY_Ptr& ossl_evp_pkey);
    OsslSm2PkeyCipherV1(OsslSm2PkeyCipherV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::PKEY_CIPHER_SM2_LOCAL_V1;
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

using OsslSm2PkeyCipherV1Ptr = std::shared_ptr<OsslSm2PkeyCipherV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif // P2P_SERVICE_OSSL_SM2_PKEY_CIPHER_V1_H
