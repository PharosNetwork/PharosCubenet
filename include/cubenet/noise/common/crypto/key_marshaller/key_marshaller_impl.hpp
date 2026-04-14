/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_CRYPTO_MARSHALER_KEY_MARSHALER_IMPL_HPP
#define CUBELIBP2P_CRYPTO_MARSHALER_KEY_MARSHALER_IMPL_HPP

#include <memory>

#include "include/cubenet/noise/common/crypto/error.hpp"
#include "include/cubenet/noise/common/crypto/key.hpp"
#include "include/cubenet/noise/common/crypto/key_marshaller.hpp"
#include "include/cubenet/noise/common/crypto/key_validator.hpp"

namespace cubelibp2p::crypto::marshaller {
  class KeyMarshallerImpl : public KeyMarshaller {
   public:
    explicit KeyMarshallerImpl(
        std::shared_ptr<validator::KeyValidator> key_validator);

    ~KeyMarshallerImpl() override = default;

    outcome::result<ProtobufKey> marshal(const PublicKey &key) const override;

    outcome::result<ProtobufKey> marshal(const PrivateKey &key) const override;

    outcome::result<PublicKey> unmarshalPublicKey(
        const ProtobufKey &key) const override;

    outcome::result<PrivateKey> unmarshalPrivateKey(
        const ProtobufKey &key) const override;

   private:
    std::shared_ptr<validator::KeyValidator> key_validator_;
  };
}  // namespace cubelibp2p::crypto::marshaller

#endif  // CUBELIBP2P_CRYPTO_MARSHALER_KEY_MARSHALER_IMPL_HPP
