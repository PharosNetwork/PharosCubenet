// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECC_ENVELOPE_V1_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECC_ENVELOPE_V1_H_

#include <map>
#include <string>
#include <utility>
#include <vector>
#include <memory>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"

namespace cubenet {
namespace mycrypto {

class OsslEccEnvelopeV1 : public EnvelopeBase {
public:
    OsslEccEnvelopeV1() = default;

    AlgoId GetAlgo() override {
        return AlgoId::ENVELOPE_ECCK1_LOCAL_V1;
    }

    bool IsEncryptor() override;
    bool IsDecryptor() override;

    Status SetPubkeyList(std::vector<bytes> pubkey_list) override;
    Status SetPrivkey(Keypair const& keypair) override;

    Status EnvelopeSeal(bytes const& plaintext, bytes const& secret_key, bytes& ciphertext) override;
    Status EnvelopeOpen(bytes const& ciphertext, bytes const& secret_key, bytes& plaintext) override;

private:
    std::vector<bytes> pubkey_bytes_list_;  /* for seal */
    std::vector<PkeyCipherBasePtr> pubkey_list_;  /* for seal */
    PkeyCipherBasePtr privkey_;  /* for open */
};

using OsslEccEnvelopeV1Ptr = std::shared_ptr<OsslEccEnvelopeV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_ECC_ENVELOPE_V1_H_
