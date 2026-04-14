// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_SM2_PROVIDER_SM2_PROVIDER_IMPL_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_CRYPTO_SM2_PROVIDER_SM2_PROVIDER_IMPL_HPP

#include "include/cubenet/noise/common/crypto/sm2_provider.hpp"

namespace cubelibp2p::crypto::sm2 {
class SM2ProviderImpl : public Sm2Provider {
  public:
    outcome::result<KeyPair> generate() const override;

    outcome::result<PublicKey> derive(const PrivateKey& private_key) const override;

    outcome::result<std::vector<uint8_t>> dh(const PrivateKey& private_key,
                                             const PublicKey& public_key) const override;

  private:
    template <typename KeyType>
    outcome::result<KeyType> convertEcKeyToBytes(const std::shared_ptr<EC_KEY>& ec_key,
                                                 int (*converter)(EC_KEY*, uint8_t**)) const;

    template <typename KeyType>
    outcome::result<std::shared_ptr<EC_KEY>> convertBytesToEcKey(
        const KeyType& key,
        EC_KEY* (*converter)(EC_KEY**, const uint8_t**, long)) const;
};
}  // namespace cubelibp2p::crypto::sm2

#endif