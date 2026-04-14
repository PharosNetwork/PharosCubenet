// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <unistd.h>

#include <boost/test/unit_test.hpp>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/routing/neighbor_table_manager.h"
#include "include/cubenet/transport/connection_manager_wrapper.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"
#include "test/test_routing/ut_cubemlia_table.h"
#include "test/test_utils/test_utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "src/schema/cubenet.ssz.h"
#include "include/cubenet/utils/config_parser.h"
#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/node_info/node_info.h"

using namespace cubenet;

struct CubeNode {
    UnitTestCubemliaTablePtr neighbor_table_{nullptr};
    NeighborTableManagerPtr network_manager_{nullptr};
    ConnectionManagerWrapperPtr conn_mgr_wrapper_{nullptr};
};

struct test_cubemlia_table_fixture {
    test_cubemlia_table_fixture() {
        std::cout << "call test_cubemlia_table_fixture() ..." << std::endl;
    }

    ~test_cubemlia_table_fixture() {
        std::cout << "call ~test_cubemlia_table_fixture() ..." << std::endl;
        // shutdown all p2p network
        for (uint32_t j = 0; j < cube_node_map_.size(); ++j) {
            auto& neighbor_table = cube_node_map_[j].neighbor_table_;
            auto& conn_mgr = cube_node_map_[j].conn_mgr_wrapper_;
            conn_mgr->ShutDown();
            neighbor_table->Shutdown();
            // call ~CubemliaTable()
            neighbor_table = nullptr;
            conn_mgr = nullptr;
        }
    }

  public:
    bool Init(uint16_t first_port) {
        for (uint32_t j = 0; j < net_size_; ++j) {
            CreateCubemliaTable(j, first_port);
        }
        std::cout << "build " << cube_node_map_.size() << " p2p networks, please wait..." << std::endl;
        CUBE_LOG_DEBUG("create cubemliatable finish. sleep 10s");
        std::this_thread::sleep_for(std::chrono::seconds(10));
        CUBE_LOG_DEBUG("sleep 10s finish");
        return true;
    }

    std::shared_ptr<CubemliaTable> CreateCubemliaTable(uint32_t index, uint16_t first_port) {
        // create config for node index
        UtParams utparams;
        utparams.index = index;
        utparams.first_port = first_port;
        std::string node_config = UpdateConfig(utparams);
        std::cout << "node_config:" << node_config << std::endl;
        bp::ptree config_root;
        try {
            std::stringstream ss;
            ss << node_config;
            bp::read_json<boost::property_tree::ptree>(ss, config_root);
        } catch (...) {
            std::cerr << "parse config file failed" << std::endl;
            return nullptr;
        }

        CubenetOptions cubenet_options;
        ConfigParserGivenFields given_fields;
        if (!ConfigParser::ParseCubeNetP2pOptions(config_root, cubenet_options, given_fields)) {
            std::cerr << "ParseCubeNetP2pOptions failed in CreateCubemliaTable" << std::endl;
            return nullptr;
        }

        auto global_host = std::make_shared<GlobalHost>();
        auto message_handler = std::make_shared<MessageHandlerManager>();
        auto network_manager = std::make_shared<NeighborTableManager>(message_handler);
        network_manager->AddInnerHandler();
        network_manager->RegisterMessageHandler(
            kCubeNetMsg,
            [index, global_host](std::shared_ptr<DeliverSession> session,
                                 const std::shared_ptr<types::TransportMessage>& message) {
                // only for coverage
                session->GetDeliver();
                std::cout << "node" << index << " recv message" << std::endl;
            });

        std::vector<NodeDetail> seeds;
        seeds.push_back({CreateNid(0), LOCAL_IP, (uint16_t)first_port});
        seeds.push_back({CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1)});

        // parse routing_options config
        RoutingOptions routing_options = cubenet_options.routing_options_;
        ConnectionOptions connection_options = cubenet_options.connection_options_;

