// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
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

BOOST_AUTO_TEST_SUITE(RoutingSignatureTests)

// Test ComputeEdgeHash function
BOOST_AUTO_TEST_CASE(TestComputeEdgeHash) {
    CUBE_LOG_DEBUG("run case begin TestComputeEdgeHash");
    std::cout << "run case begin TestComputeEdgeHash" << std::endl;

    // Test basic hash computation
    std::string node_a = "node_a_xid_12345678";
    std::string node_b = "node_b_xid_87654321";
    float weight = 1.5f;
    float rtt = 100.0f;
    uint64_t timestamp = 1234567890;

    bytes hash1 = ComputeEdgeHash(node_a, node_b, weight, rtt, timestamp);
    BOOST_CHECK(!hash1.empty());
    BOOST_CHECK(hash1.size() == 32);  // SHA256 produces 32 bytes

    // Same inputs should produce same hash
    bytes hash2 = ComputeEdgeHash(node_a, node_b, weight, rtt, timestamp);
    BOOST_CHECK(hash1 == hash2);

    // Different inputs should produce different hash
    bytes hash3 = ComputeEdgeHash(node_b, node_a, weight, rtt, timestamp);  // swapped nodes
    BOOST_CHECK(hash1 != hash3);

    bytes hash4 = ComputeEdgeHash(node_a, node_b, weight + 0.1f, rtt, timestamp);  // different weight
    BOOST_CHECK(hash1 != hash4);

    bytes hash5 = ComputeEdgeHash(node_a, node_b, weight, rtt, timestamp + 1);  // different timestamp
    BOOST_CHECK(hash1 != hash5);

    std::cout << "run case end TestComputeEdgeHash" << std::endl;
    CUBE_LOG_DEBUG("run case end TestComputeEdgeHash");
}

// Test SignEdge and VerifyEdgeSignature functions
BOOST_AUTO_TEST_CASE(TestEdgeSignature) {
    CUBE_LOG_DEBUG("run case begin TestEdgeSignature");
    std::cout << "run case begin TestEdgeSignature" << std::endl;

    // Load keypair from file
    mycrypto::Keypair keypair;
    std::string key_passwd = "123abc";
    std::string private_key_file = "certs/tt/ca.key";

    auto key_operator = mycrypto::Utils::GetKeyOperator();
    auto ms = key_operator->Load(private_key_file, key_passwd, keypair);
    if (!ms.ok()) {
        CUBE_LOG_ERROR("load private_key_file: %s failed", private_key_file.c_str());
        std::cout << "SKIP: Could not load keypair from " << private_key_file << std::endl;
        return;
    }

    // Get public key (with type prefix for verification)
    bytes pubkey_with_type;
    keypair.GetPublicKey(pubkey_with_type);
    // Use the full public key including type prefix for verification
    std::string pubkey(pubkey_with_type.begin(), pubkey_with_type.end());

    // Test edge signing
    std::string node_a = "node_a_xid_12345678";
    std::string node_b = "node_b_xid_87654321";
    float weight = 1.5f;
    float rtt = 100.0f;
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    // Sign the edge
    bytes signature;
    bool sign_result = SignEdge(keypair, node_a, node_b, weight, rtt, timestamp, signature);
    BOOST_CHECK(sign_result);
    BOOST_CHECK(!signature.empty());

    std::cout << "Signature size: " << signature.size() << " bytes" << std::endl;
    std::cout << "Pubkey size: " << pubkey.size() << " bytes" << std::endl;

    // Verify the signature with correct data
    bool verify_result = VerifyEdgeSignature(pubkey, node_a, node_b, weight, rtt, timestamp, signature);
    BOOST_CHECK(verify_result);

    // Verify should fail with wrong node_a
    bool verify_wrong_node_a = VerifyEdgeSignature(pubkey, "wrong_node_a", node_b, weight, rtt, timestamp, signature);
    BOOST_CHECK(!verify_wrong_node_a);

    // Verify should fail with wrong node_b
    bool verify_wrong_node_b = VerifyEdgeSignature(pubkey, node_a, "wrong_node_b", weight, rtt, timestamp, signature);
    BOOST_CHECK(!verify_wrong_node_b);

    // Verify should fail with wrong weight
    bool verify_wrong_weight = VerifyEdgeSignature(pubkey, node_a, node_b, weight + 1.0f, rtt, timestamp, signature);
    BOOST_CHECK(!verify_wrong_weight);

    // Verify should fail with wrong rtt
    bool verify_wrong_rtt = VerifyEdgeSignature(pubkey, node_a, node_b, weight, rtt + 50.0f, timestamp, signature);
    BOOST_CHECK(!verify_wrong_rtt);

    // Verify should fail with wrong timestamp
    bool verify_wrong_timestamp = VerifyEdgeSignature(pubkey, node_a, node_b, weight, rtt, timestamp + 1000, signature);
    BOOST_CHECK(!verify_wrong_timestamp);

    // Verify should fail with wrong pubkey
    bool verify_wrong_pubkey = VerifyEdgeSignature("wrong_pubkey", node_a, node_b, weight, rtt, timestamp, signature);
    BOOST_CHECK(!verify_wrong_pubkey);

    // Verify should fail with corrupted signature
    bytes corrupted_signature = signature;
    if (!corrupted_signature.empty()) {
        corrupted_signature[0] ^= 0xFF;  // Flip bits in first byte
    }
    bool verify_corrupted = VerifyEdgeSignature(pubkey, node_a, node_b, weight, rtt, timestamp, corrupted_signature);
    BOOST_CHECK(!verify_corrupted);

    std::cout << "run case end TestEdgeSignature" << std::endl;
    CUBE_LOG_DEBUG("run case end TestEdgeSignature");
}

