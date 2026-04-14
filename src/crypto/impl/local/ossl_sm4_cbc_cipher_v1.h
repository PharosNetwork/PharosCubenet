// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_OSSL_SM4_CBC_CIPHER_V1_H
#define P2P_SERVICE_OSSL_SM4_CBC_CIPHER_V1_H

#include <memory>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"

namespace cubenet {
namespace mycrypto {

class OsslSm4CbcCipherV1 : public CipherBase {
public:
    OsslSm4CbcCipherV1() = default;

    Status SetKey(bytes& key) override;
    Status Encrypt(bytes const& plaintext, bytes& ciphertext) override; // PKCS#5 padding
    Status Decrypt(bytes const& ciphertext, bytes& plaintext) override;

private:
    bytes secret_key_;
};

using OsslSm4CbcCipherV1Ptr = std::shared_ptr<OsslSm4CbcCipherV1>;

} // namespace mycrypto
} // namespace cubenet

#endif // P2P_SERVICE_OSSL_SM4_CBC_CIPHER_V1_H