        auto cube_admin = std::make_shared<CubeAdminImpl>();
        auto connection_manager_wrapper =
            std::make_shared<ConnectionManagerWrapper>(message_handler, global_host, cube_admin);
        if (!connection_manager_wrapper->Initialize(cubenet_options, seeds)) {
            std::cout << "connection_manager init failed" << std::endl;
            return nullptr;
        }

        auto root_kadkey = std::make_shared<KadKey>();
        root_kadkey->xprefix_ = DefaultKadKeyPrefix;
        auto host_nid = CreateNid(index);
        std::copy(host_nid.begin(), host_nid.end(), root_kadkey->nid_.nid_);
        global_host->SetKadKey(root_kadkey);
        auto kadkey = std::make_shared<KadKey>();
        kadkey->xprefix_ = DefaultKadKeyPrefix;
        std::copy(host_nid.begin(), host_nid.end(), kadkey->nid_.nid_);
        std::vector<NodeEndPoint> node_endpoints;
        NodeEndPoint np{LOCAL_IP, (uint16_t)(first_port + index), kTLS, kIPV4};
        node_endpoints.push_back(np);
        auto host_node_info = std::make_shared<HostNodeInfo>();
        host_node_info->Init(node_endpoints, kadkey);

        {
            // just for code coverage
            auto tmp_host_node_info = std::make_shared<HostNodeInfo>();
            BOOST_CHECK(tmp_host_node_info->Init(LOCAL_IP, 1000, kadkey));
            tmp_host_node_info->Reset();
            tmp_host_node_info = nullptr;
        }

        connection_manager_wrapper->AddNetwork(kadkey->xprefix_, host_node_info, seeds, routing_options);

        auto neighbor_table =
            std::make_shared<UnitTestCubemliaTable>(host_node_info, connection_manager_wrapper, cube_admin);
        auto status = neighbor_table->Initialize(seeds, routing_options);
        BOOST_CHECK(status);

        if (!connection_manager_wrapper->StartUp()) {
            std::cout << "connection_manager start failed" << std::endl;
            return nullptr;
        }

        status = neighbor_table->Startup();
        BOOST_CHECK(status);

        std::unique_lock<std::mutex> lock(mutex_);
        CubeNode cnode;
        cnode.neighbor_table_ = neighbor_table;
        cnode.network_manager_ = network_manager;
        cnode.conn_mgr_wrapper_ = connection_manager_wrapper;
        cube_node_map_.emplace(std::make_pair(index, cnode));
        network_manager->AddNeighborTable(kadkey->GetKadKeyPrefix(), neighbor_table);
        return neighbor_table;
    }

  public:
    std::mutex mutex_;
    std::map<uint32_t, CubeNode> cube_node_map_;
    uint32_t net_size_{4};
    uint32_t first_port_ = FIRST_PORT_CUBE_TABLE;
};

BOOST_FIXTURE_TEST_SUITE(CubemliaTableTests, test_cubemlia_table_fixture)

