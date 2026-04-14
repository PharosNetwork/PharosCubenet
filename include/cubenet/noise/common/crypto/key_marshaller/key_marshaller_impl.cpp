/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include "include/cubenet/noise/common/crypto/common.hpp"
#include "include/cubenet/noise/common/crypto/crypto_provider.hpp"
#include "include/cubenet/noise/common/crypto/key_marshaller/key_marshaller_impl.hpp"


namespace cubelibp2p::crypto::marshaller {

KeyMarshallerImpl::KeyMarshallerImpl(std::shared_ptr<validator::KeyValidator> key_validator)
        : key_validator_{std::move(key_validator)} {}

outcome::result<ProtobufKey> KeyMarshallerImpl::marshal(const PublicKey& key) const {
    return ProtobufKey{{}};
}

outcome::result<ProtobufKey> KeyMarshallerImpl::marshal(const PrivateKey& key) const {
    return ProtobufKey{{}};
}

outcome::result<PublicKey> KeyMarshallerImpl::unmarshalPublicKey(
    const ProtobufKey& proto_key) const {
    return PublicKey{};
}

outcome::result<PrivateKey> KeyMarshallerImpl::unmarshalPrivateKey(
    const ProtobufKey& proto_key) const {
    return PrivateKey{};
}

}  // namespace cubelibp2p::crypto::marshaller
