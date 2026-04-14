/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/log/logging.h"
#include "include/cubenet/noise/crypto/noise_x25519dh.h"

#include "include/cubenet/noise/common/crypto/error.hpp"

namespace cubelibp2p::security::noise {

outcome::result<DHKey> NoiseX25519DiffieHellmanImpl::generate() {
    OUTCOME_TRY(auto keypair, x25519.generate());
    ByteArray priv{keypair.private_key.begin(), keypair.private_key.end()};
    ByteArray pub{keypair.public_key.begin(), keypair.public_key.end()};
    return DHKey{std::move(priv), std::move(pub)};
}

outcome::result<ByteArray> NoiseX25519DiffieHellmanImpl::dh(const ByteArray& private_key,
                                                            const ByteArray& public_key) {
    crypto::x25519::PrivateKey priv;
    crypto::x25519::PublicKey pub;
    if (private_key.size() != priv.size() or public_key.size() != pub.size()) {
        return crypto::OpenSslError::WRONG_KEY_SIZE;
    }
    std::copy_n(private_key.begin(), priv.size(), priv.begin());
    std::copy_n(public_key.begin(), pub.size(), pub.begin());
    return x25519.dh(priv, pub);
}

int NoiseX25519DiffieHellmanImpl::dhSize() const {
    return 32;
}

std::string NoiseX25519DiffieHellmanImpl::dhName() const {
    return "X25519";
}
}  // namespace cubelibp2p::security::noise
