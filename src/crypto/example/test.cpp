// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#define BOOST_TEST_MODULE test_boost_ut // test module name
#define BOOST_TEST_NO_MAIN

#include <memory>
#include <string>
#include <vector>
#include <iostream>

#include <boost/test/unit_test.hpp>

#include "include/cubenet/common/type_define.h"
#include "src/crypto/mycrypto.h"
#include "src/crypto/impl/local/pkcs8_key_operator.h"
#include "src/crypto/impl/algo_registry.h"
#include "src/crypto/impl/local/ossl_aes_gcm_cipher_v1.h"


// using namespace cubenet::mycrypto;   // NOLINT(readability/namespace)

BOOST_AUTO_TEST_SUITE(MyTests);


// uint32_t BytesToUInt32(const uint8_t* data) {
//    uint32_t n = 0;
//    for (size_t i = 0; i < sizeof(uint32_t); ++i) {
//        n <<= 8;
//        n |= data[i];
//    }
//    return n;
//}
//
// uint16_t BytesToUInt16(const uint8_t* data) {
//    uint16_t n = 0;
//    for (size_t i = 0; i < sizeof(uint16_t); ++i) {
//        n <<= 8;
//        n |= data[i];
//    }
//    return n;
//}


// BOOST_AUTO_TEST_CASE(ossl_rsa_envelope_sgx_one_adapt) {
//
//    bytes ciphertext = fromHex("0110b74a1ec5c1914f865dbe566f22f2a312d89d87a97d62146c23e12f537410476c78ef7d5892a226b31474bf11c14552a152516ab8a07f61935b7d43df665b6ca68a4ef9bd7519c838f6d2705e36d547ea9606ba6f8fe081c63a3ea001005da1f001c143f244fd5fca0ab000298dee9d0b66dc795eff285afdd530e591804ad7dfb4b40d47f33af9c10aeff1a71761be11da3a7662289b3ed532437cdd4af52831eda91706b1117c8eb269a6ea19dca2fb8c11f3e38ee104c5c95b6bcb8805f12a4868b719537f98efb5cc9bd1ad7f1a8510aeba145dcb40afcabe02aa9fd1fd2484a5640c8cb5f6796812fce4ecf13eb2617ee06e45c4c6a608c480c6bd74122ea922225bc1ac3d69e2aabc61d923ba1aa03b3d533c803f8415bd542a9aa30b5c1037fbacc2d83b0885faab9c83dd811748cbd3e89fe4ae9ddf6a892c260de9e11809dd9248cd823ec4946103ebe88d5a0bf3655ed751fe358755e6f2ede5c1190d3e5771b64cc3732f6be10f71af7cd1207ebaf018751b00459899b1e8fcb5268d1757719c51c6573048c1b0b8de7b16c4cf9a7b37ebfe98b674aee3c60854088cc51542030199fe3e6cfb6a476ac31915ecd945464599a4656e4e7e30563ea5a2397c666dbe58db943b5e16ca4be61747fd5cf6289c745f74b86bf37f9408b84aa7645b26656dabd43992fd913e75a503221215a61a67efcd7bbe2acedabe4d4faf0e89c9e098a377366917d127599eb27696db3fb923c93c76096804f62aa3");
//    {
//        KeyOperatorPtr key_op = Utils::GetKeyOperator();
//        Keypair keypair;
//        Status ms;
//        ms = key_op->Load("/tmp/test_seal_privkey.pem", "", keypair);
//        BOOST_REQUIRE(ms.ok());
//
//        EnvelopeBasePtr envelope = Utils::CreateEnvelopeByAlgo(AlgoId::ENVELOPE_RSA_LOCAL_SGX);
//        BOOST_REQUIRE(envelope != nullptr);
//        ms = envelope->SetPrivkey(keypair);
//        BOOST_REQUIRE(ms.ok());
//
//        bytes plaintext_decrypted;
//        ms = envelope->EnvelopeOpen(ciphertext, bytes(), plaintext_decrypted);
//        BOOST_REQUIRE(ms.ok());
//
//        printf("plaintext_decrypted: %s\n", toHex(plaintext_decrypted).c_str());
//    }
//}


BOOST_AUTO_TEST_SUITE_END()