// Test SignEndpoint and VerifyEndpointSignature functions
BOOST_AUTO_TEST_CASE(TestEndpointSignature) {
    CUBE_LOG_DEBUG("run case begin TestEndpointSignature");
    std::cout << "run case begin TestEndpointSignature" << std::endl;

    // Load keypair from file
    mycrypto::Keypair keypair;
    std::string key_passwd = "123abc";
    std::string private_key_file = "certs/tt/ca.key";

    auto key_operator = mycrypto::Utils::GetKeyOperator();
    auto ms = key_operator->Load(private_key_file, key_passwd, keypair);
    if (!ms.ok()) {
        CUBE_LOG_ERROR("load private_key_file: %s failed", private_key_file.c_str());
        std::cout << "SKIP: Could not load keypair from " << private_key_file << std::endl;
        return;
    }

    // Get public key (with type prefix for verification)
    bytes pubkey_with_type;
    keypair.GetPublicKey(pubkey_with_type);
    // Use the full public key including type prefix for verification
    std::string pubkey(pubkey_with_type.begin(), pubkey_with_type.end());

    // Test endpoint signing
    std::string ip = "192.168.1.1";
    uint32_t port = 8080;
    uint32_t protocol = 1;  // kTLS
    uint32_t address_type = 0;  // kIPV4
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    // Sign the endpoint
    bytes signature;
    bool sign_result = SignEndpoint(keypair, ip, port, protocol, address_type, timestamp, signature);
    BOOST_CHECK(sign_result);
    BOOST_CHECK(!signature.empty());

    std::cout << "Endpoint signature size: " << signature.size() << " bytes" << std::endl;

    // Verify the signature with correct data
    bool verify_result = VerifyEndpointSignature(pubkey, ip, port, protocol, address_type, timestamp, signature);
    BOOST_CHECK(verify_result);

    // Verify should fail with wrong ip
    bool verify_wrong_ip = VerifyEndpointSignature(pubkey, "10.0.0.1", port, protocol, address_type, timestamp, signature);
    BOOST_CHECK(!verify_wrong_ip);

    // Verify should fail with wrong port
    bool verify_wrong_port = VerifyEndpointSignature(pubkey, ip, port + 1, protocol, address_type, timestamp, signature);
    BOOST_CHECK(!verify_wrong_port);

    // Verify should fail with wrong protocol
    bool verify_wrong_protocol = VerifyEndpointSignature(pubkey, ip, port, protocol + 1, address_type, timestamp, signature);
    BOOST_CHECK(!verify_wrong_protocol);

    // Verify should fail with wrong address_type
    bool verify_wrong_addr_type = VerifyEndpointSignature(pubkey, ip, port, protocol, address_type + 1, timestamp, signature);
    BOOST_CHECK(!verify_wrong_addr_type);

    // Verify should fail with wrong timestamp
    bool verify_wrong_timestamp = VerifyEndpointSignature(pubkey, ip, port, protocol, address_type, timestamp + 1000, signature);
    BOOST_CHECK(!verify_wrong_timestamp);

    // Verify should fail with wrong pubkey
    bool verify_wrong_pubkey = VerifyEndpointSignature("wrong_pubkey", ip, port, protocol, address_type, timestamp, signature);
    BOOST_CHECK(!verify_wrong_pubkey);

    // Verify should fail with corrupted signature
    bytes corrupted_signature = signature;
    if (!corrupted_signature.empty()) {
        corrupted_signature[0] ^= 0xFF;  // Flip bits in first byte
    }
    bool verify_corrupted = VerifyEndpointSignature(pubkey, ip, port, protocol, address_type, timestamp, corrupted_signature);
    BOOST_CHECK(!verify_corrupted);

    std::cout << "run case end TestEndpointSignature" << std::endl;
    CUBE_LOG_DEBUG("run case end TestEndpointSignature");
}

