// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <unistd.h>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "include/cubenet/transport/connection_selector.h"
#include "test/test_utils/test_utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"


using namespace cubenet;

struct TestConnectionSelectorFixture {
    TestConnectionSelectorFixture() {
    }
public:
    NodeInfoPtr CreateNodeInfo(uint32_t nid_index, float srtt, InOutDegree degree_type) {
        KadKeyPrefix kad_prefix;
        kad_prefix.xgroup_id_ = 0;

        
        auto kad_key = std::make_shared<KadKey>();
        kad_key->xprefix_ = kad_prefix;
        auto nid_bytes = HexDecode(CreateHexNid(nid_index));
        std::copy(nid_bytes.begin(), nid_bytes.end(), kad_key->nid_.nid_);

        auto node_info = std::make_shared<NodeInfo>();
        node_info->SetKadKey(kad_key);
        node_info->SetXid(kad_key->Get());
        node_info->srtt_ = srtt;
        return node_info;
    }
};

BOOST_FIXTURE_TEST_SUITE(ConnectionSelectorTests, TestConnectionSelectorFixture)

BOOST_AUTO_TEST_CASE(TestGetBestOutNodesV0) {
    CUBE_LOG_DEBUG("run case begin TestGetBestOutNodesV0");
    std::vector<NodeInfoPtr> node_list;
    node_list.emplace_back(CreateNodeInfo(1, 1.0, kOutDegree));
    node_list.emplace_back(CreateNodeInfo(2, 2.0, kOutDegree));
    node_list.emplace_back(CreateNodeInfo(3, 3.0, kInDegree));
    std::cout << "node_list.size()="<< node_list.size() << std::endl;
    auto out_list = ConnectionSelector::GetBestOutNodesV0(node_list);
    BOOST_CHECK(node_list == out_list);
    CUBE_LOG_DEBUG("run case end TestGetBestOutNodesV0");
}

BOOST_AUTO_TEST_CASE(TestGetBestOutNodesV1) {
    CUBE_LOG_DEBUG("run case begin TestGetBestOutNodesV1");
    std::vector<NodeInfoPtr> node_list;
    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    node_list.emplace_back(node1);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    node_list.emplace_back(node2);
    auto node3 = CreateNodeInfo(3, 3.0, kInDegree);
    node_list.emplace_back(node3);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    node_list.emplace_back(node4);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    node_list.emplace_back(node5);
    auto out_list = ConnectionSelector::GetBestOutNodesV1(node_list, 3);
    BOOST_CHECK_EQUAL(out_list.size(), 3);
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node1) != out_list.end());
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node2) != out_list.end());
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node3) != out_list.end());
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node4) == out_list.end());
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node5) == out_list.end());
    CUBE_LOG_DEBUG("run case end TestGetBestOutNodesV1");
}

BOOST_AUTO_TEST_CASE(TestGetBestOutNodesV2) {
    CUBE_LOG_DEBUG("run case begin TestGetBestOutNodesV2");
    std::vector<NodeInfoPtr> node_list;
    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 6.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    auto node8 = CreateNodeInfo(8, 8.0, kOutDegree);
    auto node9 = CreateNodeInfo(9, 9.0, kOutDegree);
    auto node10 = CreateNodeInfo(10, 10.0, kOutDegree);
    node_list.emplace_back(node1);
    node_list.emplace_back(node2);
    node_list.emplace_back(node3);
    node_list.emplace_back(node4);
    node_list.emplace_back(node5);
    node_list.emplace_back(node6);
    node_list.emplace_back(node7);
    node_list.emplace_back(node8);
    node_list.emplace_back(node9);
    node_list.emplace_back(node10);
    auto out_list = ConnectionSelector::GetBestOutNodesV2(node_list, 5);
    BOOST_CHECK_EQUAL(out_list.size(), 5);
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node1) != out_list.end());
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node2) != out_list.end());
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node4) != out_list.end());
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node5) != out_list.end());
    BOOST_CHECK(std::find(out_list.begin(), out_list.end(), node7) != out_list.end());
    // for (auto o : out_list) {
    //     std::cout << "--" << o->GetHexShortNid() << std::endl;
    // }
    CUBE_LOG_DEBUG("run case end TestGetBestOutNodesV2");
}

