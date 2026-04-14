/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <gsl/span>
#include "include/cubenet/noise/common/crypto/hmac_provider/hmac_provider_ctr_impl.hpp"
#include "include/cubenet/noise/common/crypto/hmac_provider/hmac_provider_impl.hpp"

namespace cubelibp2p::crypto::hmac {
using ByteArray = cubelibp2p::common::ByteArray;

outcome::result<ByteArray> HmacProviderImpl::calculateDigest(
    HashType hash_type,
    const ByteArray& key,
    gsl::span<const uint8_t> message) const {
    HmacProviderCtrImpl hmac{hash_type, key};
    OUTCOME_TRY(hmac.write(message));
    return hmac.digest();
}

}  // namespace cubelibp2p::crypto::hmac
