// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <unistd.h>

#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/admin/cube_alarm.h"
#include "include/cubenet/http_proxy/cube_http_utils.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_p2p_network_impl/ut_p2p_network_impl.h"
#include "test/test_utils/test_utils.h"

using namespace cubenet;

BOOST_AUTO_TEST_SUITE(CubeAlarmTests)

BOOST_AUTO_TEST_CASE(CubeAlarmTestsAlarmInfoItem) {

    CUBE_LOG_DEBUG("run case begin CubeAlarmTestsAlarmInfoItem");

    std::cout << "run case begin CubeAlarmTestsAlarmInfoItem" << std::endl;

    AlarmInfoItem ainfo1;
    AlarmInfoItem ainfo2("action", "alarm_info");
    BOOST_CHECK(ainfo2.action_ == "action");

    {
        auto ainfo3 = std::make_shared<AlarmInfoItem>();
        BOOST_CHECK(ainfo3);
    }

    std::cout << "run case end CubeAlarmTestsAlarmInfoItem" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAlarmTestsAlarmInfoItem");
}

BOOST_AUTO_TEST_CASE(CubeAlarmTestsFirewall) {

    CUBE_LOG_DEBUG("run case begin CubeAlarmTestsFirewall");

    std::cout << "run case begin CubeAlarmTestsFirewall" << std::endl;

    CubeFirewall fw;
    auto nidtable1 = std::make_shared<NidTables>();
    BOOST_CHECK(fw.AddNodeTables("nid1", nidtable1));
    BOOST_CHECK(fw.AddNodeTables("nid2", nidtable1));
    BOOST_CHECK(!fw.AddNodeTables("nid2", nidtable1));

    BOOST_CHECK(fw.RemoveTables("nid2"));
    BOOST_CHECK(!fw.RemoveTables("nid3"));

    BOOST_CHECK(!fw.QueryNodeTables("nid3"));
    BOOST_CHECK(fw.QueryNodeTables("nid1"));

    {
        auto fw2 = std::make_shared<CubeFirewall>();
        BOOST_CHECK(fw2);
        auto nidtable1 = std::make_shared<NidTables>();
        BOOST_CHECK(fw2->AddNodeTables("nid1", nidtable1));
    }

    std::cout << "run case end CubeAlarmTestsFirewall" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAlarmTestsFirewall");
}

BOOST_AUTO_TEST_CASE(CubeAlarmTestsNidTables) {

    CUBE_LOG_DEBUG("run case begin CubeAlarmTestsNidTables");

    std::cout << "run case begin CubeAlarmTestsNidTables" << std::endl;

    auto nt = std::make_shared<NidTables>();

    NidTablesRule rule1;
    rule1.line_num_ = 1;
    rule1.src_ip_ = "srcip1";
    rule1.src_nid_ = "srcnid1";
    rule1.src_port_ = 100;
    rule1.dst_ip_ = "127.0.0.1";
    rule1.dst_nid_ = "dstnid1";
    rule1.dst_port_ = 101;

    NidTablesRule rule2;
    rule2.line_num_ = 2;
    rule2.src_ip_ = "srcip2";
    rule2.src_nid_ = "srcnid2";
    rule2.src_port_ = 100;
    rule2.dst_ip_ = "127.0.0.1";
    rule2.dst_nid_ = "dstnid2";
    rule2.dst_port_ = 101;

    NidTablesRule rule3 = rule2;

    NidTablesRule rule4;
    rule4.line_num_ = 4;
    rule4.src_ip_ = "srcip4";
    rule4.src_nid_ = "srcnid4";
    rule4.src_port_ = 100;
    rule4.dst_ip_ = "127.0.0.1";
    rule4.dst_nid_ = "dstnid4";
    rule4.dst_port_ = 101;
    rule4.direction_ = kOUTPUT;

    BOOST_CHECK(nt->AddRule(rule1));
    BOOST_CHECK(nt->AddRule(rule2));
    BOOST_CHECK(!nt->AddRule(rule3));
    BOOST_CHECK(!nt->InsertRule(rule2, 100));
    BOOST_CHECK(nt->InsertRule(rule4, 1));

    rule4.dst_port_ = 102;
    BOOST_CHECK(!nt->UpdateRule(rule4, 200));
    BOOST_CHECK(nt->UpdateRule(rule4, 1));

    BOOST_CHECK(!nt->RemoveRule(100));
    BOOST_CHECK(nt->RemoveRule(1));
    rule4.dst_port_ = 101;
    BOOST_CHECK(nt->UpdateRule(rule4, 1));
    nt->PrintRules();

    NidTablesRule rule5;
    BOOST_CHECK(nt->MatchInputRule(rule5, "srcnid1"));
    BOOST_CHECK(!nt->MatchInputRule(rule5, "srcnid111"));

    NidTablesRule rule6;
    BOOST_CHECK(nt->MatchInputRule(rule6, "srcip1", 100));
    BOOST_CHECK(!nt->MatchInputRule(rule6, "srcip1", 1000));
    BOOST_CHECK(nt->MatchInputRule(rule6, "srcip1", 100, "srcnid1"));
    BOOST_CHECK(!nt->MatchInputRule(rule6, "srcip1", 1000, "srcnid1"));
    BOOST_CHECK(nt->MatchOutputRule(rule6, "dstnid4"));
    BOOST_CHECK(!nt->MatchOutputRule(rule6, "dstnid444"));
    BOOST_CHECK(nt->MatchOutputRule(rule6, "127.0.0.1", 101));
    BOOST_CHECK(!nt->MatchOutputRule(rule6, "127.0.0.1", 1010));
    BOOST_CHECK(nt->MatchOutputRule(rule6, "127.0.0.1", 101, "dstnid4"));
    BOOST_CHECK(!nt->MatchOutputRule(rule6, "127.0.0.1", 101, "dstnid444"));

    BOOST_CHECK(nt->MatchRule(rule6, "srcip4", "srcnid4", 100, "127.0.0.1", "dstnid4", 101,
                              NidTablesDirection::kOUTPUT));
    BOOST_CHECK(!nt->MatchRule(rule6, "srcip44", "srcnid4", 100, "127.0.0.1", "dstnid4", 101,
                               NidTablesDirection::kINPUT));

    std::cout << "run case end CubeAlarmTestsNidTables" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAlarmTestsNidTables");
}

BOOST_AUTO_TEST_CASE(CubeAlarmTestsP2pNodeStat) {

    CUBE_LOG_DEBUG("run case begin CubeAlarmTestsP2pNodeStat");

    std::cout << "run case begin CubeAlarmTestsP2pNodeStat" << std::endl;

    // only for coverage
    {
        auto p2p_node_stat = std::make_shared<P2pNodeStat>();
        BOOST_CHECK(p2p_node_stat);
        p2p_node_stat->UpdateDropRateQueue(2819821092801, true);
    }

    std::cout << "run case end CubeAlarmTestsP2pNodeStat" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAlarmTestsP2pNodeStat");
}

BOOST_AUTO_TEST_SUITE_END()