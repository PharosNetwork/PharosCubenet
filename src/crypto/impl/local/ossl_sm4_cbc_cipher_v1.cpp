// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/impl/local/ossl_sm4_cbc_cipher_v1.h"

#include <utility>
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/openssl_helpers.h"
#include "include/cubenet/log/logging.h"

#include <openssl/evp.h>
#include <openssl/rand.h>

namespace cubenet {
namespace mycrypto {

const int kDefaultIvLen = 16;
const int kDefaultKeyLen = 16;

Status OsslSm4CbcCipherV1::SetKey(bytes& key) {
    if (key.empty()) {
        key.resize(kDefaultKeyLen);
        RAND_bytes(key.data(), static_cast<int>(kDefaultKeyLen));
    } else if (static_cast<int>(key.size()) != kDefaultKeyLen) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "AES-GCM secret key length not match. ");
    }

    secret_key_ = key;
    return Status::OK;
}

Status OsslSm4CbcCipherV1::Encrypt(bytes const &plaintext, bytes &ciphertext) {

    bytes iv, encrypted;
    iv.resize(kDefaultIvLen);
    RAND_bytes(iv.data(), static_cast<int>(kDefaultIvLen));

    Status ms = OsslSm4CbcEncrypt(plaintext, iv, secret_key_, encrypted);
    if (!ms.ok()) {
        return ms;
    }

    SymCiphertext ciphertext_v1;
    ciphertext_v1.algo_ = AlgoId::CIPHER_SM4_CBC_LOCAL_V1;
    ciphertext_v1.iv_ = std::move(iv);
    ciphertext_v1.tag_.resize(0);
    ciphertext_v1.encrypted_ = std::move(encrypted);

    ciphertext = ciphertext_v1.ToBytes();

    return Status::OK;
}


// EVP_aes_128_cbc()   // no auth
// EVP_aes_128_cbc_hmac_sha1()   // auth with hmac
Status OsslSm4CbcCipherV1::Decrypt(bytes const &ciphertext, bytes &plaintext) {

    if (secret_key_.empty()) {
        return STATUS(ErrorCode::CRYPTO_INVALID_MESSAGE, "secret key is empty");
    }

    SymCiphertext ciphertext_v1;
    Status ms = ciphertext_v1.FromBytes(ciphertext);
    if (!ms.ok()) {
        return ms;
    }

    return OsslSm4CbcDecrypt(ciphertext_v1.encrypted_, ciphertext_v1.iv_, secret_key_, plaintext);
}

} // namespace mycrypto
} // namespace cubenet
