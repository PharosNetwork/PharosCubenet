/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_COMMON_FUNCTIONS_HPP
#define CUBELIBP2P_COMMON_FUNCTIONS_HPP

#include "include/cubenet/noise/common/outcome.h"
#include <openssl/ec.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/x509.h>

#include <algorithm>
#include <array>
#include <gsl/span>
#include <memory>
#include <vector>

namespace cubelibp2p::crypto {

template <typename Array>
std::vector<uint8_t> asVector(const Array& key) {
    std::vector<uint8_t> result;
    result.resize(key.size(), 0);
    std::copy_n(key.begin(), key.size(), result.begin());
    return result;
}

template <typename Array>
Array asArray(const std::vector<uint8_t>& bytes) {
    Array key;
    std::copy_n(bytes.begin(), key.size(), key.begin());
    return key;
}

/**
 * Initializes EC_KEY structure with private and public key from private key
 * bytes
 * @param nid - curve group identifier for the key, ex. NID_secp256k1
 * @param private_key - private key bytes
 * @return shared pointer to EC_KEY with overridden destructor
 */
outcome::result<std::shared_ptr<EC_KEY>> EcKeyFromPrivateKeyBytes(
    int nid,
    gsl::span<const uint8_t> private_key);

/**
 * Initializes EVP_PKEY structure from private or public key bytes
 * @tparam ReaderFunc type of restore method. ex. EVP_PKEY_new_raw_private_key
 * or EVP_PKEY_new_raw_public_key
 * @param type - key type (almost the same as nid for ECC). ex.
 * EVP_PKEY_ED25519
 * @param key_bytes - raw representation of the source key
 * @param reader - pointer to a function of type ReaderFunc
 * @return shared pointer to EVP_PKEY with overridden destructor
 */
template <typename ReaderFunc>
outcome::result<std::shared_ptr<EVP_PKEY>> NewEvpPkeyFromBytes(int type,
                                                               gsl::span<const uint8_t> key_bytes,
                                                               ReaderFunc* reader);

/*
 * The following template instantiation serves for both -
 * EVP_PKEY_new_raw_private_key and EVP_PKEY_new_raw_public_key
 * since their types are identical.
 */
outcome::result<std::shared_ptr<EVP_PKEY>>
NewEvpPkeyFromBytes(int, gsl::span<const uint8_t>, decltype(EVP_PKEY_new_raw_public_key)*);

outcome::result<std::shared_ptr<EVP_PKEY>> NewEvpPkeyFromBytes(gsl::span<const uint8_t>,
                                                               decltype(d2i_PUBKEY)*);

outcome::result<std::shared_ptr<EVP_PKEY>> NewEvpPkeyFromBytes(int,
                                                               gsl::span<const uint8_t>,
                                                               decltype(d2i_PrivateKey)*);

/**
 * @brief Generate EC signature based on key type
 * @param digest - message hash
 * @param key - private key
 * @param output - signature result
 * @return EC signature or error code
 */
outcome::result<std::vector<uint8_t>> GenerateEcSignature(gsl::span<const uint8_t> digest,
                                                          const std::shared_ptr<EC_KEY>& key);

/**
 * @brief Verify EC signature based on key type
 * @param digest - message hash
 * @param signature - bytes of the EC signature
 * @param key - EC public key
 * @return signature status or error code
 */
outcome::result<bool> VerifyEcSignature(gsl::span<const uint8_t> digest,
                                        gsl::span<const uint8_t> signature,
                                        const std::shared_ptr<EC_KEY>& key);

outcome::result<std::vector<uint8_t>> Diffie_Hellman(const std::shared_ptr<EVP_PKEY>& private_key,
                                                     const std::shared_ptr<EVP_PKEY>& public_key);

outcome::result<std::vector<uint8_t>> Diffie_Hellman(const std::shared_ptr<EC_KEY>& private_key,
                                                     const std::shared_ptr<EC_KEY>& public_key);

outcome::result<std::shared_ptr<EVP_PKEY>> EcKey2EvpPkey(const std::shared_ptr<EC_KEY>& key);

}  // namespace cubelibp2p::crypto

#endif  // CUBELIBP2P_COMMON_FUNCTIONS_HPP
