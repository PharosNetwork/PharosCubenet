/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/noise/common/crypto/ecdsa_provider/ecdsa_provider_impl.hpp"

#include <openssl/err.h>
#include <openssl/obj_mac.h>
#include <openssl/x509.h>

#include <gsl/span>
#include <gsl/util>

#include "include/cubenet/noise/common/crypto/common_functions.hpp"
#include "include/cubenet/noise/common/crypto/error.hpp"
#include "include/cubenet/noise/common/crypto/sha/sha256.hpp"

namespace cubelibp2p::crypto::ecdsa {
outcome::result<KeyPair> EcdsaProviderImpl::generate() const {
    std::shared_ptr<EC_KEY> ec_key{EC_KEY_new_by_curve_name(NID_X9_62_prime256v1), EC_KEY_free};
    EC_KEY_set_asn1_flag(ec_key.get(), OPENSSL_EC_NAMED_CURVE);
    if (EC_KEY_generate_key(ec_key.get()) != 1) {
        return KeyGeneratorError::KEY_GENERATION_FAILED;
    }
    OUTCOME_TRY(auto private_key, convertEcKeyToBytes<PrivateKey>(ec_key, i2d_ECPrivateKey));
    OUTCOME_TRY(auto public_key, convertEcKeyToBytes<PublicKey>(ec_key, i2d_EC_PUBKEY));
    return KeyPair{private_key, public_key};
}

outcome::result<PublicKey> EcdsaProviderImpl::derive(const PrivateKey& key) const {
    OUTCOME_TRY(auto ec_key, convertBytesToEcKey(key, d2i_ECPrivateKey));
    const BIGNUM* private_num = EC_KEY_get0_private_key(ec_key.get());
    EC_POINT* ec_point = EC_POINT_new(EC_KEY_get0_group(ec_key.get()));
    auto free_ec_point = gsl::finally([ec_point]() {
        EC_POINT_free(ec_point);
    });
    if (EC_POINT_mul(EC_KEY_get0_group(ec_key.get()),
                     ec_point,
                     private_num,
                     nullptr,
                     nullptr,
                     nullptr)
        != 1) {
        return KeyGeneratorError::KEY_GENERATION_FAILED;
    }
    if (EC_KEY_set_public_key(ec_key.get(), ec_point) != 1) {
        return KeyGeneratorError::KEY_GENERATION_FAILED;
    }
    OUTCOME_TRY(auto public_key, convertEcKeyToBytes<PublicKey>(ec_key, i2d_EC_PUBKEY));
    return public_key;
}

outcome::result<Signature> EcdsaProviderImpl::sign(gsl::span<const uint8_t> message,
                                                   const PrivateKey& key) const {
    OUTCOME_TRY(auto digest, sha256(message));
    return signPrehashed(digest, key);
}

outcome::result<Signature> EcdsaProviderImpl::signPrehashed(const PrehashedMessage& message,
                                                            const PrivateKey& key) const {
    OUTCOME_TRY(auto ec_key, convertBytesToEcKey(key, d2i_ECPrivateKey));
    OUTCOME_TRY(auto signature, GenerateEcSignature(message, ec_key));
    return std::move(signature);
}

outcome::result<bool> EcdsaProviderImpl::verify(gsl::span<const uint8_t> message,
                                                const Signature& signature,
                                                const PublicKey& key) const {
    OUTCOME_TRY(auto digest, sha256(message));
    return verifyPrehashed(digest, signature, key);
}

outcome::result<bool> EcdsaProviderImpl::verifyPrehashed(const PrehashedMessage& message,
                                                         const Signature& signature,
                                                         const PublicKey& public_key) const {
    OUTCOME_TRY(auto ec_key, convertBytesToEcKey(public_key, d2i_EC_PUBKEY));
    OUTCOME_TRY(auto signature_status, VerifyEcSignature(message, signature, ec_key));
    return signature_status;
}

outcome::result<std::vector<uint8_t>> EcdsaProviderImpl::dh(const PrivateKey& private_key,
                                                            const PublicKey& public_key) const {
    OUTCOME_TRY(auto ec_privkey, convertBytesToEcKey(private_key, d2i_ECPrivateKey));
    OUTCOME_TRY(auto ec_pubkey, convertBytesToEcKey(public_key, d2i_EC_PUBKEY));

    OUTCOME_TRY(auto shared_secret, Diffie_Hellman(ec_privkey, ec_pubkey));
    return shared_secret;
}

template <typename KeyType>
outcome::result<KeyType> EcdsaProviderImpl::convertEcKeyToBytes(
    const std::shared_ptr<EC_KEY>& ec_key,
    int (*converter)(const EC_KEY*, unsigned char**)) const {
    KeyType key{};
    size_t generated_size = converter(ec_key.get(), nullptr);
    if (generated_size != key.size()) {
        return KeyValidatorError::DIFFERENT_KEY_TYPES;
    }
    unsigned char* key_ptr = key.data();
    generated_size = converter(ec_key.get(), &key_ptr);
    if (generated_size != key.size()) {
        return KeyGeneratorError::INTERNAL_ERROR;
    }
    return key;
}
template <typename KeyType>
outcome::result<std::shared_ptr<EC_KEY>> EcdsaProviderImpl::convertBytesToEcKey(
    const KeyType& key,
    EC_KEY* (*converter)(EC_KEY**, const uint8_t**, long)) const {
    const unsigned char* key_ptr = key.data();
    std::shared_ptr<EC_KEY> ec_key{converter(nullptr, &key_ptr, key.size()), EC_KEY_free};
    if (ec_key == nullptr) {
        return KeyValidatorError::DIFFERENT_KEY_TYPES;
    }
    if (EC_KEY_check_key(ec_key.get()) != 1) {
        return KeyGeneratorError::INTERNAL_ERROR;
    }
    return ec_key;
}

}  // namespace cubelibp2p::crypto::ecdsa
