// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_AESGCM_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_AESGCM_HPP

#include "include/cubenet/noise/crypto/interfaces.h"
#include "include/cubenet/noise/crypto/noise_aead_impl.h"
#include "include/cubenet/noise/crypto/noise_crypto_manager.h"

#include "include/cubenet/noise/common/crypto/aes_gcm/aes_gcm_impl.hpp"

namespace cubelibp2p::security::noise {

class NamedAesGcmImpl : public NamedAEADCipher {
  public:
    ~NamedAesGcmImpl() override = default;

    inline std::shared_ptr<AEADCipher> cipher(Key32 key) override {
        return std::make_shared<NoiseAeadImpl<crypto::aesgcm::AesGcmImpl>>(key);
    }

    std::string cipherName() const override {
        return "AesGcm";
    }
};

REGISTER_AEAD_ALGO(NamedAesGcmImpl, "AesGcm")
}  // namespace cubelibp2p::security::noise

#endif