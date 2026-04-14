// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include <iostream>
#include <fstream>
#include <string>
#include <chrono>

#include <boost/test/unit_test.hpp>

#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_utils/test_utils.h"
#include "include/cubenet/common/const_define.h"
#include "src/crypto/mycrypto.h"

using namespace std;
using namespace cubenet;
BOOST_AUTO_TEST_SUITE(CryptoTests)

BOOST_AUTO_TEST_CASE(CryptoTestsDigest) {
    CUBE_LOG_DEBUG("run case begin CryptoTestsDigest");

    std::cout << "run case begin CryptoTestsDigest" << std::endl;

    auto callback = []() -> bool {
        mycrypto::Keypair temp_keypair;
        std::string temp_key_passwd = "123abc";
        std::string temp_private_key_file = "../certs/tt/ca.key";

        auto temp_key_operator = mycrypto::Utils::GetKeyOperator();
        auto ms = temp_key_operator->Load(temp_private_key_file, temp_key_passwd, temp_keypair);
        auto result = ms.ok();
        if (!result) {
            CUBE_LOG_ERROR("load private_key_file: %s failed", temp_private_key_file.c_str());
            BOOST_CHECK(false);
            return false;
        }
        return true;

        // EVP_PKEY_RSA:: [KeyType::KEY_RSA2048_PKCS8]
        // EVP_PKEY_EC:: [KeyType::KEY_ECCK1_PKCS8, KeyType::KEY_ECCR1_PKCS8, KeyType::KEY_SM2_PKCS8]
        bytes temp_pubkey_with_type;
        bytes temp_prikey_with_type;
        temp_keypair.GetPublicKey(temp_pubkey_with_type);
        temp_keypair.GetPrivateKey(temp_prikey_with_type);

        bytes temp_pubkey{temp_pubkey_with_type.begin()+2, temp_pubkey_with_type.end()};
        bytes temp_prikey{temp_prikey_with_type.begin()+2, temp_prikey_with_type.end()};

        CUBE_LOG_INFO("load private_key_file:%s ok, pubkey:%s", temp_private_key_file.c_str(),
                      HexEncode(std::string(temp_pubkey.begin(), temp_pubkey.end())).c_str());

        std::string hex_final_pubkey;
        auto keypair_type = temp_keypair.type_;
        if (keypair_type == mycrypto::KeyType::KEY_RSA2048_PKCS8) {
            // EVP_PKEY_RSA
            hex_final_pubkey = std::string("1023") + HexEncode(std::string(temp_pubkey.begin(), temp_pubkey.end()));
        } else if ((keypair_type == mycrypto::KeyType::KEY_ECCK1_PKCS8)
            || (keypair_type == mycrypto::KeyType::KEY_ECCR1_PKCS8)
            || (keypair_type == mycrypto::KeyType::KEY_SM2_PKCS8)) {
            // EVP_PKEY_EC
            hex_final_pubkey = std::string("1003") + HexEncode(std::string(temp_pubkey.begin(), temp_pubkey.end()));
        } else {
            CUBE_LOG_ERROR("load private_key_file: %s failed, key type:%u not supported", temp_private_key_file.c_str(),
                           uint32_t(keypair_type));
            BOOST_CHECK(false);
            return false;
        }

        //std::cout << "hex_final_pubkey:" << hex_final_pubkey<< std::endl;
        std::string final_pubkey = HexDecode(hex_final_pubkey);
        auto temp_nid_str = mycrypto::Digester::Digest(final_pubkey).asString();
        auto temp_nid_str2 = mycrypto::Digester::Digest(std::string(temp_pubkey.begin(), temp_pubkey.end())).asString();
        BOOST_CHECK(temp_nid_str.size() == 32);
        BOOST_CHECK(temp_nid_str2.size() == 32);

        //auto start = std::chrono::high_resolution_clock::now();
        //uint32_t i = 0;
        //std::cout << "will run 50000 times callback, just wait..." << std::endl;
        //for (; i < 50000; ++i) {
        //    mycrypto::Digester::Digest(final_pubkey).asString();
        //    mycrypto::Digester::Digest(std::string(temp_pubkey.begin(), temp_pubkey.end())).asString();
        //}
        //auto end = std::chrono::high_resolution_clock::now();
        //auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        //std::cout << "run " << i << " times callback takes " << duration.count() / 1000.0 << " millionseconds" << std::endl;

        return true;
    };

    auto start = std::chrono::high_resolution_clock::now();
    uint32_t i = 0;
    std::cout << "will run 5000 times callback, just wait..." << std::endl;

    for (; i < 5000; ++i) {
    //for (; i < 1; ++i) {
        callback();
    }

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    std::cout << "run " << i << " times callback takes " << duration.count() / 1000.0 << " millionseconds" << std::endl;






    CUBE_LOG_DEBUG("run case end SnappyCompressTest");

    std::cout << "run case end CryptoTestsDigest" << std::endl;
}



BOOST_AUTO_TEST_SUITE_END()