BOOST_AUTO_TEST_CASE(TestGetDiffOutNodes_v0) {
    CUBE_LOG_DEBUG("run case begin TestGetDiffOutNodes_v0");
    std::vector<NodeInfoPtr> oldlist;
    std::vector<NodeInfoPtr> newlist;
    std::vector<NodeInfoPtr> will_up;
    std::vector<NodeInfoPtr> will_down;

    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 6.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    oldlist.emplace_back(node1);
    oldlist.emplace_back(node2);
    oldlist.emplace_back(node3);
    oldlist.emplace_back(node4);
    oldlist.emplace_back(node5);
    oldlist.emplace_back(node6);
    newlist.emplace_back(node2);
    newlist.emplace_back(node3);
    newlist.emplace_back(node4);
    newlist.emplace_back(node5);
    newlist.emplace_back(node6);
    newlist.emplace_back(node7);
    uint32_t max_out_degree = 6;
    BOOST_CHECK(ConnectionSelector::GetDiffOutNodes(SRttPolicy::kSRttPolicyClose, max_out_degree,
        oldlist, newlist, will_up, will_down));
    BOOST_CHECK_EQUAL(will_up.size(), 1);
    BOOST_CHECK_EQUAL(will_down.size(), 0);
    BOOST_CHECK_EQUAL(will_up[0]->GetHexNid(), CreateHexNid(7));
    CUBE_LOG_DEBUG("run case end TestGetDiffOutNodes_v0");
}

BOOST_AUTO_TEST_CASE(TestGetDiffOutNodes_v1_1) {
    CUBE_LOG_DEBUG("run case begin TestGetDiffOutNodes_v1_1");
    std::vector<NodeInfoPtr> oldlist;
    std::vector<NodeInfoPtr> newlist;
    std::vector<NodeInfoPtr> will_up;
    std::vector<NodeInfoPtr> will_down;

    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 40.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    oldlist.emplace_back(node1);
    oldlist.emplace_back(node2);
    oldlist.emplace_back(node3);
    oldlist.emplace_back(node4);
    oldlist.emplace_back(node5);
    oldlist.emplace_back(node6);
    newlist.emplace_back(node2);
    newlist.emplace_back(node3);
    newlist.emplace_back(node4);
    newlist.emplace_back(node5);
    newlist.emplace_back(node6);
    newlist.emplace_back(node7);
    uint32_t max_out_degree = 6;
    BOOST_CHECK(ConnectionSelector::GetDiffOutNodes(SRttPolicy::kSRttPolicyOrder, max_out_degree,
        oldlist, newlist, will_up, will_down));
    BOOST_CHECK_EQUAL(will_up.size(), 0);
    BOOST_CHECK_EQUAL(will_down.size(), 0);
    CUBE_LOG_DEBUG("run case end TestGetDiffOutNodes_v1_1");
}

