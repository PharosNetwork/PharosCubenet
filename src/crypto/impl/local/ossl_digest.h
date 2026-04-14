// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_DIGEST_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_DIGEST_H_

#include <string>
#include <vector>
#include "include/cubenet/common/type_define.h"

namespace cubenet {
namespace mycrypto {

class Sha256 {
public:
    static const size_t kDigestLength = 32;
    static bool Digest(bytesConstRef input, bytesRef output);
    static bool Digest(std::vector<std::string> const& inputs, bytes& output);
};

class Keccak256 {
public:
    static const size_t kDigestLength = 32;
    static bool Digest(bytesConstRef input, bytesRef output);
};

/*
 * TEE is currently using customized OpenSSL w/o SM3 support.
 */
class Sm3_256 {
public:
    static const size_t kDigestLength = 32;
    static bool Digest(bytesConstRef input, bytesRef output);
    static bool Digest(std::vector<std::string> const& inputs, bytes& output);
};

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_OSSL_DIGEST_H_
