// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_SM2_SIGNER_V1_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_SM2_SIGNER_V1_H_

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

class OsslSm2SignerV1 : public SignerBase {
public:
    ~OsslSm2SignerV1() override = default;
    OsslSm2SignerV1() = default;
//    explicit OsslSm2SignerV1(EVP_PKEY_Ptr& ossl_evp_pkey);
    OsslSm2SignerV1(OsslSm2SignerV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::SIGNER_SM2_LOCAL_V1;
    }

    bool IsSigner() override;
    bool IsVerifier() override;

    Status SetPrivkey(const bytes& key) override;
    Status SetPubkey(const bytes& key) override;
    Status SetKeypair(const Keypair& keypair) override;
    Status GetPubkey(bytes& pubkey) override;

    Status Sign(bytes const& message, bytes& sig) override; /* No internal hash(except z), message should be a digest */
    Status Verify(bytes const &sig, bytes const &msg) override; /* No internal hash(except z), message should be a digest */
    Status Recover(bytes const &sig, bytes const &msg, bytes &pubkey) override;;

    EVP_PKEY* GetOsslEvpPkey() {
        return ossl_evp_pkey_.get();
    }

private:
    EVP_PKEY_Ptr ossl_evp_pkey_;
    const EC_KEY* ossl_ec_key_raw_ = nullptr;   /* keep a reference to EC_KEY */
    bytes privkey_;
    bytes pubkey_;
};

using OsslSm2SignerV1Ptr = std::shared_ptr<OsslSm2SignerV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_SM2_SIGNER_V1_H_