BOOST_AUTO_TEST_CASE(TestGetDiffOutNodes_v1_2) {
    CUBE_LOG_DEBUG("run case begin TestGetDiffOutNodes_v1_2");
    std::vector<NodeInfoPtr> oldlist;
    std::vector<NodeInfoPtr> newlist;
    std::vector<NodeInfoPtr> will_up;
    std::vector<NodeInfoPtr> will_down;

    auto node1 = CreateNodeInfo(1, 40.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 6.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    oldlist.emplace_back(node1);
    oldlist.emplace_back(node2);
    oldlist.emplace_back(node3);
    oldlist.emplace_back(node4);
    oldlist.emplace_back(node5);
    oldlist.emplace_back(node6);
    newlist.emplace_back(node2);
    newlist.emplace_back(node3);
    newlist.emplace_back(node4);
    newlist.emplace_back(node5);
    newlist.emplace_back(node6);
    newlist.emplace_back(node7);
    uint32_t max_out_degree = 6;
    BOOST_CHECK(ConnectionSelector::GetDiffOutNodes(SRttPolicy::kSRttPolicyOrder, max_out_degree,
        oldlist, newlist, will_up, will_down));
    BOOST_CHECK_EQUAL(will_up.size(), 1);
    BOOST_CHECK_EQUAL(will_down.size(), 1);
    BOOST_CHECK_EQUAL(will_up[0]->GetHexNid(), CreateHexNid(7));
    BOOST_CHECK_EQUAL(will_down[0]->GetHexNid(), CreateHexNid(1));
    CUBE_LOG_DEBUG("run case end TestGetDiffOutNodes_v1_2");
}

BOOST_AUTO_TEST_CASE(TestGetDiffOutNodes_v1_3) {
    CUBE_LOG_DEBUG("run case begin TestGetDiffOutNodes_v1_3");
    std::vector<NodeInfoPtr> oldlist;
    std::vector<NodeInfoPtr> newlist;
    std::vector<NodeInfoPtr> will_up;
    std::vector<NodeInfoPtr> will_down;

    auto node1 = CreateNodeInfo(1, 40.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 6.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    oldlist.emplace_back(node1);
    oldlist.emplace_back(node2);
    oldlist.emplace_back(node3);
    oldlist.emplace_back(node4);
    oldlist.emplace_back(node5);
    newlist.emplace_back(node2);
    newlist.emplace_back(node3);
    newlist.emplace_back(node4);
    newlist.emplace_back(node5);
    newlist.emplace_back(node6);
    newlist.emplace_back(node7);
    uint32_t max_out_degree = 6;
    BOOST_CHECK(ConnectionSelector::GetDiffOutNodes(SRttPolicy::kSRttPolicyOrder, max_out_degree,
        oldlist, newlist, will_up, will_down));
    BOOST_CHECK_EQUAL(will_up.size(), 2);
    BOOST_CHECK_EQUAL(will_down.size(), 0);
    BOOST_CHECK_EQUAL(will_up[0]->GetHexNid(), CreateHexNid(6));
    BOOST_CHECK_EQUAL(will_up[1]->GetHexNid(), CreateHexNid(7));

    CUBE_LOG_DEBUG("run case end TestGetDiffOutNodes_v1_3");
}

BOOST_AUTO_TEST_CASE(TestGetDiffOutNodes_v2_1) {
    CUBE_LOG_DEBUG("run case begin TestGetDiffOutNodes_v2_1");
    std::vector<NodeInfoPtr> oldlist;
    std::vector<NodeInfoPtr> newlist;
    std::vector<NodeInfoPtr> will_up;
    std::vector<NodeInfoPtr> will_down;

    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 6.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    auto node8 = CreateNodeInfo(8, 8.0, kOutDegree);
    auto node9 = CreateNodeInfo(9, 9.0, kOutDegree);
    auto node10 = CreateNodeInfo(10, 10.0, kOutDegree);
    newlist.emplace_back(node1);
    newlist.emplace_back(node2);
    newlist.emplace_back(node3);
    newlist.emplace_back(node4);
    newlist.emplace_back(node5);
    newlist.emplace_back(node6);
    uint32_t max_out_degree = 6;
    BOOST_CHECK(ConnectionSelector::GetDiffOutNodes(SRttPolicy::kSRttPolicyCluster, max_out_degree,
        oldlist, newlist, will_up, will_down));
    BOOST_CHECK_EQUAL(will_up.size(), 6);
    BOOST_CHECK_EQUAL(will_down.size(), 0);
    CUBE_LOG_DEBUG("run case end TestGetDiffOutNodes_v2_1");
}

BOOST_AUTO_TEST_CASE(TestGetDiffOutNodes_v2_2) {
    CUBE_LOG_DEBUG("run case begin TestGetDiffOutNodes_v2_2");
    std::vector<NodeInfoPtr> oldlist;
    std::vector<NodeInfoPtr> newlist;
    std::vector<NodeInfoPtr> will_up;
    std::vector<NodeInfoPtr> will_down;

    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 6.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    auto node8 = CreateNodeInfo(8, 8.0, kOutDegree);
    auto node9 = CreateNodeInfo(9, 9.0, kOutDegree);
    auto node10 = CreateNodeInfo(10, 10.0, kOutDegree);
    oldlist.emplace_back(node1); // △ compare with node2
    oldlist.emplace_back(node2);
    oldlist.emplace_back(node3);
    oldlist.emplace_back(node4);
    oldlist.emplace_back(node5);
    oldlist.emplace_back(node6); // △ compare with node7
    newlist.emplace_back(node2);
    newlist.emplace_back(node3);
    newlist.emplace_back(node4);
    newlist.emplace_back(node5);
    newlist.emplace_back(node6);
    newlist.emplace_back(node7);
    uint32_t max_out_degree = 6;
    BOOST_CHECK(ConnectionSelector::GetDiffOutNodes(SRttPolicy::kSRttPolicyCluster, max_out_degree,
        oldlist, newlist, will_up, will_down));
    BOOST_CHECK_EQUAL(will_up.size(), 0);
    BOOST_CHECK_EQUAL(will_down.size(), 0);
    CUBE_LOG_DEBUG("run case end TestGetDiffOutNodes_v2_2");
}

BOOST_AUTO_TEST_CASE(TestGetDiffOutNodes_v2_3) {
    CUBE_LOG_DEBUG("run case begin TestGetDiffOutNodes_v2_3");
    std::vector<NodeInfoPtr> oldlist;
    std::vector<NodeInfoPtr> newlist;
    std::vector<NodeInfoPtr> will_up;
    std::vector<NodeInfoPtr> will_down;

    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 60.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    auto node8 = CreateNodeInfo(8, 8.0, kOutDegree);
    auto node9 = CreateNodeInfo(9, 9.0, kOutDegree);
    auto node10 = CreateNodeInfo(10, 10.0, kOutDegree);
    oldlist.emplace_back(node1);
    oldlist.emplace_back(node2);
    oldlist.emplace_back(node3);
    oldlist.emplace_back(node4);
    oldlist.emplace_back(node5);
    oldlist.emplace_back(node6);  // △ compare with node8
    newlist.emplace_back(node2);
    newlist.emplace_back(node3);
    newlist.emplace_back(node4);
    newlist.emplace_back(node5);
    newlist.emplace_back(node7);
    newlist.emplace_back(node8);  // △
    uint32_t max_out_degree = 6;
    BOOST_CHECK(ConnectionSelector::GetDiffOutNodes(SRttPolicy::kSRttPolicyCluster, max_out_degree,
        oldlist, newlist, will_up, will_down));
    BOOST_CHECK_EQUAL(will_up.size(), 1);
    BOOST_CHECK_EQUAL(will_down.size(), 1);
    BOOST_CHECK_EQUAL(will_up[0]->GetHexNid(), CreateHexNid(8));
    BOOST_CHECK_EQUAL(will_down[0]->GetHexNid(), CreateHexNid(6));
    CUBE_LOG_DEBUG("run case end TestGetDiffOutNodes_v2_3");
}

BOOST_AUTO_TEST_CASE(TestSortNodeInfosBySRtt) {
    CUBE_LOG_DEBUG("run case begin TestSortNodeInfosBySRtt");
    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 6.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    auto node8 = CreateNodeInfo(8, 8.0, kOutDegree);
    auto node9 = CreateNodeInfo(9, 9.0, kOutDegree);
    auto node10 = CreateNodeInfo(10, 10.0, kOutDegree);
    std::vector<NodeInfoPtr> unordered;
    std::vector<NodeInfoPtr> ordered;
    unordered.emplace_back(node1);
    unordered.emplace_back(node3);
    unordered.emplace_back(node5);
    unordered.emplace_back(node7);
    unordered.emplace_back(node9);
    unordered.emplace_back(node2);
    unordered.emplace_back(node4);
    unordered.emplace_back(node6);
    unordered.emplace_back(node8);
    unordered.emplace_back(node10);
    ConnectionSelector::SortNodeInfosBySRtt(unordered, ordered, 6);
    BOOST_CHECK_EQUAL(ordered.size(), 6);
    BOOST_CHECK_EQUAL(ordered[0]->GetHexNid(), CreateHexNid(1));
    BOOST_CHECK_EQUAL(ordered[1]->GetHexNid(), CreateHexNid(2));
    BOOST_CHECK_EQUAL(ordered[2]->GetHexNid(), CreateHexNid(3));
    BOOST_CHECK_EQUAL(ordered[3]->GetHexNid(), CreateHexNid(4));
    BOOST_CHECK_EQUAL(ordered[4]->GetHexNid(), CreateHexNid(5));
    BOOST_CHECK_EQUAL(ordered[5]->GetHexNid(), CreateHexNid(6));
    CUBE_LOG_DEBUG("run case end TestSortNodeInfosBySRtt");
}
BOOST_AUTO_TEST_CASE(TestSortNodeInfosBySRtt_HeapSort) {
    CUBE_LOG_DEBUG("run case begin TestSortNodeInfosBySRtt_HeapSort");
    auto node1 = CreateNodeInfo(1, 1.0, kOutDegree);
    auto node2 = CreateNodeInfo(2, 2.0, kOutDegree);
    auto node3 = CreateNodeInfo(3, 3.0, kOutDegree);
    auto node4 = CreateNodeInfo(4, 4.0, kOutDegree);
    auto node5 = CreateNodeInfo(5, 5.0, kOutDegree);
    auto node6 = CreateNodeInfo(6, 6.0, kOutDegree);
    auto node7 = CreateNodeInfo(7, 7.0, kOutDegree);
    auto node8 = CreateNodeInfo(8, 8.0, kOutDegree);
    auto node9 = CreateNodeInfo(9, 9.0, kOutDegree);
    auto node10 = CreateNodeInfo(10, 10.0, kOutDegree);
    std::vector<NodeInfoPtr> unordered;
    std::vector<NodeInfoPtr> ordered;
    unordered.emplace_back(node1);
    unordered.emplace_back(node3);
    unordered.emplace_back(node5);
    unordered.emplace_back(node7);
    unordered.emplace_back(node9);
    unordered.emplace_back(node2);
    unordered.emplace_back(node4);
    unordered.emplace_back(node6);
    unordered.emplace_back(node8);
    unordered.emplace_back(node10);
    ConnectionSelector::SortNodeInfosBySRtt_HeapSort(unordered, ordered, 6);
    BOOST_CHECK_EQUAL(ordered.size(), 6);
    BOOST_CHECK_EQUAL(ordered[0]->GetHexNid(), CreateHexNid(1));
    BOOST_CHECK_EQUAL(ordered[1]->GetHexNid(), CreateHexNid(2));
    BOOST_CHECK_EQUAL(ordered[2]->GetHexNid(), CreateHexNid(3));
    BOOST_CHECK_EQUAL(ordered[3]->GetHexNid(), CreateHexNid(4));
    BOOST_CHECK_EQUAL(ordered[4]->GetHexNid(), CreateHexNid(5));
    BOOST_CHECK_EQUAL(ordered[5]->GetHexNid(), CreateHexNid(6));
    CUBE_LOG_DEBUG("run case end TestSortNodeInfosBySRtt_HeapSort");
}

BOOST_AUTO_TEST_SUITE_END()