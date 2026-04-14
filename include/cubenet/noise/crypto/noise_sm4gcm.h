// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SM4GCM_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SM4GCM_HPP

#include "include/cubenet/noise/crypto/interfaces.h"
#include "include/cubenet/noise/crypto/noise_aead_impl.h"
#include "include/cubenet/noise/crypto/noise_crypto_manager.h"

#include "include/cubenet/noise/common/crypto/sm4_gcm/sm4_gcm_impl.hpp"

namespace cubelibp2p::security::noise {

class NamedSm4GcmImpl : public NamedAEADCipher {
  public:
    ~NamedSm4GcmImpl() override = default;

    inline std::shared_ptr<AEADCipher> cipher(Key32 key) override {
        return std::make_shared<NoiseAeadImpl<crypto::sm4gcm::Sm4GcmImpl>>(key);
    }

    inline std::string cipherName() const override {
        return "SM4Gcm";
    }
};

REGISTER_AEAD_ALGO(NamedSm4GcmImpl, "SM4Gcm")
}  // namespace cubelibp2p::security::noise

#endif