/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_HMAC_HMAC_PROVIDER_HPP
#define CUBELIBP2P_CRYPTO_HMAC_HMAC_PROVIDER_HPP

#include <gsl/span>
#include "include/cubenet/noise/common/types.h"
#include "include/cubenet/noise/common/crypto/common.hpp"
#include "include/cubenet/noise/common/crypto/hasher.hpp"
#include "include/cubenet/noise/common/outcome.h"

namespace cubelibp2p::crypto::hmac {

  using ByteArray = cubelibp2p::common::ByteArray;
  using HashType = common::HashType;

  /// HMAC that supports stream data feeding interface
  class HmacProviderCtr : public Hasher {};

  /**
   * @class HmacProvider provides HMAC functionality
   * allows calculating message authentication code
   * involving a cryptographic hash function
   * and a secret cryptographic key
   */
  class HmacProvider {
   public:
    virtual ~HmacProvider() = default;

    /**
     * @brief calculates digests
     * @param hash_type hash type
     * @param key secret key
     * @param message source message
     * @return message digest if calculation was successful, error otherwise
     */
    virtual outcome::result<ByteArray> calculateDigest(
        HashType hash_type, const ByteArray &key,
        gsl::span<const uint8_t> message) const = 0;
  };
}  // namespace cubelibp2p::crypto::hmac

#endif  // CUBELIBP2P_CRYPTO_HMAC_HMAC_PROVIDER_HPP
