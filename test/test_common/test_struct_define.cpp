// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <iostream>
#include <string>

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>

#include "include/cubenet/common/struct_define.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

BOOST_AUTO_TEST_SUITE(StructDefineTests)

BOOST_AUTO_TEST_CASE(StructDefineTestsKadKey) {

    CUBE_LOG_DEBUG("run case begin StructDefineTestsKadKey");

    std::cout << "run case begin StructDefineTestsKadKey" << std::endl;


    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_.xnetwork_id_ = 1;
    std::string nid(32, 'a');
    std::copy(nid.begin(), nid.end(), kadkey->nid_.nid_);

    BOOST_CHECK(!kadkey->Get().empty());
    BOOST_CHECK(!kadkey->GetKadKeyPrefix().empty());
    BOOST_CHECK(!kadkey->GetNid().empty());
    BOOST_CHECK(kadkey->Get() == kadkey->ToString());
    auto xid = kadkey->Get();

    auto kadkey2 = std::make_shared<KadKey>();
    BOOST_CHECK(kadkey2->FromString(xid));
    BOOST_CHECK(kadkey2->Get() == xid);
    BOOST_CHECK(kadkey2->Get() == kadkey->Get());
    BOOST_CHECK(!kadkey->IsBroadcastAddr());


    auto kadkey3 = std::make_shared<KadKey>();
    kadkey3->xprefix_.xnetwork_id_ = 2;
    BOOST_CHECK(kadkey3->IsBroadcastAddr());

    std::cout << "run case end StructDefineTestsKadKey" << std::endl;

    CUBE_LOG_DEBUG("run case end StructDefineTestsKadKey");
}

BOOST_AUTO_TEST_CASE(StructDefineTestsNGNode) {

    CUBE_LOG_DEBUG("run case begin StructDefineTestsNGNode");

    std::cout << "run case begin StructDefineTestsNGNode" << std::endl;

    auto ngnode = std::make_shared<NGNode>();
    ngnode->id_ = "someid";
    ngnode->addr_ = "someaddr";
    ngnode->out_degree_ = 10;
    ngnode->in_degree_ = 20;

    boost::property_tree::ptree root;
    ngnode->ToJson(root);
    auto id = root.get<std::string>("id");
    BOOST_CHECK(id == "someid");
    auto str = ngnode->ToJsonString();
    BOOST_CHECK(!str.empty());


    auto ngnode2 = std::make_shared<NGNode>();
    ngnode2->FromJson(root);
    BOOST_CHECK(ngnode->id_ == ngnode2->id_);
    BOOST_CHECK(ngnode->out_degree_  == ngnode2->out_degree_);
    auto str2 = ngnode2->ToJsonString();
    BOOST_CHECK(str == str2);

    auto ngnode3 = std::make_shared<NGNode>("someid", "someaddr", 10, 20);
    BOOST_CHECK(ngnode3->id_ == "someid");

    std::cout << "run case end StructDefineTestsNGNode" << std::endl;

    CUBE_LOG_DEBUG("run case end StructDefineTestsNGNode");
}

BOOST_AUTO_TEST_CASE(StructDefineTestsNGEdge) {

    CUBE_LOG_DEBUG("run case begin StructDefineTestsNGEdge");

    std::cout << "run case begin StructDefineTestsNGEdge" << std::endl;

    auto ngnode = std::make_shared<NGEdge>();
    ngnode->id_ = "someid";
    ngnode->src_ = "somesrc";
    ngnode->dst_ = "somedst";
    ngnode->rtt_ = 1.0;
    ngnode->srtt_ = 1.1;

    boost::property_tree::ptree root;
    ngnode->ToJson(root);
    auto id = root.get<std::string>("id");
    BOOST_CHECK(id == "someid");
    auto str = ngnode->ToJsonString();
    BOOST_CHECK(!str.empty());


    auto ngnode2 = std::make_shared<NGEdge>();
    ngnode2->FromJson(root);
    BOOST_CHECK(ngnode->id_ == ngnode2->id_);
    BOOST_CHECK(ngnode->src_ == ngnode2->src_);
    auto str2 = ngnode2->ToJsonString();
    BOOST_CHECK(str == str2);

    auto ngnode3 = std::make_shared<NGEdge>("someid", "somesrc", "somedst", 1.0, 2.0);
    BOOST_CHECK(ngnode3->id_ == "someid");

    std::cout << "run case end StructDefineTestsNGEdge" << std::endl;

    CUBE_LOG_DEBUG("run case end StructDefineTestsNGEdge");
}

BOOST_AUTO_TEST_SUITE_END()
