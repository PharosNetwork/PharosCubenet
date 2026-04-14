// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/log/logging.h"
#include "include/cubenet/noise/crypto/noise_prime256v1dh.h"

#include "include/cubenet/noise/common/crypto/error.hpp"

namespace cubelibp2p::security::noise {

outcome::result<DHKey> NoisePrime256v1DiffieHellmanImpl::generate() {
    OUTCOME_TRY(auto keypair, prime256v1_.generate());
    ByteArray priv{keypair.private_key.begin(), keypair.private_key.end()};
    ByteArray pub{keypair.public_key.begin(), keypair.public_key.end()};
    return DHKey{std::move(priv), std::move(pub)};
}

outcome::result<ByteArray> NoisePrime256v1DiffieHellmanImpl::dh(const ByteArray& private_key,
                                                                const ByteArray& public_key) {
    crypto::ecdsa::PrivateKey priv;
    crypto::ecdsa::PublicKey pub;
    if (private_key.size() != priv.size() or public_key.size() != pub.size()) {
        CUBE_LOG_ERROR(
            "prime256v1 wrong key size, priv size: %d, expected %d; pub size: %d, expected: %d.",
            private_key.size(),
            priv.size(),
            public_key.size(),
            pub.size());
        return crypto::OpenSslError::WRONG_KEY_SIZE;
    }
    std::copy_n(private_key.begin(), priv.size(), priv.begin());
    std::copy_n(public_key.begin(), pub.size(), pub.begin());

    return prime256v1_.dh(priv, pub);
}

int NoisePrime256v1DiffieHellmanImpl::dhSize() const {
    return 91;
}

std::string NoisePrime256v1DiffieHellmanImpl::dhName() const {
    return "Prime256v1";
}

}  // namespace cubelibp2p::security::noise
