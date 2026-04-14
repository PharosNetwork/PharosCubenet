// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_prime256v1_DH_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_prime256v1_DH_HPP

#include "include/cubenet/noise/crypto/interfaces.h"
#include "include/cubenet/noise/crypto/noise_crypto_manager.h"

#include "include/cubenet/noise/common/crypto/ecdsa_provider/ecdsa_provider_impl.hpp"

namespace cubelibp2p::security::noise {
class NoisePrime256v1DiffieHellmanImpl : public DiffieHellman {
  public:
    outcome::result<DHKey> generate() override;

    outcome::result<ByteArray> dh(const ByteArray& private_key,
                                  const ByteArray& public_key) override;

    int dhSize() const override;

    std::string dhName() const override;

  private:
    crypto::ecdsa::EcdsaProviderImpl prime256v1_;
};
REGISTER_DH_ALGO(NoisePrime256v1DiffieHellmanImpl, "Prime256v1")
}  // namespace cubelibp2p::security::noise

#endif