BOOST_AUTO_TEST_CASE(CubemliaTableTestsInitialize) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsInitialize");

    std::cout << "run case begin CubemliaTableTestsInitialize" << std::endl;
    uint16_t first_port = first_port_;
    BOOST_CHECK(Init(first_port));
    std::cout << "run case end CubemliaTableTestsInitialize" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsInitialize");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsGetHostNodeInfo) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsGetHostNodeInfo");

    std::cout << "run case begin CubemliaTableTestsGetHostNodeInfo" << std::endl;
    uint16_t first_port = first_port_ + 20;
    BOOST_CHECK(Init(first_port));

    auto neighbor_table = cube_node_map_[0].neighbor_table_;
    auto host_node_info = neighbor_table->GetHostNodeInfo();
    BOOST_CHECK(host_node_info);
    std::cout << "run case end CubemliaTableTestsGetHostNodeInfo" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsGetHostNodeInfo");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsGetNeighbors) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsGetNeighbors");

    std::cout << "run case begin CubemliaTableTestsGetNeighbors" << std::endl;
    uint16_t first_port = first_port_ + 40;
    BOOST_CHECK(Init(first_port));
    std::this_thread::sleep_for(std::chrono::seconds(10));
    auto neighbor_table = cube_node_map_[0].neighbor_table_;
    auto neighbors = neighbor_table->GetAllNeighbor();
    BOOST_CHECK_EQUAL(neighbors.size(), (net_size_ - 1));
    BOOST_CHECK_EQUAL(neighbor_table->GetNeighborSize(), (net_size_ - 1));
    auto random_neighbors = neighbor_table->GetRandomNeighbor(2);
    BOOST_CHECK_EQUAL(random_neighbors.size(), 2);
    auto spt_sub_neighbors = neighbor_table->GetDijkstraSubNeighbor(neighbor_table->GetHostNodeInfo()->Xid());
    BOOST_CHECK_EQUAL(spt_sub_neighbors.size(), (net_size_ - 1));
    auto q_node = neighbor_table->QueryNode(neighbor_table->GetHostNodeInfo()->Xid());
    // query self not exist
    BOOST_CHECK(!q_node);
    q_node = neighbor_table->QueryNode(cube_node_map_[1].neighbor_table_->GetHostNodeInfo()->Xid());
    BOOST_CHECK(q_node);
    auto all_nodes = neighbor_table->GetAllNetNode();
    BOOST_CHECK_EQUAL(all_nodes.size(), (net_size_ - 1));
    BOOST_CHECK_EQUAL(neighbor_table->GetAllNetNodeSize(), net_size_);
    auto mst_nodes = neighbor_table->GetMstSubNodes();
    BOOST_CHECK(mst_nodes.empty());
    std::cout << "run case end CubemliaTableTestsGetNeighbors" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsGetNeighbors");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsCheckAllNodes) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsCheckAllNodes");

    std::cout << "run case begin CubemliaTableTestsCheckAllNodes" << std::endl;
    uint16_t first_port = first_port_ + 60;
    BOOST_CHECK(Init(first_port));

    auto neighbor_table = cube_node_map_[0].neighbor_table_;
    BOOST_CHECK(neighbor_table->CheckAllowNode(CreateNid(2), ""));
    std::cout << "run case end CubemliaTableTestsCheckAllNodes" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsCheckAllNodes");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsGetRoutingStategy) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsGetRoutingStategy");

    std::cout << "run case begin CubemliaTableTestsGetRoutingStategy" << std::endl;
    uint16_t first_port = first_port_ + 80;
    BOOST_CHECK(Init(first_port));

    auto neighbor_table = cube_node_map_[0].neighbor_table_;
    auto rt = neighbor_table->GetRoutingStrategy();
    BOOST_CHECK(rt);
    std::cout << "run case end CubemliaTableTestsGetRoutingStategy" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsGetRoutingStategy");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsSendMessage) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsSendMessage");

    std::cout << "run case begin CubemliaTableTestsSendMessage" << std::endl;
    // bool SendMessage(KadKey dest_node, std::shared_ptr<cubenet::bytes> msg, uint32_t raw_data_type)
    // override;
    uint16_t first_port = first_port_ + 100;
    BOOST_CHECK(Init(first_port));
    std::this_thread::sleep_for(std::chrono::seconds(10));

    std::set<uint32_t> index_list;
    while (true) {
        auto rand_index = RandomUint32() % net_size_;
        index_list.insert(rand_index);
        if (index_list.size() == 2) {
            break;
        }
    }
    std::vector<uint32_t> index_vec{index_list.begin(), index_list.end()};
    auto src_neighbor = cube_node_map_[index_vec[0]].neighbor_table_;
    auto dst_neighbor = cube_node_map_[index_vec[1]].neighbor_table_;

    std::string msg_str = RandomString(1024);
    auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());

    auto status = src_neighbor->SendMessage(*(dst_neighbor->GetHostNodeInfo()->KadKey()),
                                            msg,
                                            kCubeNetMsg,
                                            NetworkPriority::kLEVEL0);
    BOOST_CHECK(status == CubeErrorCode::kSuccess);
    std::cout << "run case end CubemliaTableTestsSendMessage" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsSendMessage");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsSendDirectMessage) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsSendDirectMessage");

    std::cout << "run case begin CubemliaTableTestsSendDirectMessage" << std::endl;
    // bool SendMessage(KadKey dest_node, std::shared_ptr<cubenet::bytes> msg, uint32_t raw_data_type)
    // override;
    uint16_t first_port = first_port_ + 125;
    BOOST_CHECK(Init(first_port));
    std::this_thread::sleep_for(std::chrono::seconds(15));

    std::set<uint32_t> index_list;
    while (true) {
        auto rand_index = RandomUint32() % net_size_;
        index_list.insert(rand_index);
        if (index_list.size() == 2) {
            break;
        }
    }
    std::vector<uint32_t> index_vec{index_list.begin(), index_list.end()};
    auto src_neighbor = cube_node_map_[index_vec[0]].neighbor_table_;
    auto dst_neighbor = cube_node_map_[index_vec[1]].neighbor_table_;

    std::string msg_str = RandomString(1024);
    auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());

    auto status = src_neighbor->SendDirectMessage(*(dst_neighbor->GetHostNodeInfo()->KadKey()), msg,
                                                  kCubeNetMsg);
    (void)status;
    std::cout << "run case end CubemliaTableTestsSendDirectMessage" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsSendDirectMessage");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsAddNode) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsAddNode");

    std::cout << "run case begin CubemliaTableTestsAddNode" << std::endl;
    uint16_t first_port = first_port_ + 180;
    BOOST_CHECK(Init(first_port));
    std::this_thread::sleep_for(std::chrono::seconds(10));

    auto neighbor_table = cube_node_map_[0].neighbor_table_;

    auto node_info = std::make_shared<NodeInfo>();
    // add self
    node_info->SetXid(neighbor_table->GetHostNodeInfo()->Xid());
    BOOST_CHECK(!neighbor_table->AddNode(node_info));
    BOOST_CHECK(node_info->GetNid() == neighbor_table->GetHostNodeInfo()->GetNid());
    // only for coverage
    BOOST_CHECK(node_info->GetHexNid().size() > 0);
    BOOST_CHECK(node_info->GetKadKey());

    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_ = DefaultKadKeyPrefix;
    auto rand_node = CreateNid(100);
    std::copy(rand_node.begin(), rand_node.end(), kadkey->nid_.nid_);
    node_info->SetXid(kadkey->ToString());
    BOOST_CHECK(!neighbor_table->AddNode(node_info));

    node_info->state_ = NodeConnectionState::Pending;
    BOOST_CHECK(!neighbor_table->AddNode(node_info));

    std::cout << "run case end CubemliaTableTestsAddNode" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsAddNode");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsPickRandomNodes) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsPickRandomNodes");

    std::cout << "run case begin CubemliaTableTestsPickRandomNodes" << std::endl;
    uint16_t first_port = first_port_ + 200;
    BOOST_CHECK(Init(first_port));
    std::this_thread::sleep_for(std::chrono::seconds(10));

    auto neighbor_table = cube_node_map_[0].neighbor_table_;
    auto nodes = neighbor_table->PickRandomNodes(2);
    BOOST_CHECK_EQUAL(nodes.size(), 2);
    nodes = neighbor_table->PickRandomNodes(net_size_ * 2);
    BOOST_CHECK_EQUAL(nodes.size(), (net_size_ - 1));

    // add bloom filter
    BloomParameters parameters;
    // Simple randomizer (optional)
    parameters.random_seed_ = RandomUint64();
    parameters.compute_optimal_parameters();
    // Instantiate Bloom Filter
    // auto filter = std::make_shared<BloomFilter>(parameters);
    // nodes = neighbor_table->PickRandomNodes(2, filter, true);
    // BOOST_CHECK(nodes.size() == 2);

    // filter->insert(cube_node_map_[1].neighbor_table_->GetHostNodeInfo()->Xid());
    // filter->insert(cube_node_map_[2].neighbor_table_->GetHostNodeInfo()->Xid());
    // nodes = neighbor_table->PickRandomNodes(2, filter, true);
    // BOOST_CHECK(nodes.size() == 1);

    auto cube_admin = std::make_shared<CubeAdminImpl>();
    auto tmp_neighbor_table =
        std::make_shared<UnitTestCubemliaTable>(cube_node_map_[0].neighbor_table_->GetHostNodeInfo(),
                                                cube_node_map_[0].conn_mgr_wrapper_,
                                                cube_admin);
    nodes = tmp_neighbor_table->PickRandomNodes(2);
    BOOST_CHECK_EQUAL(nodes.size(), 0);

    std::cout << "run case end CubemliaTableTestsPickRandomNodes" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsPickRandomNodes");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsSendDelAddNodeRoutingMessage) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsSendDelAddNodeRoutingMessage");

    std::cout << "run case begin CubemliaTableTestsSendDelAddNodeRoutingMessage" << std::endl;
    uint16_t first_port = first_port_ + 220;
    BOOST_CHECK(Init(first_port));
    std::this_thread::sleep_for(std::chrono::seconds(10));

    auto neighbor_table = cube_node_map_[0].neighbor_table_;
    auto nodes = neighbor_table->GetRandomNeighbor(1);
    BOOST_CHECK_EQUAL(nodes.size(), 1);
    neighbor_table->SendAddNodeRoutingMessage(nodes);
    neighbor_table->SendDelNodeRoutingMessage(nodes);

    std::cout << "run case end CubemliaTableTestsSendDelAddNodeRoutingMessage" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsSendDelAddNodeRoutingMessage");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsNeighborTableImpl) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsNeighborTableImpl");

    std::cout << "run case begin CubemliaTableTestsNeighborTableImpl" << std::endl;

    auto neighbor_table = std::make_shared<UnitTestNeighborTableImpl>();
    neighbor_table->Bootstrap();
    auto ninfo = std::make_shared<NodeInfo>();
    BOOST_CHECK(neighbor_table->AddNode(ninfo));
    BOOST_CHECK(neighbor_table->RemoveNode(ninfo));
    std::cout << "run case end CubemliaTableTestsNeighborTableImpl" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsNeighborTableImpl");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsGlobalHost) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsGlobalHost");

    std::cout << "run case begin CubemliaTableTestsGlobalHost" << std::endl;

    auto ghost = std::make_shared<GlobalHost>();
    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_ = DefaultKadKeyPrefix;
    auto dest1 = CreateNid(0);
    std::copy(dest1.begin(), dest1.end(), kadkey->nid_.nid_);
    ghost->SetKadKey(kadkey);
    BOOST_CHECK(ghost->KadKey());
    BOOST_CHECK(ghost->GetNid() == dest1);
    BOOST_CHECK(!ghost->GetKadKeyPrefix().empty());
    BOOST_CHECK(ghost->Xid() == kadkey->Get());
    BOOST_CHECK(ghost->GetNodeEndPoints().empty());

    std::cout << "run case end CubemliaTableTestsGlobalHost" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsGlobalHost");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsNodeInfo) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsNodeInfo");

    std::cout << "run case begin CubemliaTableTestsNodeInfo" << std::endl;

    NodeInfo ninfo;
    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_ = DefaultKadKeyPrefix;
    auto dest1 = CreateNid(0);
    std::copy(dest1.begin(), dest1.end(), kadkey->nid_.nid_);
    ninfo.SetXid(kadkey->Get());
    ninfo.SetKadKey(kadkey);
    ninfo.SetPubkey("pubkey");

    NodeInfo ninfo2(ninfo);
    NodeInfo ninfo3 = ninfo2;

    NodeInfo ninfo4;
    auto kadkey4 = std::make_shared<KadKey>();
    kadkey4->xprefix_ = DefaultKadKeyPrefix;
    auto dest2 = CreateNid(2);
    std::copy(dest2.begin(), dest2.end(), kadkey4->nid_.nid_);
    ninfo4.SetXid(kadkey4->Get());
    ninfo4.SetKadKey(kadkey4);

    BOOST_CHECK(ninfo3 < ninfo4);

    BOOST_CHECK(ninfo4.GetNid() == kadkey4->GetNid());
    BOOST_CHECK(ninfo4.GetKadKey());

    NodeInfo ninfo5;
    ninfo5.SetXid(kadkey4->Get());
    BOOST_CHECK(ninfo5.GetNid() == kadkey4->GetNid());
    BOOST_CHECK(ninfo5.GetHexNid() == CreateHexNid(2));
    BOOST_CHECK(!ninfo5.GetHexShortNid().empty());
    BOOST_CHECK(ninfo5.GetKadKey());
    ninfo5.SetNodeConnectionState(NodeConnectionState::Connected);
    BOOST_CHECK(ninfo5.IsConnected());
    ninfo5.SetNodeConnectionState(NodeConnectionState::Disconnected);
    BOOST_CHECK(!ninfo5.IsConnected());
    ninfo5.ToPrintString();

    std::cout << "run case end CubemliaTableTestsNodeInfo" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsNodeInfo");
}

