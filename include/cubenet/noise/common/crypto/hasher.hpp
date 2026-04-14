/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_SRC_CRYPTO_HASHER_HPP
#define CUBELIBP2P_SRC_CRYPTO_HASHER_HPP

#include "include/cubenet/noise/common/outcome.h"

#include <gsl/span>
#include "include/cubenet/noise/common/crypto/common.hpp"

namespace cubelibp2p::crypto {

using cubelibp2p::crypto::common::HashType;

class Hasher {
  public:
    virtual ~Hasher() = default;

    /// appends a new chunk of data
    virtual outcome::result<void> write(gsl::span<const uint8_t> data) = 0;

    /**
     * Calculates the current digest.
     * Does not affect the internal state.
     * New data still could be fed via write method.
     */
    virtual outcome::result<void> digestOut(gsl::span<uint8_t> out) const = 0;

    /// resets the internal state
    virtual outcome::result<void> reset() = 0;

    /// hash size in bytes
    virtual size_t digestSize() const = 0;

    /// block size in bytes for the most optimal hash update via write method
    virtual size_t blockSize() const = 0;

    /// runtime identifiable hasher type
    virtual HashType hashType() const = 0;

    outcome::result<cubelibp2p::common::ByteArray> digest() const {
        outcome::result<cubelibp2p::common::ByteArray> result{outcome::success()};
        result.value().resize(digestSize());
        OUTCOME_TRY(digestOut(result.value()));
        return result;
    }
};
}  // namespace cubelibp2p::crypto

#endif  // CUBELIBP2P_SRC_CRYPTO_HASHER_HPP
