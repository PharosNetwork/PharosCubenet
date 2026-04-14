// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef P2P_SERVICE_OSSL_ECCR1_ENVELOPE_V1_H
#define P2P_SERVICE_OSSL_ECCR1_ENVELOPE_V1_H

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

class OsslEccR1EnvelopeV1 : public EnvelopeBase {
public:
    // ~OsslEccR1EnvelopeV1() override = default;
    OsslEccR1EnvelopeV1() = default;

    AlgoId GetAlgo() override {
        return AlgoId::ENVELOPE_ECCR1_LOCAL_V1;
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

using OsslEccR1EnvelopeV1Ptr = std::shared_ptr<OsslEccR1EnvelopeV1>;

}  // namespace mycrypto
}  // namespace cubenet

#endif // P2P_SERVICE_OSSL_ECCR1_ENVELOPE_V1_H