// Test edge signature with different keypairs (from_node and to_node)
BOOST_AUTO_TEST_CASE(TestDualEdgeSignature) {
    CUBE_LOG_DEBUG("run case begin TestDualEdgeSignature");
    std::cout << "run case begin TestDualEdgeSignature" << std::endl;

    // Load keypair from file (using same keypair for both nodes in this test)
    mycrypto::Keypair keypair;
    std::string key_passwd = "123abc";
    std::string private_key_file = "certs/tt/ca.key";

    auto key_operator = mycrypto::Utils::GetKeyOperator();
    auto ms = key_operator->Load(private_key_file, key_passwd, keypair);
    if (!ms.ok()) {
        CUBE_LOG_ERROR("load private_key_file: %s failed", private_key_file.c_str());
        std::cout << "SKIP: Could not load keypair from " << private_key_file << std::endl;
        return;
    }

    // Get public key (with type prefix for verification)
    bytes pubkey_with_type;
    keypair.GetPublicKey(pubkey_with_type);
    std::string pubkey(pubkey_with_type.begin(), pubkey_with_type.end());

    // Test dual-signature scenario (both from_node and to_node sign the edge)
    std::string from_node = "from_node_xid_abcdef";
    std::string to_node = "to_node_xid_123456";
    float weight = 2.5f;
    float rtt = 200.0f;
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    // from_node signs the edge
    bytes from_node_sig;
    bool sign_from = SignEdge(keypair, from_node, to_node, weight, rtt, timestamp, from_node_sig);
    BOOST_CHECK(sign_from);

    // to_node signs the edge
    bytes to_node_sig;
    bool sign_to = SignEdge(keypair, to_node, from_node, weight, rtt, timestamp, to_node_sig);
    BOOST_CHECK(sign_to);

    // Note: In dual-confirmation, both nodes sign the same edge data
    // The signature is over hash(from_node || to_node || weight || rtt || timestamp)
    // So both signatures should be different because the node order is different
    // But for verification, we need to verify with the correct node order

    // Verify from_node_sig (signed with from_node as first parameter)
    bool verify_from = VerifyEdgeSignature(pubkey, from_node, to_node, weight, rtt, timestamp, from_node_sig);
    BOOST_CHECK(verify_from);

    // Verify to_node_sig (signed with to_node as first parameter)
    bool verify_to = VerifyEdgeSignature(pubkey, to_node, from_node, weight, rtt, timestamp, to_node_sig);
    BOOST_CHECK(verify_to);

    // Cross verification should fail (from_node_sig should not verify with swapped nodes)
    bool verify_cross = VerifyEdgeSignature(pubkey, to_node, from_node, weight, rtt, timestamp, from_node_sig);
    BOOST_CHECK(!verify_cross);

    std::cout << "run case end TestDualEdgeSignature" << std::endl;
    CUBE_LOG_DEBUG("run case end TestDualEdgeSignature");
}

