// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_OSSL_ECCK1_ENVELOPE_SGX_H
#define P2P_SERVICE_OSSL_ECCK1_ENVELOPE_SGX_H

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/impl/openssl_helpers.h"
#include "src/crypto/mycrypto.h"

namespace cubenet {
namespace mycrypto {

class OsslEccK1EnvelopeSGX : public EnvelopeBase {
public:
    // ~OsslEccK1EnvelopeSGX() override = default;
    OsslEccK1EnvelopeSGX() = default;

    AlgoId GetAlgo() override {
        return AlgoId::ENVELOPE_ECCK1_LOCAL_SGX;
    }

    bool IsEncryptor() override;
    bool IsDecryptor() override;

    Status SetPubkeyList(std::vector<bytes> pubkey_list) override;
    Status SetPrivkey(Keypair const& keypair) override;

    Status EnvelopeSeal(bytes const& plaintext, bytes const& secret_key, bytes& ciphertext) override;
    Status EnvelopeOpen(bytes const& ciphertext, bytes const& secret_key, bytes& plaintext) override;

private:
    EVP_PKEY_Ptr ossl_evp_pkey_;
    const EC_KEY* ossl_ec_key_raw_ = nullptr; /* keep a reference to EC_KEY */
    std::vector<bytes> pubkey_list_;    /* for seal */
    bytes privkey_;
};

using OsslEccK1EnvelopeSGXPtr = std::shared_ptr<OsslEccK1EnvelopeSGX>;

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_OSSL_ECCK1_ENVELOPE_SGX_H
