// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <iostream>
#include <string>

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>

#include "include/cubenet/common/array_helper.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/conversion.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/node_info/node_info.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/routing/routing_utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

BOOST_AUTO_TEST_SUITE(GlobalHostTests)

BOOST_AUTO_TEST_CASE(GlobalHostTests_0) {

    CUBE_LOG_DEBUG("run case begin GlobalHostTests_0");

    std::cout << "run case begin GlobalHostTests_0" << std::endl;
    auto ghost = std::make_shared<GlobalHost>();
    auto kadkey = std::make_shared<KadKey>();

    auto random_nid = RandomString(32);
    std::copy(random_nid.begin(), random_nid.end(), kadkey->nid_.nid_);
    ghost->SetKadKey(kadkey);
    auto private_key_file = RandomString(30);
    auto key_passwd = RandomString(6);
    BOOST_CHECK(random_nid == ghost->GetNid());
    auto kadkey_prefix = ghost->GetKadKeyPrefix();
    BOOST_CHECK(!kadkey_prefix.empty());

    std::cout << "run case end GlobalHostTests_0" << std::endl;

    CUBE_LOG_DEBUG("run case end GlobalHostTests_0");
}

BOOST_AUTO_TEST_CASE(GlobalHostTests_NodeInfo) {
    CUBE_LOG_DEBUG("run case begin GlobalHostTests_NodeInfo");
    std::cout << "run case begin GlobalHostTests_NodeInfo" << std::endl;

    // Test 1: Basic NodeInfo creation and KadKey setup
    auto node_info = std::make_shared<NodeInfo>();
    auto kadkey = std::make_shared<KadKey>();

    auto random_nid = RandomString(32);
    std::copy(random_nid.begin(), random_nid.end(), kadkey->nid_.nid_);
    node_info->SetKadKey(kadkey);

    BOOST_CHECK(node_info->GetNid() == kadkey->GetNid());
    BOOST_CHECK(node_info->GetHexNid() == HexEncode(kadkey->GetNid()));
    BOOST_CHECK(node_info->GetHexShortNid() == HexSubstr(kadkey->GetNid()));
    
    // Test 2: Connection state
    auto s = NodeConnectionState::Connected;
    node_info->SetNodeConnectionState(s);
    BOOST_CHECK(node_info->IsConnected());
    s = NodeConnectionState::Disconnected;
    node_info->SetNodeConnectionState(s);
    BOOST_CHECK(!node_info->IsConnected());
    
    // Test 3: Endpoints
    std::vector<NodeEndPoint> endpoints;
    NodeEndPoint ep1;
    ep1.ip_ = "127.0.0.1";
    ep1.port_ = 9000;
    ep1.protocol_ = 0;
    ep1.address_type_ = 1;
    endpoints.push_back(ep1);
    
    NodeEndPoint ep2;
    ep2.ip_ = "192.168.1.100";
    ep2.port_ = 9001;
    ep2.protocol_ = 1;
    ep2.address_type_ = 2;
    endpoints.push_back(ep2);
    
    node_info->SetEndpoints(endpoints);
    auto retrieved_endpoints = node_info->GetEndpoints();
    BOOST_CHECK_EQUAL(retrieved_endpoints.size(), 2);
    BOOST_CHECK_EQUAL(retrieved_endpoints[0].ip_, "127.0.0.1");
    BOOST_CHECK_EQUAL(retrieved_endpoints[0].port_, 9000);
    BOOST_CHECK_EQUAL(retrieved_endpoints[1].ip_, "192.168.1.100");
    BOOST_CHECK_EQUAL(retrieved_endpoints[1].port_, 9001);
    
    // Test 4: Xid operations
    std::string test_xid = RandomString(32);
    node_info->SetXid(test_xid);
    BOOST_CHECK_EQUAL(node_info->Xid(), test_xid);
    
    // Test 5: Pubkey operations
    std::string test_pubkey = RandomString(64);
    node_info->SetPubkey(test_pubkey);
    BOOST_CHECK_EQUAL(node_info->GetPubkey(), test_pubkey);
    
    // Test 6: RTT and score
    node_info->srtt_ = 100.5f;
    node_info->rtt_ = 150.3f;
    node_info->score_ = 50.0f;
    BOOST_CHECK_EQUAL(node_info->GetSRtt(), 100.5f);
    BOOST_CHECK_EQUAL(node_info->GetRtt(), 150.3f);
    
    // Test 7: Ping count and connect count (atomic operations)
    node_info->ping_cnt_.store(5);
    node_info->connect_count_.store(10);
    BOOST_CHECK_EQUAL(node_info->ping_cnt_.load(), 5);
    BOOST_CHECK_EQUAL(node_info->connect_count_.load(), 10);
    
    // Test 8: ToPrintString methods
    std::string print_str = node_info->ToPrintString();
    BOOST_CHECK(!print_str.empty());
    BOOST_CHECK(print_str.find("node_info:") != std::string::npos);
    
    std::string print_str_short = node_info->ToPrintStringShort();
    BOOST_CHECK(!print_str_short.empty());
    
    // Test 9: Copy constructor
    auto node_info_copy = std::make_shared<NodeInfo>(*node_info);
    BOOST_CHECK_EQUAL(node_info_copy->Xid(), node_info->Xid());
    BOOST_CHECK_EQUAL(node_info_copy->GetPubkey(), node_info->GetPubkey());
    BOOST_CHECK_EQUAL(node_info_copy->GetEndpoints().size(), node_info->GetEndpoints().size());
    
    // Test 10: Assignment operator
    auto node_info_assign = std::make_shared<NodeInfo>();
    *node_info_assign = *node_info;
    BOOST_CHECK_EQUAL(node_info_assign->Xid(), node_info->Xid());
    BOOST_CHECK_EQUAL(node_info_assign->GetPubkey(), node_info->GetPubkey());
    BOOST_CHECK_EQUAL(node_info_assign->GetEndpoints().size(), node_info->GetEndpoints().size());
    
    // Test 11: Comparison operator
    auto node_info2 = std::make_shared<NodeInfo>();
    node_info2->SetXid(test_xid);
    auto node_info3 = std::make_shared<NodeInfo>();
    std::string test_xid2 = RandomString(32);
    node_info3->SetXid(test_xid2);
    
    // Test < operator
    if (test_xid < test_xid2) {
        BOOST_CHECK(*node_info2 < *node_info3);
    } else {
        BOOST_CHECK(*node_info3 < *node_info2);
    }
    
    // Test 12: GetKadKey and GetKadKeyPrefix
    auto retrieved_kadkey = node_info->GetKadKey();
    BOOST_CHECK(retrieved_kadkey != nullptr);
    
    auto kadkey_prefix = node_info->GetKadKeyPrefix();
    BOOST_CHECK(!kadkey_prefix.empty());
    
    node_info->ToPrintString();

    std::cout << "run case end GlobalHostTests_NodeInfo" << std::endl;
    CUBE_LOG_DEBUG("run case end GlobalHostTests_NodeInfo");
}


