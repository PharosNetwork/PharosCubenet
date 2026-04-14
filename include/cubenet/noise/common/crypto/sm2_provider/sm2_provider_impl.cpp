// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <openssl/ec.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/x509.h>

#include "include/cubenet/noise/common/crypto/common_functions.hpp"
#include "include/cubenet/noise/common/crypto/error.hpp"
#include "include/cubenet/noise/common/crypto/sm2_provider/sm2_provider_impl.hpp"

namespace cubelibp2p::crypto::sm2 {
outcome::result<KeyPair> SM2ProviderImpl::generate() const {
    EVP_PKEY_CTX* pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr);
    if (pctx == nullptr) {
        return KeyGeneratorError::GENERATOR_NOT_INITIALIZED;
    }
    auto free_pctx = gsl::finally([pctx] {
        EVP_PKEY_CTX_free(pctx);
    });

    if (1 != EVP_PKEY_keygen_init(pctx)) {
        return KeyGeneratorError::GENERATOR_NOT_INITIALIZED;
    }

    if (1 != EVP_PKEY_CTX_set_ec_paramgen_curve_nid(pctx, OBJ_sn2nid("SM2"))) {
        return KeyGeneratorError::UNKNOWN_KEY_TYPE;
    }

    EVP_PKEY* pkey{nullptr};
    if (1 != EVP_PKEY_keygen(pctx, &pkey)) {
        return KeyGeneratorError::KEY_GENERATION_FAILED;
    }
    auto free_pkey = gsl::finally([pkey] {
        EVP_PKEY_free(pkey);
    });

    if (1 != EVP_PKEY_set_alias_type(pkey, EVP_PKEY_SM2)) {
        return KeyGeneratorError::KEY_GENERATION_FAILED;
    }
    KeyPair keypair{};

    uint8_t* priv_buf = keypair.private_key.data();
    uint8_t* pub_buf = keypair.public_key.data();

    size_t priv_len = i2d_PrivateKey(pkey, &priv_buf);
    size_t pub_len = i2d_PUBKEY(pkey, &pub_buf);

    if (priv_len != keypair.private_key.size()) {
        return KeyGeneratorError::GET_KEY_BYTES_FAILED;
    }
    if (pub_len != keypair.public_key.size()) {
        return KeyGeneratorError::GET_KEY_BYTES_FAILED;
    }

    return keypair;
}

outcome::result<PublicKey> SM2ProviderImpl::derive(const PrivateKey& private_key) const {
    OUTCOME_TRY(auto evp_pkey, NewEvpPkeyFromBytes(EVP_PKEY_SM2, private_key, d2i_PrivateKey));
    PublicKey public_key{0};
    int pub_len = 0;
    auto pub_buf = public_key.data();

    pub_len = i2d_PUBKEY(evp_pkey.get(), &pub_buf);
    if (pub_len != public_key.size()) {
        return KeyGeneratorError::KEY_DERIVATION_FAILED;
    }

    return public_key;
}

outcome::result<std::vector<uint8_t>> SM2ProviderImpl::dh(const PrivateKey& private_key,
                                                          const PublicKey& public_key) const {
    OUTCOME_TRY(auto ec_privkey, convertBytesToEcKey(private_key, d2i_ECPrivateKey));
    OUTCOME_TRY(auto ec_pubkey, convertBytesToEcKey(public_key, d2i_EC_PUBKEY));

    return Diffie_Hellman(ec_privkey, ec_pubkey);
}

template <typename KeyType>
outcome::result<KeyType> SM2ProviderImpl::convertEcKeyToBytes(const std::shared_ptr<EC_KEY>& ec_key,
                                                              int (*converter)(EC_KEY*,
                                                                               uint8_t**)) const {
    KeyType key{};
    int generated_size = converter(ec_key.get(), nullptr);
    if (generated_size != key.size()) {
        return KeyValidatorError::DIFFERENT_KEY_TYPES;
    }
    uint8_t* key_ptr = key.data();
    generated_size = converter(ec_key.get(), &key_ptr);
    if (generated_size != key.size()) {
        return KeyGeneratorError::INTERNAL_ERROR;
    }
    return key;
}

template <typename KeyType>
outcome::result<std::shared_ptr<EC_KEY>> SM2ProviderImpl::convertBytesToEcKey(
    const KeyType& key,
    EC_KEY* (*converter)(EC_KEY**, const uint8_t**, long)) const {
    const uint8_t* key_ptr = key.data();
    std::shared_ptr<EC_KEY> ec_key{converter(nullptr, &key_ptr, key.size()), EC_KEY_free};
    if (ec_key == nullptr) {
        return KeyValidatorError::DIFFERENT_KEY_TYPES;
    }
    if (EC_KEY_check_key(ec_key.get()) != 1) {
        return KeyGeneratorError::INTERNAL_ERROR;
    }
    return ec_key;
}

}  // namespace cubelibp2p::crypto::sm2