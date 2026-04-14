// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCK1_PKEY_CIPHER_V1_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCK1_PKEY_CIPHER_V1_H_

#include <map>
#include <string>
#include <utility>
#include <vector>
#include <memory>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"

namespace cubenet {
namespace mycrypto {

class OsslEccK1PkeyCipherV1 : public PkeyCipherBase {
public:
    ~OsslEccK1PkeyCipherV1() override = default;
    OsslEccK1PkeyCipherV1() = default;
    OsslEccK1PkeyCipherV1(OsslEccK1PkeyCipherV1 const& keypair) = delete;

    AlgoId GetAlgo() override {
        return AlgoId::PKEY_CIPHER_ECCK1_LOCAL_V1;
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
    EC_POINT_Ptr ossl_ec_point_;   /* for seal */
    BIGNUM_Ptr ossl_privkey_inverse_;  /* for open */
};

using OsslEccK1PkeyCipherV1Ptr = std::shared_ptr<OsslEccK1PkeyCipherV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECCK1_PKEY_CIPHER_V1_H_
