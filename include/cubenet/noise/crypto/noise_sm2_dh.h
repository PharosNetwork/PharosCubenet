// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SM2_DH_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_SM2_DH_HPP

#include "include/cubenet/noise/crypto/interfaces.h"
#include "include/cubenet/noise/crypto/noise_crypto_manager.h"

#include "include/cubenet/noise/common/crypto/sm2_provider/sm2_provider_impl.hpp"

namespace cubelibp2p::security::noise {
class NoiseSm2DiffieHellmanImpl : public DiffieHellman {
  public:
    outcome::result<DHKey> generate() override;

    outcome::result<ByteArray> dh(const ByteArray& private_key,
                                  const ByteArray& public_key) override;

    int dhSize() const override;

    std::string dhName() const override;

  private:
    crypto::sm2::SM2ProviderImpl sm2_;
};

REGISTER_DH_ALGO(NoiseSm2DiffieHellmanImpl, "SM2")

}  // namespace cubelibp2p::security::noise

#endif