BOOST_AUTO_TEST_CASE(GlobalHostTests_WeightPath) {
    CUBE_LOG_DEBUG("run case begin GlobalHostTests_WeightPath");
    std::cout << "run case begin GlobalHostTests_WeightPath" << std::endl;

    auto wp = std::make_shared<WeightPath>();
    auto from_node = RandomString(32);
    auto to_node = RandomString(32);
    wp->from_node_ = from_node;
    wp->to_node_ = to_node;

    WeightPath wp2{from_node, to_node, 1.0, 1.0, 3280380280};
    auto wp3 = std::make_shared<WeightPath>(from_node, to_node);
    auto wp4 = std::make_shared<WeightPath>(from_node, to_node, 3280380280);
    auto wp5 = std::make_shared<WeightPath>(from_node, to_node, 1.0, 1.0);
    auto wp6 = std::make_shared<WeightPath>(from_node, to_node, 1.0, 1.0, 3280380280);
    BOOST_CHECK(wp3->from_node_ == wp4->from_node_);

    std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser> wp_set;
    for (uint32_t i = 0; i < 200; ++i) {
        WeightPath wp_item(RandomString(32), RandomString(32), 1.0, 1.0, 4938402803820);
        wp_set.insert(wp_item);
    }

    wp_set.insert(wp2);
    wp_set.insert(*wp);
    wp_set.insert(*wp3);
    wp_set.insert(*wp4);
    wp_set.insert(*wp5);
    WeightPath wp7{wp2};
    wp_set.insert(wp7);

    std::cout << "run case end GlobalHostTests_WeightPath" << std::endl;
    CUBE_LOG_DEBUG("run case end GlobalHostTests_WeightPath");
}


BOOST_AUTO_TEST_SUITE_END()
