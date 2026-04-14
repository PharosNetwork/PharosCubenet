// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_ENVELOPE_SGX_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_ENVELOPE_SGX_H_

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"

namespace cubenet {
namespace mycrypto {

class OsslRsaEnvelopeSGX : public EnvelopeBase {
public:
    // ~OsslRsaEnvelopeV1() override = default;
    OsslRsaEnvelopeSGX() = default;

    AlgoId GetAlgo() override {
        return AlgoId::ENVELOPE_RSA_LOCAL_SGX;
    }

    bool IsEncryptor() override;
    bool IsDecryptor() override;

    Status SetPubkeyList(std::vector<bytes> pubkey_list) override;
    Status SetPrivkey(Keypair const& keypair) override;

    Status EnvelopeSeal(bytes const& plaintext, bytes const& secret_key, bytes& ciphertext) override;
    Status EnvelopeOpen(bytes const& ciphertext, bytes const& secret_key, bytes& plaintext) override;

private:
    std::vector<bytes> pubkey_bytes_list_; /* for seal */
    std::vector<PkeyCipherBasePtr> pubkey_list_; /* for seal */
    PkeyCipherBasePtr privkey_; /* for open */
};

using OsslRsaEnvelopeSGXPtr = std::shared_ptr<OsslRsaEnvelopeSGX>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_RSA_ENVELOPE_SGX_H_

