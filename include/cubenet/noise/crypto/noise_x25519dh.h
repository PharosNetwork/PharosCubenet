/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */
// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_X25519_DH_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_X25519_DH_HPP

#include "include/cubenet/noise/crypto/interfaces.h"
#include "include/cubenet/noise/crypto/noise_crypto_manager.h"

#include "include/cubenet/noise/common/crypto/x25519_provider/x25519_provider_impl.hpp"

namespace cubelibp2p::security::noise {

/// X25519 DH
class NoiseX25519DiffieHellmanImpl : public DiffieHellman {
  public:
    outcome::result<DHKey> generate() override;

    outcome::result<ByteArray> dh(const ByteArray& private_key,
                                  const ByteArray& public_key) override;

    int dhSize() const override;

    std::string dhName() const override;

  private:
    crypto::x25519::X25519ProviderImpl x25519;
};

REGISTER_DH_ALGO(NoiseX25519DiffieHellmanImpl, "X25519")

}  // namespace cubelibp2p::security::noise

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_NOISE_DH_HPP
