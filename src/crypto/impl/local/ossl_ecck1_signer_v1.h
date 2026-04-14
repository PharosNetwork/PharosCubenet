// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCK1_SIGNER_V1_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCK1_SIGNER_V1_H_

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

class OsslEccK1SignerV1 : public SignerBase {
public:
    ~OsslEccK1SignerV1() override = default;
    OsslEccK1SignerV1() = default;
    OsslEccK1SignerV1(OsslEccK1SignerV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::SIGNER_ECCK1_LOCAL_V0;
    }

    bool IsSigner() override;
    bool IsVerifier() override;

    Status SetPrivkey(const bytes& key) override;
    Status SetPubkey(const bytes& key) override;
    Status SetKeypair(const Keypair& keypair) override;
    Status GetPubkey(bytes& pubkey) override;

    Status Sign(bytes const& message, bytes& sig) override;
    Status Verify(bytes const &sig, bytes const &msg) override;
    Status Recover(bytes const &sig, bytes const &msg, bytes &pubkey) override;

private:
    bytes privkey_;
    bytes pubkey_;
    EC_POINT_Ptr ossl_ec_point_;   /* for seal */
    BIGNUM_Ptr ossl_privkey_inverse_;  /* for open */
};

using OsslEccK1SignerV1Ptr = std::shared_ptr<OsslEccK1SignerV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCK1_SIGNER_V1_H_
