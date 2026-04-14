// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/transport/connection_manager.h"
#include "include/cubenet/transport/connection_manager_wrapper.h"

#include <unistd.h>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "include/cubenet/admin/cube_admin.h"
#include "test/test_utils/test_utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace cubenet;

class TestConnectionManagerFixture {
public:
    TestConnectionManagerFixture() {
        auto global_host = std::make_shared<GlobalHost>();
        auto message_handler = std::make_shared<MessageHandlerManager>();
        auto cube_admin = std::make_shared<CubeAdminImpl>();
        auto conn_mgr_wrapper =
            std::make_shared<ConnectionManagerWrapper>(message_handler, global_host, cube_admin);
        auto kadkey = std::make_shared<KadKey>();
        auto host_node_info = std::make_shared<HostNodeInfo>();
        host_node_info->Init(conn_mgr_wrapper->GetNodeEndPoints(), kadkey);  // same as global_host
        conn_mgr_ = std::make_shared<ConnectionManager>(
            message_handler, global_host, host_node_info, conn_mgr_wrapper->GetTransport(), cube_admin,
            conn_mgr_wrapper);
    }
    bool Initialize() {
        ConnectionOptions connection_options;
        boost::property_tree::ptree p2p_root;
        std::vector<NodeDetail> boot_seeds;
        RoutingOptions routing_options;
        CubenetOptions cubenet_options;
        auto ret = conn_mgr_->Initialize(cubenet_options, boot_seeds, routing_options);
        BOOST_CHECK(ret);
        return ret;
    }

    std::vector<std::string> GetFailedPingNodes() { return conn_mgr_->GetFailedPingNodes(); }
    void AddFailedPingNode(const std::string& nid) { conn_mgr_->AddFailedPingNode(nid); }
    void DelFailedPingNode(const std::string& nid) { conn_mgr_->DelFailedPingNode(nid); }
    void ClearFailedPingNode() { conn_mgr_->ClearFailedPingNode(); }

public:
    std::shared_ptr<ConnectionManager> conn_mgr_{nullptr};
};

BOOST_FIXTURE_TEST_SUITE(ConnectionManagerTests, TestConnectionManagerFixture)

BOOST_AUTO_TEST_CASE(TestFaildPingNodeList) {
    CUBE_LOG_DEBUG("run case begin TestFaildPingNodeList");
    BOOST_CHECK(Initialize());
    AddFailedPingNode(CreateNid(1));
    AddFailedPingNode(CreateNid(2));
    BOOST_CHECK_EQUAL(GetFailedPingNodes().size(), 2);
    DelFailedPingNode(CreateNid(1));
    BOOST_CHECK_EQUAL(GetFailedPingNodes().size(), 1);
    ClearFailedPingNode();
    BOOST_CHECK_EQUAL(GetFailedPingNodes().size(), 0);
    CUBE_LOG_DEBUG("run case end TestFaildPingNodeList");
}

BOOST_AUTO_TEST_SUITE_END()