// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_OSSL_SM2_ENVELOPE_SGX_H
#define P2P_SERVICE_OSSL_SM2_ENVELOPE_SGX_H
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

class OsslSm2EnvelopeSGX : public EnvelopeBase {
public:
    // ~OsslSm2EnvelopeSGX() override = default;
    OsslSm2EnvelopeSGX() = default;

    AlgoId GetAlgo() override {
        return AlgoId::ENVELOPE_SM2_LOCAL_SGX;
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

using OsslSm2EnvelopeSGXPtr = std::shared_ptr<OsslSm2EnvelopeSGX>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_OSSL_SM2_ENVELOPE_SGX_H
