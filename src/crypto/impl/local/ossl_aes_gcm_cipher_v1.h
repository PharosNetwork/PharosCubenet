// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef P2P_SERVICE_LIBRARIES_CRYPTO_AES_GCM_CIPHER_H
#define P2P_SERVICE_LIBRARIES_CRYPTO_AES_GCM_CIPHER_H

#include <memory>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/crypto_status.h"

namespace cubenet {
namespace mycrypto {

class OsslAesGcmCipherV1 : public CipherBase {
public:
    OsslAesGcmCipherV1() = default;

    Status SetKey(bytes& key) override;

    Status Encrypt(bytes const& plaintext, bytes& ciphertext) override;
    Status Decrypt(bytes const& ciphertext, bytes& plaintext) override;

private:
    bytes secret_key_;
};

using OsslAesGcmCipherV1Ptr = std::shared_ptr<OsslAesGcmCipherV1>;

} // namespace mycrypto
} // namespace cubenet

#endif // P2P_SERVICE_LIBRARIES_CRYPTO_AES_GCM_CIPHER_H
