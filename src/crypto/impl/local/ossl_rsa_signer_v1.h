// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_SIGNER_V1_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_SIGNER_V1_H_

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

class OsslRsaKeypairV1 : public SignerBase {
public:
    ~OsslRsaKeypairV1() override = default;
    OsslRsaKeypairV1() = default;
    explicit OsslRsaKeypairV1(EVP_PKEY_Ptr& ossl_evp_pkey);
    OsslRsaKeypairV1(OsslRsaKeypairV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::SIGNER_RSA_LOCAL_V1;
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

    EVP_PKEY* GetOsslEvpPkey() {
        return ossl_evp_pkey_.get();
    }

private:
    EVP_PKEY_Ptr ossl_evp_pkey_;
    bytes privkey_;
    bytes pubkey_;
};

using OsslRsaKeypairV1Ptr = std::shared_ptr<OsslRsaKeypairV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_SIGNER_V1_H_