// Test signature replay attack prevention (timestamp validation)
BOOST_AUTO_TEST_CASE(TestSignatureTimestampValidation) {
    CUBE_LOG_DEBUG("run case begin TestSignatureTimestampValidation");
    std::cout << "run case begin TestSignatureTimestampValidation" << std::endl;

    // Load keypair from file
    mycrypto::Keypair keypair;
    std::string key_passwd = "123abc";
    std::string private_key_file = "certs/tt/ca.key";

    auto key_operator = mycrypto::Utils::GetKeyOperator();
    auto ms = key_operator->Load(private_key_file, key_passwd, keypair);
    if (!ms.ok()) {
        CUBE_LOG_ERROR("load private_key_file: %s failed", private_key_file.c_str());
        std::cout << "SKIP: Could not load keypair from " << private_key_file << std::endl;
        return;
    }

    // Get public key (with type prefix for verification)
    bytes pubkey_with_type;
    keypair.GetPublicKey(pubkey_with_type);
    std::string pubkey(pubkey_with_type.begin(), pubkey_with_type.end());

    // Test with current timestamp (should be valid)
    std::string node_a = "node_a_xid";
    std::string node_b = "node_b_xid";
    float weight = 1.0f;
    float rtt = 50.0f;
    uint64_t current_time = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    bytes signature_current;
    bool sign_current = SignEdge(keypair, node_a, node_b, weight, rtt, current_time, signature_current);
    BOOST_CHECK(sign_current);

    bool verify_current = VerifyEdgeSignature(pubkey, node_a, node_b, weight, rtt, current_time, signature_current);
    BOOST_CHECK(verify_current);

    // Test with old timestamp (6 minutes ago, beyond 5-minute max age)
    // Note: The actual timestamp validation is done in the calling code (CubemliaTable),
    // not in VerifyEdgeSignature itself. This test verifies that the signature function
    // correctly includes the timestamp in the signed data.
    uint64_t old_timestamp = current_time - (6 * 60 * 1000);  // 6 minutes ago
    bytes signature_old;
    bool sign_old = SignEdge(keypair, node_a, node_b, weight, rtt, old_timestamp, signature_old);
    BOOST_CHECK(sign_old);

    // The signature should still verify cryptographically
    // (the timestamp validation is done separately in the application layer)
    bool verify_old = VerifyEdgeSignature(pubkey, node_a, node_b, weight, rtt, old_timestamp, signature_old);
    BOOST_CHECK(verify_old);

    // But signatures with different timestamps should be different
    BOOST_CHECK(signature_current != signature_old);

    std::cout << "run case end TestSignatureTimestampValidation" << std::endl;
    CUBE_LOG_DEBUG("run case end TestSignatureTimestampValidation");
}

// Test empty and invalid inputs
BOOST_AUTO_TEST_CASE(TestSignatureInvalidInputs) {
    CUBE_LOG_DEBUG("run case begin TestSignatureInvalidInputs");
    std::cout << "run case begin TestSignatureInvalidInputs" << std::endl;

    // Test ComputeEdgeHash with empty inputs
    bytes hash_empty = ComputeEdgeHash("", "", 0.0f, 0.0f, 0);
    BOOST_CHECK(!hash_empty.empty());
    BOOST_CHECK(hash_empty.size() == 32);

    // Test VerifyEdgeSignature with empty pubkey
    bytes empty_sig;
    bool verify_empty_pubkey = VerifyEdgeSignature("", "node_a", "node_b", 1.0f, 100.0f, 12345, empty_sig);
    BOOST_CHECK(!verify_empty_pubkey);

    // Test VerifyEdgeSignature with empty signature
    bool verify_empty_sig = VerifyEdgeSignature("some_pubkey", "node_a", "node_b", 1.0f, 100.0f, 12345, empty_sig);
    BOOST_CHECK(!verify_empty_sig);

    // Test VerifyEndpointSignature with empty inputs
    bool verify_empty_endpoint = VerifyEndpointSignature("", "127.0.0.1", 8080, 1, 0, 12345, empty_sig);
    BOOST_CHECK(!verify_empty_endpoint);

    std::cout << "run case end TestSignatureInvalidInputs" << std::endl;
    CUBE_LOG_DEBUG("run case end TestSignatureInvalidInputs");
}

// Test SafeParseFloat function
BOOST_AUTO_TEST_CASE(TestSafeParseFloat) {
    CUBE_LOG_DEBUG("run case begin TestSafeParseFloat");
    std::cout << "run case begin TestSafeParseFloat" << std::endl;

    float result = 0.0f;

    // Valid float strings
    BOOST_CHECK(SafeParseFloat("1.5", result));
    BOOST_CHECK_CLOSE(result, 1.5f, 0.001f);

    BOOST_CHECK(SafeParseFloat("0.0", result));
    BOOST_CHECK_CLOSE(result, 0.0f, 0.001f);

    BOOST_CHECK(SafeParseFloat("-3.14", result));
    BOOST_CHECK_CLOSE(result, -3.14f, 0.001f);

    BOOST_CHECK(SafeParseFloat("100", result));
    BOOST_CHECK_CLOSE(result, 100.0f, 0.001f);

    // Invalid float strings
    BOOST_CHECK(!SafeParseFloat("abc", result));
    BOOST_CHECK(!SafeParseFloat("", result));
    BOOST_CHECK(!SafeParseFloat("1.2.3", result));

    std::cout << "run case end TestSafeParseFloat" << std::endl;
    CUBE_LOG_DEBUG("run case end TestSafeParseFloat");
}

BOOST_AUTO_TEST_SUITE_END()
