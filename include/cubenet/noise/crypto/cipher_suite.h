/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_CIPHER_SUITE_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_CIPHER_SUITE_HPP

#include "include/cubenet/noise/crypto/interfaces.h"

namespace cubelibp2p::security::noise {

class CipherSuiteImpl : public CipherSuite {
  public:
    CipherSuiteImpl(std::shared_ptr<DiffieHellman> dh,
                    std::shared_ptr<NamedHasher> hash,
                    std::shared_ptr<NamedAEADCipher> cipher);

    outcome::result<DHKey> generate() override;

    outcome::result<ByteArray> dh(const ByteArray& private_key,
                                  const ByteArray& public_key) override;

    int dhSize() const override;

    std::string dhName() const override;

    std::shared_ptr<crypto::Hasher> hash() override;

    std::string hashName() const override;

    std::shared_ptr<AEADCipher> cipher(Key32 key) override;

    std::string cipherName() const override;

    std::string name() override;

  private:
    std::shared_ptr<DiffieHellman> dh_;
    std::shared_ptr<NamedHasher> hash_;
    std::shared_ptr<NamedAEADCipher> cipher_;
};

}  // namespace cubelibp2p::security::noise
#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_CIPHER_SUITE_HPP
