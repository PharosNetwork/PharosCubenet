// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/log/logging.h"
#include "include/cubenet/noise/crypto/noise_sm2_dh.h"

#include "include/cubenet/noise/common/crypto/error.hpp"

namespace cubelibp2p::security::noise {
outcome::result<DHKey> NoiseSm2DiffieHellmanImpl::generate() {
    OUTCOME_TRY(auto keypair, sm2_.generate());
    ByteArray priv{keypair.private_key.begin(), keypair.private_key.end()};
    ByteArray pub{keypair.public_key.begin(), keypair.public_key.end()};
    return DHKey{std::move(priv), std::move(pub)};
}

outcome::result<ByteArray> NoiseSm2DiffieHellmanImpl::dh(const ByteArray& private_key,
                                                         const ByteArray& public_key) {
    crypto::sm2::PrivateKey priv;
    crypto::sm2::PublicKey pub;
    if (private_key.size() != priv.size() or public_key.size() != pub.size()) {
        CUBE_LOG_ERROR("sm2dh wrong key size, priv size: %d, expected %d; pub size: %d, expected: %d.",
                   private_key.size(),
                   priv.size(),
                   public_key.size(),
                   pub.size());
        return crypto::OpenSslError::WRONG_KEY_SIZE;
    }
    std::copy_n(private_key.begin(), priv.size(), priv.begin());
    std::copy_n(public_key.begin(), pub.size(), pub.begin());

    return sm2_.dh(priv, pub);
}

int NoiseSm2DiffieHellmanImpl::dhSize() const {
    return 91;
}

std::string NoiseSm2DiffieHellmanImpl::dhName() const {
    return "SM2";
}
}  // namespace cubelibp2p::security::noise