BOOST_AUTO_TEST_CASE(CubemliaTableTestsCheckDijkstraTableAndAllNodes) {
    CUBE_LOG_DEBUG("run case begin CubemliaTableTestsCheckDijkstraTableAndAllNodes");

    std::cout << "run case begin CubemliaTableTestsCheckDijkstraTableAndAllNodes" << std::endl;
    uint16_t first_port = first_port_ + 240;
    BOOST_CHECK(Init(first_port));
    std::this_thread::sleep_for(std::chrono::seconds(10));
    auto node0_neighbor_table = cube_node_map_[0].neighbor_table_;
    auto node1_neighbor_table = cube_node_map_[1].neighbor_table_;
    auto node0_host_node_info = node0_neighbor_table->GetHostNodeInfo();
    auto node1_host_node_info = node1_neighbor_table->GetHostNodeInfo();

    auto rs = node0_neighbor_table->GetRoutingStrategy();
    auto djk_tmp = rs->CopyDijkstraTable();
    CUBE_LOG_DEBUG("before remove current dijkstra table size: %u", djk_tmp.size());
    BOOST_CHECK(djk_tmp.size() == 4);
    rs->RemoveDijkstraTableNid(node1_host_node_info->Xid());
    djk_tmp = rs->CopyDijkstraTable();
    CUBE_LOG_DEBUG("after remove, current dijkstra table size: %u", djk_tmp.size());
    BOOST_CHECK(djk_tmp.size() == 3);
    node0_neighbor_table->CheckDijkstraTable();
    djk_tmp = rs->CopyDijkstraTable();
    CUBE_LOG_DEBUG("after 10s, current dijkstra table size: %u", djk_tmp.size());
    BOOST_CHECK(djk_tmp.size() == 4);
    std::cout << "run case end CubemliaTableTestsCheckDijkstraTableAndAllNodes" << std::endl;

    CUBE_LOG_DEBUG("run case end CubemliaTableTestsCheckDijkstraTableAndAllNodes");
}

BOOST_AUTO_TEST_SUITE_END()
