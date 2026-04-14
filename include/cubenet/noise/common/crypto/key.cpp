/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <boost/container_hash/hash.hpp>
#include "include/cubenet/noise/common/crypto/key.hpp"

size_t std::hash<cubelibp2p::crypto::Key>::operator()(const cubelibp2p::crypto::Key& x) const {
    size_t seed = 0;
    boost::hash_combine(seed, x.type);
    boost::hash_combine(seed, boost::hash_range(x.data.begin(), x.data.end()));
    return seed;
}

size_t std::hash<cubelibp2p::crypto::PrivateKey>::operator()(
    const cubelibp2p::crypto::PrivateKey& x) const {
    return std::hash<cubelibp2p::crypto::Key>()(x);
}

size_t std::hash<cubelibp2p::crypto::PublicKey>::operator()(const cubelibp2p::crypto::PublicKey& x) const {
    return std::hash<cubelibp2p::crypto::Key>()(x);
}

size_t std::hash<cubelibp2p::crypto::KeyPair>::operator()(const cubelibp2p::crypto::KeyPair& x) const {
    using cubelibp2p::crypto::PrivateKey;
    using cubelibp2p::crypto::PublicKey;
    size_t seed = 0;
    boost::hash_combine(seed, std::hash<PublicKey>()(x.publicKey));
    boost::hash_combine(seed, std::hash<PrivateKey>()(x.privateKey));
    return seed;
}
