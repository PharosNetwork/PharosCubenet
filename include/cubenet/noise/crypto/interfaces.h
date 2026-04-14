/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_INTERFACES_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_INTERFACES_HPP

#include "include/cubenet/common/cubenet_buffer.h"
#include "include/cubenet/noise/common/outcome.h"
#include "include/cubenet/noise/common/types.h"

#include <boost/optional.hpp>
#include "include/cubenet/noise/common/crypto/common.hpp"
#include "include/cubenet/noise/common/crypto/common_functions.hpp"
#include "include/cubenet/noise/common/crypto/hasher.hpp"
#include <tuple>

namespace cubelibp2p::security::noise {

using Key32 = std::array<uint8_t, 32>;
using cubelibp2p::crypto::asArray;
using cubelibp2p::crypto::asVector;

using cubenet::ABuffer;
using crypto::common::HashType;
using cubelibp2p::common::ByteArray;

struct HKDFResult {
    ByteArray one;
    ByteArray two;
    ByteArray three;
};

enum class HKDFError {
    ILLEGAL_OUTPUTS_NUMBER = 1,
};

template <typename T>
std::vector<T> spanToVec(gsl::span<const T> data) {
    return std::vector<T>(data.begin(), data.end());
}

outcome::result<HKDFResult> hkdf(HashType hash_type,
                                 size_t outputs,
                                 gsl::span<const uint8_t> chaining_key,
                                 gsl::span<const uint8_t> input_key_material);

struct DHKey {
    ByteArray priv;
    ByteArray pub;
};

class DiffieHellman {
  public:
    virtual ~DiffieHellman() = default;

    /// generates a key pair
    virtual outcome::result<DHKey> generate() = 0;

    /// does a Diffie-Hellman calculation between the given keys
    virtual outcome::result<ByteArray> dh(const ByteArray& private_key,
                                          const ByteArray& public_key) = 0;

    /// returns the size in bytes of the result of dh computation
    virtual int dhSize() const = 0;

    /// algorithm identifier used in Noise handshake
    virtual std::string dhName() const = 0;
};

class NamedHasher {
  public:
    virtual ~NamedHasher() = default;

    virtual std::shared_ptr<crypto::Hasher> hash() = 0;

    virtual std::string hashName() const = 0;
};

// has to be initialized with a key
class AEADCipher {
  public:
    virtual ~AEADCipher() = default;

    virtual outcome::result<ByteArray> encrypt(gsl::span<const uint8_t> precompiled_out,
                                               uint64_t nonce,
                                               gsl::span<const uint8_t> plaintext,
                                               gsl::span<const uint8_t> aad) = 0;

    virtual outcome::result<ByteArray> decrypt(gsl::span<const uint8_t> precompiled_out,
                                               uint64_t nonce,
                                               gsl::span<const uint8_t> ciphertext,
                                               gsl::span<const uint8_t> aad) = 0;

    virtual outcome::result<ABuffer> encrypt(uint64_t nonce,
                                             gsl::span<const uint8_t> plaintext,
                                             gsl::span<const uint8_t> aad) = 0;

    virtual outcome::result<ABuffer> decrypt(uint64_t nonce,
                                             gsl::span<const uint8_t> ciphertext,
                                             gsl::span<const uint8_t> aad) = 0;
};

class NamedAEADCipher {
  public:
    virtual ~NamedAEADCipher() = default;

    virtual std::shared_ptr<AEADCipher> cipher(Key32 key) = 0;

    virtual std::string cipherName() const = 0;
};

/// A set of three algos: DH, hash and AEAD cipher
class CipherSuite : public DiffieHellman, public NamedHasher, public NamedAEADCipher {
  public:
    virtual ~CipherSuite() = default;

    virtual std::string name() = 0;
};

}  // namespace cubelibp2p::security::noise

OUTCOME_HPP_DECLARE_ERROR(cubelibp2p::security::noise, HKDFError);

#endif  // CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_INTERFACES_HPP
