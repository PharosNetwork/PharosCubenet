// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "src/crypto/impl/local/ossl_digest.h"

#include "./keccak_chain.h"

#include <string>
#include <vector>

#include <openssl/sha.h>
#include <openssl/evp.h>

#include "include/cubenet/common/type_define.h"

namespace cubenet {
namespace mycrypto {

bool Sha256::Digest(bytesConstRef input, bytesRef output) {
    // output.resize(kDigestLength);
    if (output.size() != kDigestLength) {
        return false;
    }
    // A wrapper of OpenSSL's SHA256 implementation.
    SHA256(input.data(), input.size(), output.data());
    return true;
}

bool Sha256::Digest(std::vector<std::string> const& inputs, bytes& output) {
    output.resize(kDigestLength);
    h256 res;
    SHA256_CTX ctx;
    if (SHA256_Init(&ctx) != 1) {
        OPENSSL_cleanse(&ctx, sizeof(ctx));
        return false;
    }
    for (auto& input : inputs) {
        if (SHA256_Update(&ctx, input.data(), input.size()) != 1) {
            OPENSSL_cleanse(&ctx, sizeof(ctx));
            return false;
        }
    }
    if (SHA256_Final(output.data(), &ctx) != 1) {
        OPENSSL_cleanse(&ctx, sizeof(ctx));
        return false;
    }
    OPENSSL_cleanse(&ctx, sizeof(ctx));
    return true;
}

bool Keccak256::Digest(bytesConstRef input, bytesRef output) {
    // output.resize(kDigestLength);
    if (output.size() != kDigestLength) {
        return false;
    }
    // From keccak_tiny keccak_256.
    keccak_256(output.data(), kDigestLength, input.data(), input.size());
    return true;
}

/*-
 * GB/T 32905-2016
 */
bool Sm3_256::Digest(bytesConstRef input, bytesRef output) {
    // output.resize(kDigestLength);
    if (output.size() != kDigestLength) {
        return false;
    }
    int ret = EVP_Digest(input.data(), input.size(), output.data(), nullptr, EVP_sm3(), nullptr);
    return (ret == 1);
}

bool Sm3_256::Digest(std::vector<std::string> const& inputs, bytes& output) {
    output.resize(kDigestLength);
    EVP_MD_CTX *sm3_ctx = EVP_MD_CTX_new();
    if (sm3_ctx == nullptr) {
        return false;
    }
    const EVP_MD *md_ptr = EVP_sm3();
    if (EVP_DigestInit(sm3_ctx, md_ptr) != 1) {
        EVP_MD_CTX_free(sm3_ctx);
        return false;
    }
    for (auto &input : inputs) {
        if (EVP_DigestUpdate(sm3_ctx, input.data(), input.size()) != 1) {
            EVP_MD_CTX_free(sm3_ctx);
            return false;
        }
    }
    if (EVP_DigestFinal(sm3_ctx, output.data(), nullptr) != 1) {
        EVP_MD_CTX_free(sm3_ctx);
        return false;
    }
    EVP_MD_CTX_free(sm3_ctx);
    return true;
}

}  // namespace mycrypto
}  // namespace cubenet
