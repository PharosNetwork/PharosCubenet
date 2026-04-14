// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCR1_SIGNER_V1_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCR1_SIGNER_V1_H_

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

class OsslEccR1SignerV1 : public SignerBase {
public:
    ~OsslEccR1SignerV1() override = default;
    OsslEccR1SignerV1() = default;
    OsslEccR1SignerV1(OsslEccR1SignerV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::SIGNER_ECCR1_LOCAL_V1;
    }

    bool IsSigner() override;
    bool IsVerifier() override;

    Status SetPrivkey(const bytes& key) override;
    Status SetPubkey(const bytes& key) override;
    Status SetKeypair(const Keypair& keypair) override;
    Status GetPubkey(bytes& pubkey) override;

    Status Sign(bytes const& message, bytes& sig) override; /* No internal hash, message should be a digest */
    Status Verify(bytes const &sig, bytes const &message) override; /* No internal hash, message should be a digest */
    Status Recover(bytes const &sig, bytes const &msg, bytes &pubkey) override;

private:
//    EVP_PKEY_Ptr ossl_evp_pkey_;
    EC_KEY_Ptr ossl_ec_key_raw_;   /* keep a reference to EC_KEY */

    bytes privkey_;
    bytes pubkey_;
};

using OsslEccR1SignerV1Ptr = std::shared_ptr<OsslEccR1SignerV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCR1_SIGNER_V1_H_
