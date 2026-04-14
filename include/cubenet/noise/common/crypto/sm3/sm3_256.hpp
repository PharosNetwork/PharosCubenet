// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_SM3_HPP
#define CUBELIBP2P_SM3_HPP

#include "include/cubenet/noise/common/types.h"
#include <openssl/ec.h>
#include <openssl/err.h>
#include <openssl/evp.h>

#include <gsl/span>
#include "include/cubenet/noise/common/crypto/hasher.hpp"

namespace cubelibp2p::crypto {
class Sm3_256 : public Hasher {
  public:
    Sm3_256();

    ~Sm3_256() override;

    outcome::result<void> write(gsl::span<const uint8_t> data) override;

    outcome::result<void> digestOut(gsl::span<uint8_t> out) const override;

    outcome::result<void> reset() override;

    size_t digestSize() const override;

    size_t blockSize() const override;

    HashType hashType() const override;

  private:
    void sinkCtx();

    EVP_MD_CTX* ctx_;
    bool initialized_;
};

outcome::result<cubelibp2p::common::Hash256> sm3_256(gsl::span<const uint8_t> input);

}  // namespace cubelibp2p::crypto

#endif  // CUBELIBP2P_SM3_HPP