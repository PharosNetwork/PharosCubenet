/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_HMAC_HMAC_PROVIDER_IMPL_HPP
#define CUBELIBP2P_CRYPTO_HMAC_HMAC_PROVIDER_IMPL_HPP

#include <gsl/span>
#include "include/cubenet/noise/common/crypto/hmac_provider.hpp"

namespace cubelibp2p::crypto::hmac {

  class HmacProviderImpl : public HmacProvider {
   public:
    outcome::result<ByteArray> calculateDigest(
        HashType hash_type, const ByteArray &key,
        gsl::span<const uint8_t> message) const override;
  };
}  // namespace cubelibp2p::crypto::hmac

#endif  // CUBELIBP2P_CRYPTO_HMAC_HMAC_PROVIDER_IMPL_HPP
