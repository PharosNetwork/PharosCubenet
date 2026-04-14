/**
 * Copyright Soramitsu Co., Ltd. All Rights Reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <openssl/err.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

#include "include/cubenet/noise/common/crypto/rsa_provider/rsa_provider_impl.hpp"
#include "include/cubenet/noise/common/crypto/sha/sha256.hpp"
#include <memory>

using Hash256 = cubelibp2p::common::Hash256;

namespace {
/// encode cryptographic key in `ASN.1 DER` format
template <class KeyStructure, class Function>
outcome::result<std::vector<uint8_t>> encodeKeyDer(KeyStructure* ks, Function* function) {
    unsigned char* buffer = nullptr;
    auto cleanup = gsl::finally([pptr = &buffer]() {
        if (*pptr != nullptr) {
            OPENSSL_free(*pptr);
        }
    });

    int length = function(ks, &buffer);
    if (length < 0) {
        return cubelibp2p::crypto::KeyGeneratorError::KEY_GENERATION_FAILED;
    }

    auto span = gsl::make_span(buffer, length);
    return std::vector<uint8_t>{span.begin(), span.end()};
}
}  // namespace

namespace cubelibp2p::crypto::rsa {

outcome::result<KeyPair> RsaProviderImpl::generate(RSAKeyType rsa_bitness) const {
    int bits{0};
    switch (rsa_bitness) {
        case RSAKeyType::RSA1024:
            bits = 1024;
            break;
        case RSAKeyType::RSA4096:
            bits = 4096;
            break;
        case RSAKeyType::RSA2048:
        default:
            bits = 2048;
    }

    int ret{0};
    RSA* rsa{nullptr};
    BIGNUM* bne{nullptr};
    // clean up automatically
    auto cleanup = gsl::finally([&]() {
        if (nullptr != rsa) {
            RSA_free(rsa);
        }
        if (nullptr != bne) {
            BN_free(bne);
        }
    });

    constexpr uint64_t exp = RSA_F4;

    // 1. generate rsa state
    bne = BN_new();
    ret = BN_set_word(bne, exp);
    if (ret != 1) {
        return KeyGeneratorError::KEY_GENERATION_FAILED;
    }

    // 2. generate keys
    rsa = RSA_new();
    ret = RSA_generate_key_ex(rsa, bits, bne, nullptr);
    if (ret != 1) {
        return KeyGeneratorError::KEY_GENERATION_FAILED;
    }

    OUTCOME_TRY(auto private_bytes, encodeKeyDer(rsa, i2d_RSAPrivateKey));
    OUTCOME_TRY(auto public_bytes, encodeKeyDer(rsa, i2d_RSA_PUBKEY));

    return KeyPair{private_bytes, public_bytes};
}

outcome::result<PublicKey> RsaProviderImpl::derive(const PrivateKey& private_key) const {
    const unsigned char* data_pointer = private_key.data();
    RSA* rsa = d2i_RSAPrivateKey(nullptr, &data_pointer, static_cast<long>(private_key.size()));
    if (nullptr == rsa) {
        return KeyGeneratorError::KEY_DERIVATION_FAILED;
    }
    auto cleanup_rsa = gsl::finally([rsa]() {
        RSA_free(rsa);
    });

    OUTCOME_TRY(auto public_bytes, encodeKeyDer(rsa, i2d_RSA_PUBKEY));

    return std::move(public_bytes);
}

outcome::result<std::shared_ptr<RSA>> rsaFromPrivateKey(const PrivateKey& private_key) {
    const unsigned char* data_pointer = private_key.data();
    std::shared_ptr<RSA> rsa{
        d2i_RSAPrivateKey(nullptr, &data_pointer, static_cast<long>(private_key.size())),
        RSA_free};
    if (nullptr == rsa) {
        return KeyValidatorError::INVALID_PRIVATE_KEY;
    }
    return rsa;
}

outcome::result<Signature> RsaProviderImpl::sign(gsl::span<const uint8_t> message,
                                                 const PrivateKey& private_key) const {
    OUTCOME_TRY(auto rsa, rsaFromPrivateKey(private_key));
    OUTCOME_TRY(auto digest, sha256(message));
    Signature signature(RSA_size(rsa.get()));
    unsigned int signature_size = 0;
    if (1
        != RSA_sign(NID_sha256,
                    digest.data(),
                    digest.size(),
                    signature.data(),
                    &signature_size,
                    rsa.get())) {
        return CryptoProviderError::SIGNATURE_GENERATION_FAILED;
    }

    return signature;
}

outcome::result<bool> RsaProviderImpl::verify(gsl::span<const uint8_t> message,
                                              const Signature& signature,
                                              const PublicKey& public_key) const {
    OUTCOME_TRY(auto x509_key, RsaProviderImpl::getPublicKeyFromBytes(public_key));
    EVP_PKEY* key = X509_PUBKEY_get0(x509_key.get());
    std::unique_ptr<RSA, void (*)(RSA*)> rsa{EVP_PKEY_get1_RSA(key), RSA_free};
    OUTCOME_TRY(auto digest, sha256(message));
    int result = RSA_verify(NID_sha256,
                            digest.data(),
                            digest.size(),
                            signature.data(),
                            signature.size(),
                            rsa.get());
    return 1 == result;
}

outcome::result<std::shared_ptr<X509_PUBKEY>> RsaProviderImpl::getPublicKeyFromBytes(
    const PublicKey& input_key) {
    const uint8_t* bytes = input_key.data();
    std::shared_ptr<X509_PUBKEY> key{X509_PUBKEY_new(), X509_PUBKEY_free};
    X509_PUBKEY* key_ptr = key.get();
    if (d2i_X509_PUBKEY(&key_ptr, &bytes, static_cast<long>(input_key.size())) == nullptr) {
        return KeyValidatorError::INVALID_PUBLIC_KEY;
    }
    return key;
}

}  // namespace cubelibp2p::crypto::rsa
