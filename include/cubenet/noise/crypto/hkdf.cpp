/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/noise/crypto/interfaces.h"

#include "include/cubenet/noise/common/crypto/hmac_provider/hmac_provider_ctr_impl.hpp"

OUTCOME_CPP_DEFINE_CATEGORY(cubelibp2p::security::noise, HKDFError, e) {
    using E = cubelibp2p::security::noise::HKDFError;
    switch (e) {
        case E::ILLEGAL_OUTPUTS_NUMBER:
            return "Noise HKDF() may produce one, two, or three outputs only";
    }
    return "unknown";
}

namespace cubelibp2p::security::noise {

using HMAC = crypto::hmac::HmacProviderCtrImpl;

outcome::result<HKDFResult> hkdf(HashType hash_type,
                                 size_t outputs,
                                 gsl::span<const uint8_t> chaining_key,
                                 gsl::span<const uint8_t> input_key_material) {
    if (0 == outputs or outputs > 3) {
        return HKDFError::ILLEGAL_OUTPUTS_NUMBER;
    }
    HKDFResult result;

    HMAC temp_mac{hash_type, spanToVec(chaining_key)};
    OUTCOME_TRY(temp_mac.write(input_key_material));
    OUTCOME_TRY(auto temp_key, temp_mac.digest());

    HMAC out1_mac{hash_type, temp_key};
    ByteArray one(1, 0x01);
    OUTCOME_TRY(out1_mac.write(one));
    OUTCOME_TRY(auto out1, out1_mac.digest());
    result.one = out1;
    if (1 == outputs) {
        return result;
    }

    HMAC out2_mac{hash_type, temp_key};
    OUTCOME_TRY(out2_mac.write(out1));
    ByteArray two(1, 0x02);
    OUTCOME_TRY(out2_mac.write(two));
    OUTCOME_TRY(auto out2, out2_mac.digest());
    result.two = out2;
    if (2 == outputs) {
        return result;
    }

    HMAC out3_mac{hash_type, temp_key};
    OUTCOME_TRY(out3_mac.write(out2));
    ByteArray three(1, 0x03);
    OUTCOME_TRY(out3_mac.write(three));
    OUTCOME_TRY(auto out3, out3_mac.digest());
    result.three = out3;

    return result;
}

}  // namespace cubelibp2p::security::noise
