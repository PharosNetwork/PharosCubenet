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

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_p2p_network_impl/ut_p2p_network_impl.h"
#include "test/test_utils/test_utils.h"
#include "include/cubenet/utils/p2p_utils_struct.h"

using namespace cubenet;

struct test_p2p_network_impl_fixture {
    test_p2p_network_impl_fixture() : nets_map_(), nodes_map_(), msg_map_() {
        std::cout << "call test_p2p_network_impl_fixture() ..." << std::endl;
    }

    ~test_p2p_network_impl_fixture() {
        std::cout << "call ~test_p2p_network_impl_fixture() ..." << std::endl;
        // shutdown all p2p network
        for (uint32_t j = 0; j < net_size_ && !nets_map_.empty(); ++j) {
            auto& p2p_network = nets_map_[j];
            if (p2p_network) {
                p2p_network->Shutdown();
                p2p_network = nullptr;
            }
        }
    }

public:
    bool Init(UtParams utparams) {
        for (uint32_t j = 0; j < net_size_; ++j) {
            utparams.index = j;
            StartNode(utparams);
        }
        std::cout << "build " << nets_map_.size() << " p2p networks, please wait..." << std::endl;
        return true;
    }

    bool StartNode(UtParams utparams) {
        std::string node_config = UpdateConfig(utparams);
        auto p2p_network = std::make_shared<UnitTestP2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        BOOST_CHECK(p2p_network->InitializeWithContent(node_config));

        auto handle_message_callback = [utparams, p2p_network, this](
                                           const cubenet::KadKeyPrefix& kadkey_prefix,
                                           const cubenet::bytes& src_nid,
                                           std::shared_ptr<cubenet::bytes> raw_data) {
            CUBE_LOG_DEBUG("recv msg from %s",
                           HexSubstr(std::string(src_nid.begin(), src_nid.end())).c_str());
            std::cout << "node" << utparams.index
                      << " recv msg from:" << HexSubstr(std::string(src_nid.begin(), src_nid.end()))
                      << " msg:" << HexSubstr({raw_data->begin(), raw_data->end()}) << std::endl;

            {
                std::unique_lock<std::mutex> lock(this->mutex_);
                auto& msg_stat = this->msg_map_[HexSubstr({raw_data->begin(), raw_data->end()})];
                msg_stat.real_recv_size_ += 1;
            }
        };
        BOOST_CHECK(p2p_network->RegisterMessageHandler(handle_message_callback));
        // only for coverage if branch
        BOOST_CHECK(!(p2p_network->RegisterMessageHandler(handle_message_callback)));
        BOOST_CHECK(p2p_network->Startup());

        {
            std::unique_lock<std::mutex> lock(mutex_);
            nets_map_.emplace(std::make_pair(utparams.index, p2p_network));
            auto hex_nid = CreateHexNid(utparams.index);
            nodes_map_[utparams.index] = hex_nid;
        }

        return true;
    };

    bool CheckNetReady(uint32_t net_size, uint32_t target_ready_nodes, uint32_t eachnode_atleast_neighbor = 1,
                       const std::string& kadkey_prefix = "", uint32_t net_index = 0) {
      auto begin = std::chrono::system_clock::now();

      while (1) {
        int total_ready_nodes = 0;
        for (uint32_t j = 0; j < net_size; ++j) {
          auto& p2p_network = nets_map_[j];
          CubeInfo cube_info;
          BOOST_CHECK(p2p_network->QueryNetworkInfo(cube_info));

          int32_t target_net_index = -1;
          if (!kadkey_prefix.empty()) {
            for (uint32_t index = 0; index < cube_info.multi_cubeinfo_.size();
                 ++index) {
              auto& p2p_network_info = cube_info.multi_cubeinfo_[index];
              if (p2p_network_info.kad_key_.GetKadKeyPrefix() ==
                  kadkey_prefix) {
                target_net_index = int32_t(index);
                break;
              }
            }
            if (target_net_index == -1) {
              // not found kadkey_prefix
              continue;
            }
          } else {
            if (cube_info.multi_cubeinfo_.size() < (net_index + 1)) {
              continue;
            }
            target_net_index = net_index;
          }

          size_t size = cube_info.multi_cubeinfo_[uint32_t(target_net_index)]
                         .neighbors_.size();
          if (size >= eachnode_atleast_neighbor) {
            ++total_ready_nodes;
          }
        }

        auto end = std::chrono::system_clock::now();
        auto duration =
            std::chrono::duration_cast<std::chrono::milliseconds>(end - begin);
        if (static_cast<uint32_t>(total_ready_nodes) == target_ready_nodes) {
          std::cout << "CheckNetReady target_ready_nodes:" << target_ready_nodes
                    << " eachnode_atleast_neighbor:"
                    << eachnode_atleast_neighbor << " net_size:" << net_size
                    << " total_ready_nodes:" << total_ready_nodes
                    << " kadkey_prefix:" << HexSubstr(kadkey_prefix)
                    << " net_index:" << net_index << " takes "
                    << duration.count() << " milliseconds"
                    << " is_ready:true" << std::endl;
          break;
        } else {
          std::cout << "CheckNetReady target_ready_nodes:" << target_ready_nodes
                    << " eachnode_atleast_neighbor:"
                    << eachnode_atleast_neighbor << " net_size:" << net_size
                    << " total_ready_nodes:" << total_ready_nodes
                    << " kadkey_prefix:" << HexSubstr(kadkey_prefix)
                    << " net_index:" << net_index << " takes "
                    << duration.count() << " milliseconds"
                    << " is_ready:false" << std::endl;
          std::this_thread::sleep_for(std::chrono::seconds(1));
        }

      }  // end while(1)

      return true;
    }

    bool CheckMsgReady(int timeout_seconds = 10) {
      auto begin = std::chrono::system_clock::now();

      while (true) {
        bool all_msgs_received = true;
        for (const auto& item : msg_map_) {
          const auto& msg_stat = item.second;
          if (msg_stat.target_size_ == 0) {
            continue;
          }
          if (msg_stat.real_recv_size_ < msg_stat.target_size_) {
            all_msgs_received = false;
            break;
          }
        }

        if (all_msgs_received) {
          std::cout << "CheckMsgReady: all messages received successfully" << std::endl;
          return true;
        }

        auto end = std::chrono::system_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::seconds>(end - begin);
        if (duration.count() >= timeout_seconds) {
          std::cout << "CheckMsgReady: timeout after " << duration.count()
                    << " seconds, messages not fully received" << std::endl;
          // Print current status for debugging
          for (const auto& item : msg_map_) {
            const auto& msg_stat = item.second;
            if (msg_stat.target_size_ == 0) continue;
            std::cout << "  msg:" << item.first << " target_size:" << msg_stat.target_size_
                      << " real_recv_size:" << msg_stat.real_recv_size_ << std::endl;
          }
          return false;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(500));
      }

      return true;
    }

public:
    std::mutex mutex_;
    std::map<uint32_t, std::shared_ptr<UnitTestP2pNetworkImpl>> nets_map_;
    std::map<uint32_t, std::string> nodes_map_;
    std::map<std::string, MessageStat> msg_map_;
    uint32_t net_size_ = 10;
    uint32_t first_port_ = FIRST_PORT_P2P_NET_IMPL;
};

BOOST_FIXTURE_TEST_SUITE(P2pNetworkImplTests, test_p2p_network_impl_fixture)

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsSendMessage) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsSendMessage");

    std::cout << "run case begin P2pNetworkImplTestsSendMessage" << std::endl;
    uint16_t first_port = first_port_ + 100;
    UtParams utparams;
    utparams.first_port = first_port;
    Init(utparams);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    // test send message
    {
        for (uint32_t i = 0; i < 1; ++i) {
            std::set<uint32_t> index_list;
            while (true) {
                auto rand_index = RandomUint32() % net_size_;
                index_list.insert(rand_index);
                if (index_list.size() == 4) {
                    break;
                }
            }
            std::vector<uint32_t> index_vec{index_list.begin(), index_list.end()};

            auto host_index = index_vec[0];
            auto dest1_index = index_vec[1];
            auto dest2_index = index_vec[2];
            auto dest3_index = index_vec[3];

            auto host_p2p_network = nets_map_[host_index];
            auto dest1_nid = CreateNid(dest1_index);
            auto dest2_nid = CreateNid(dest2_index);
            auto dest3_nid = CreateNid(dest3_index);

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest1_nid.begin(), dest1_nid.end()}, msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status = host_p2p_network->SendDirectMessage(DefaultKadKeyPrefix,
                                                         {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index
                      << " to all, msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), 3);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg,
                                                        NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index
                      << "," << dest2_index << "," << dest3_index << " msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    std::cout << "will sleep 2 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(2));

    for (const auto& item : msg_map_) {
        auto& msg_stat = item.second;
        if (msg_stat.target_size_ == 0) {
            // this is SendDirectMessage
            continue;
        }
        std::cout << "msg:" << item.first << " target_size:" << msg_stat.target_size_
                  << " real_recv_size:" << msg_stat.real_recv_size_ << std::endl;
        BOOST_CHECK_EQUAL(msg_stat.target_size_, msg_stat.real_recv_size_);
    }

    std::cout << "run case end P2pNetworkImplTestsSendMessage" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsSendMessage");
}

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsAddNetwork) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsAddNetwork");

    std::cout << "run case begin P2pNetworkImplTestsAddNetwork" << std::endl;
    uint16_t first_port = first_port_ + 200;
    UtParams utparams;
    utparams.first_port = first_port;
    Init(utparams);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xgroup_id_ = 2;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1)};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);

    std::cout << "Test AddNetwork..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 1);
    }

    // Allow additional time for broadcast routing tables to stabilize after AddNetwork
    // BFS/SPT broadcast tree building on new networks can take significant time
    std::cout << "waiting 15 seconds for broadcast routing tables to stabilize..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(15));

    // test send sub1 network message
    {
        for (uint32_t i = 0; i < 1; ++i) {
            std::set<uint32_t> index_list;
            while (true) {
                auto rand_index = RandomUint32() % net_size_;
                index_list.insert(rand_index);
                if (index_list.size() == 4) {
                    break;
                }
            }
            std::vector<uint32_t> index_vec{index_list.begin(), index_list.end()};

            auto host_index = index_vec[0];
            auto dest1_index = index_vec[1];
            auto dest2_index = index_vec[2];
            auto dest3_index = index_vec[3];

            auto host_p2p_network = nets_map_[host_index];
            auto dest1_nid = CreateNid(dest1_index);
            auto dest2_nid = CreateNid(dest2_index);
            auto dest3_nid = CreateNid(dest3_index);

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), 1);
            CUBE_LOG_DEBUG("SendMessage. %u -> %u", host_index, dest1_index);
            auto status =
                host_p2p_network->SendMessage(sub1_kad_prefix, {dest1_nid.begin(), dest1_nid.end()},
                                              msg, NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            CUBE_LOG_DEBUG("SendDirectMessage. %u -> %u", host_index, dest2_index);
            status = host_p2p_network->SendDirectMessage(sub1_kad_prefix,
                                                         {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), net_size_ - 1);
            CUBE_LOG_DEBUG("BroadcastMessage to all: %u -> group 2", host_index);
            status =
                host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index
                      << " to all, msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), 3);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg,
                                                        NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index
                      << "," << dest2_index << "," << dest3_index << " msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    // Wait for all messages to be received with timeout
    // BFS broadcast tree may take additional time to build after AddNetwork
    std::cout << "waiting for message propagation (BFS tree building)..." << std::endl;
    CheckMsgReady(60);  // Wait up to 60 seconds for all messages

    for (const auto& item : msg_map_) {
        auto& msg_stat = item.second;
        if (msg_stat.target_size_ == 0) {
            // this is SendDirectMessage
            continue;
        }
        std::cout << "msg:" << item.first << " target_size:" << msg_stat.target_size_
                  << " real_recv_size:" << msg_stat.real_recv_size_ << std::endl;
        BOOST_CHECK_EQUAL(msg_stat.target_size_, msg_stat.real_recv_size_);
    }
    std::cout << "run case end P2pNetworkImplTestsAddNetwork" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsAddNetwork");
}

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsUpdateNodeList) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsUpdateNodeList");

    std::cout << "run case begin P2pNetworkImplTestsUpdateNodeList" << std::endl;
    uint16_t first_port = first_port_ + 300;
    UtParams utparams;
    utparams.first_port = first_port;
    Init(utparams);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1)};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);

    std::cout << "Test AddNetwork..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);

    // test UpdateNodeList
    std::vector<NodeDetail> add_seeds;
    std::vector<NodeDetail> remove_seeds;
    // try to remove node1
    remove_seeds.push_back(sub1_seed1);
    std::cout << "Test UpdateNodeList..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->UpdateNodeList(add_seeds, remove_seeds, sub1_kad_prefix);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_-1, net_size_ - 2, KadKeyPrefixToString(sub1_kad_prefix));
    }

    // test query
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    std::cout << "run case end P2pNetworkImplTestsUpdateNodeList" << std::endl;

    {
        // AddNetwork full mesh
        KadKeyPrefix sub2_kad_prefix;
        sub2_kad_prefix.xnetwork_id_ = 2;
        std::vector<NodeDetail> sub2_seeds;
        NodeDetail sub2_seed0{CreateNid(0), LOCAL_IP, first_port};
        NodeDetail sub2_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1)};
        sub2_seeds.push_back(sub2_seed0);
        sub2_seeds.push_back(sub2_seed1);
        SubNetworkRoutingOptions sub_routing_options;
        sub_routing_options.p2p_mesh_type_ = "full";

        std::cout << "Test AddNetwork for full mesh..." << std::endl;
        for (uint32_t j = 0; j < net_size_; ++j) {
            auto& p2p_network = nets_map_[j];
            p2p_network->AddNetwork(sub2_kad_prefix, sub2_seeds, sub_routing_options);
        }

        // wait build p2p
        if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
            std::cout << "will sleep 15 seconds..." << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(15));
        } else {
            // net_size/target_ready_nodes/atleast_neighbor
            CheckNetReady(net_size_, net_size_, net_size_ - 1, KadKeyPrefixToString(sub2_kad_prefix));
        }

        // test query
        CubeInfo cube_info;
        BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
        BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 3);
        BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
        BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);

        // test UpdateNodeList
        std::vector<NodeDetail> add_seeds;
        std::vector<NodeDetail> remove_seeds;
        // try to remove node1
        remove_seeds.push_back(sub2_seed1);
        std::cout << "Test UpdateNodeList..." << std::endl;
        for (uint32_t j = 0; j < net_size_; ++j) {
            auto& p2p_network = nets_map_[j];
            p2p_network->UpdateNodeList(add_seeds, remove_seeds, sub2_kad_prefix);
        }

        // wait build p2p
        if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
            std::cout << "will sleep 15 seconds..." << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(15));
        } else {
            // net_size/target_ready_nodes/atleast_neighbor
            CheckNetReady(net_size_, net_size_-1, net_size_ - 2, KadKeyPrefixToString(sub2_kad_prefix));
        }


        // test query
        BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
        BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 3);
        BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
        BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
        //std::cout << "run case end P2pNetworkImplTestsUpdateNodeList" << std::endl;
    }

    {
        // AddNetwork partial mesh
        KadKeyPrefix sub2_kad_prefix;
        sub2_kad_prefix.xnetwork_id_ = 3;
        std::vector<NodeDetail> sub2_seeds;
        NodeDetail sub2_seed0{CreateNid(0), LOCAL_IP, first_port};
        NodeDetail sub2_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1)};
        sub2_seeds.push_back(sub2_seed0);
        sub2_seeds.push_back(sub2_seed1);
        SubNetworkRoutingOptions sub_routing_options;
        sub_routing_options.p2p_mesh_type_ = "partial";
        sub_routing_options.max_in_degree_nodes_ = 3;
        sub_routing_options.max_out_degree_nodes_ = 4;

        std::cout << "Test AddNetwork for full mesh..." << std::endl;
        for (uint32_t j = 0; j < net_size_; ++j) {
            auto& p2p_network = nets_map_[j];
            p2p_network->AddNetwork(sub2_kad_prefix, sub2_seeds, sub_routing_options);
        }

        // wait build p2p
        if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
            std::cout << "will sleep 15 seconds..." << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(15));
        } else {
            // net_size/target_ready_nodes/atleast_neighbor
            CheckNetReady(net_size_, net_size_, 1, KadKeyPrefixToString(sub2_kad_prefix));
        }
    }

    std::cout << "run case end P2pNetworkImplTestsUpdateNodeList" << std::endl;
}

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsRemoveNetwork) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsRemoveNetwork");

    std::cout << "run case begin P2pNetworkImplTestsRemoveNetwork" << std::endl;
    uint16_t first_port = first_port_ + 400;
    UtParams utparams;
    utparams.first_port = first_port;
    Init(utparams);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xgroup_id_ = 2;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1)};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);

    std::cout << "Test AddNetwork..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, KadKeyPrefixToString(sub1_kad_prefix), 1);
    }

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);

    // test RemoveNetwork
    std::cout << "Test RemoveNetwork..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->RemoveNetwork(sub1_kad_prefix);
    }

    std::this_thread::sleep_for(std::chrono::seconds(15));

    // test query
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    std::cout << "run case end P2pNetworkImplTestsRemoveNetwork" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsRemoveNetwork");
}

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsLoadCacheNodes) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsLoadCacheNodes");

    std::cout << "run case begin P2pNetworkImplTestsLoadCacheNodes" << std::endl;
    auto p2p_network = std::make_shared<UnitTestP2pNetworkImpl>();
    std::vector<NodeDetail> cache_seeds;

    bp::ptree config_root;
    std::stringstream ss;
    ss << cache_nodes_template;
    bp::read_json<boost::property_tree::ptree>(ss, config_root);

    // write to json file
    std::string config_path = CACHE_NODES_FILEPATH;
    bfs::path cfg_path = config_path;
    if (!cfg_path.is_absolute()) {
        config_path = cubenet::GetCurrentWorkingDir() + config_path;
    }

    // bp::write_json<bp::ptree>(config_path, config_root);
    std::string tmp_file = CACHE_NODES_FILEPATH + ".tmp";
    boost::property_tree::write_json<boost::property_tree::ptree>(tmp_file, config_root);
    std::rename(tmp_file.c_str(), CACHE_NODES_FILEPATH.c_str());

    BOOST_CHECK(p2p_network->LoadCacheNeighbors(cache_seeds));
    BOOST_CHECK(cache_seeds.size() > 0);
    std::cout << "run case end P2pNetworkImplTestsLoadCacheNodes" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsLoadCacheNodes");
}

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsInitializeConfigPath) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsInitializeConfigPath");

    std::cout << "run case begin P2pNetworkImplTestsInitializeConfigPath" << std::endl;
    bp::ptree config_root;
    std::stringstream ss;
    UtParams utparams;
    utparams.index = 0;
    utparams.first_port = 11111;
    std::string node_config = UpdateConfig(utparams);
    ss << node_config;
    bp::read_json<boost::property_tree::ptree>(ss, config_root);

    auto p2p_network = std::make_shared<UnitTestP2pNetworkImpl>();
    BOOST_CHECK(!p2p_network->Initialize("../conf/not_exist.conf"));

    // write to json file
    std::string config_path = "../conf/tmp.conf";
    bfs::path cfg_path = config_path;
    if (!cfg_path.is_absolute()) {
        config_path = cubenet::GetCurrentWorkingDir() + config_path;
    }
    bp::write_json<bp::ptree>(config_path, config_root);
    BOOST_CHECK(p2p_network->Initialize(config_path));

    std::cout << "run case end P2pNetworkImplTestsInitializeConfigPath" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsInitializeConfigPath");
}

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsExceptions) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsExceptions");

    std::cout << "run case begin P2pNetworkImplTestsExceptions" << std::endl;

    uint16_t first_port = first_port_ + 400;
    // set verify_node_cert true

    UtParams utparams{};
    utparams.index = 0;
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = LOCAL_IP;
    utparams.verify_node_cert = true;

    std::string node_config = UpdateConfig(utparams);
    BOOST_CHECK(!node_config.empty());


    {
        // valid json config string, but no item "cubenet"
        auto p2p_network = std::make_shared<P2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        std::string err_node_config = R"({"a": "aa", "b":"bb"})";
        BOOST_CHECK(!(p2p_network->InitializeWithContent(err_node_config)));
    }

    {
        // valid json config string, but no item "p2p"
        auto p2p_network = std::make_shared<P2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        std::string err_node_config; // empty string
        BOOST_CHECK(!(p2p_network->InitializeWithContent(err_node_config)));
    }

    {
        // valid json config string, but no item "p2p"
        auto p2p_network = std::make_shared<P2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        std::string err_node_config = R"({"cubenet": {"a":"aa"}})";
        BOOST_CHECK(!(p2p_network->InitializeWithContent(err_node_config)));
    }

    {
        // valid json config string, but no item "nid"
        auto p2p_network = std::make_shared<P2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        std::string err_node_config = R"({"cubenet": {"p2p":{"a": "aa"}}})";
        BOOST_CHECK(!(p2p_network->InitializeWithContent(err_node_config)));
    }

    {
        // valid json config string, invalid hex nid size
        auto p2p_network = std::make_shared<P2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        std::string err_node_config = R"({"cubenet": {"p2p":{"nid": "invalidnid"}}})";
        BOOST_CHECK(!(p2p_network->InitializeWithContent(err_node_config)));
    }

    {
        // valid json config string, invalid hex nid, can not decode
        auto p2p_network = std::make_shared<P2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        std::string err_node_config =
            R"({"cubenet": {"p2p":{"nid": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}}})";
        BOOST_CHECK(!(p2p_network->InitializeWithContent(err_node_config)));
    }

    {
        // valid json config string, load cache nodes will fail
        auto p2p_network = std::make_shared<P2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        const std::string err_node_config = R"(
        {
            "cubenet": {
                "p2p": {
                    "verify_node_cert": "true",
                    "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
                }
            }
        }
        )";

        std::string cache_file_path = "./.cache_nodes.json";
        std::ofstream outFile(cache_file_path);
        BOOST_CHECK(outFile.is_open());
        outFile << "invalid json, throw exception";
        outFile.close();

        BOOST_CHECK(!(p2p_network->InitializeWithContent(err_node_config)));
    }

    {
        // valid json config
        std::string tmp_config = "../conf/P2pNetworkImplTestsExceptions.conf";
        std::ofstream outFile(tmp_config);
        BOOST_CHECK(outFile.is_open());
        outFile << node_config;
        outFile.close();
        std::cout << "Content written to file successfully." << std::endl;

        auto p2p_network = std::make_shared<P2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        BOOST_CHECK((p2p_network->Initialize(tmp_config)));

        auto handle_message_callback = [p2p_network](const cubenet::KadKeyPrefix& kadkey_prefix,
                                                     const cubenet::bytes& src_nid,
                                                     std::shared_ptr<cubenet::bytes> raw_data) {};
        BOOST_CHECK(
            !p2p_network->RegisterMessageHandler(handle_message_callback, kApplicationMsgEnd + 1));
    }

    std::cout << "run case end P2pNetworkImplTestsExceptions" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsExceptions");
}


BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsExceptions2) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsExceptions2");

    std::cout << "run case begin P2pNetworkImplTestsExceptions2" << std::endl;

    const std::string node_config = R"(
    {
        "cubenet": {
            "p2p": {
                "host": [
                    {
                        "protocol": "ssl",
                        "ip": "0.0.0.0",
                        "port": "18230"
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "0.0.0.0",
                        "port": "18230"
                    }
                ],
                "seeds": [
                    {
                        "protocol": "ssl",
                        "ip": "127.0.0.1",
                        "port": "18230",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
                    },
                    {
                        "protocol": "ssl",
                        "ip": "127.0.0.1",
                        "port": "18231",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303031"
                    },
                    {
                        "protocol": "ssl",
                        "ip": "127.0.0.1",
                        "port": "18232",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303032"
                    },
                    {
                        "protocol": "kcp",
                        "ip": "demo.com",
                        "port": "18234",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303032"
                    },
                    {
                        "protocol": "ssl",
                        "ip": "127.0.0.1",
                        "port": "18235",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303033"
                    },
                    {
                        "protocol": "invalidprotocol",
                        "ip": "127.0.0.1",
                        "port": "18236",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303033"
                    }

                ],
                "heartbeat_interval": "3000",
                "connection_check_interval": "5000",
                "key_passwd": "123abc",
                "private_key_file": "..\/certs\/tt\/ca.key",
                "secret": {
                    "ca_cert_file": "..\/certs\/tt\/ca.crt",
                    "cert_file": "..\/certs\/tt\/ca.crt",
                    "key_file": "..\/certs\/tt\/ca.key"
                },
                "noise_cipher_suite": {
                    "dh": "X25519",
                    "hash": "SHA256",
                    "aead": "ChaCha20Poly1305"
                },
                "verify_node_cert": "true",
                "loadcache_nodes": "true",
                "enable_compress": "false",
                "compress_type": "snappy",
                "compress_size_limit": "1024",
                "max_message_size": "16777216",
                "handler_thread_cnt": "2",
                "worker_thread_cnt": "2",
                "inner_worker_thread_cnt": 2,
                "routing_options": {
                    "mesh": "partial",
                    "bootstrap_interval": "2000",
                    "findnode_interval": "3000",
                    "pingnode_interval": "5000",
                    "pingnode_begin_wait": "10",
                    "pingnode_wait_max_cnt": "100",
                    "routing_exchange_interval": "2000",
                    "routing_calculate_interval": "2000",
                    "max_in_degree_nodes": "10",
                    "max_out_degree_nodes": "8",
                    "find_nodes_step_size": "64",
                    "update_endpoint_node_size": 16,
                    "boot_max_nodes": "8"
                },
                "broadcast_options": {
                    "strategy": "spt",
                    "simple": {
                        "next_relay_num": 8,
                        "bloom_filter_element_num": 100,
                        "bloom_filter_false_positive_rate": 0.01
                    },
                    "spt": {}
                },
                "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303030",
                "connection_options": {
                    "heartbeat_interval": 3000,
                    "connection_check_interval": 5000,
                    "srtt_policy": 0
                },
                "extra": {
                  "pubkey_nid_verify": false 
                }
            },
            "admin": {
                "http_server": [
                    {
                        "status": "false",
                        "server_ip": "0.0.0.0",
                        "server_port": "8080"
                    },
                    {
                        "status": "false",
                        "server_ip": "0.0.0.0",
                        "server_port": "4433",
                        "server_cert": "..\/certs\/https_server.crt",
                        "server_key": "..\/certs\/https_server.key"
                    }
                ]
            },
            "metrics": {
                "cetina_enable": "false",
                "cetina_job_name": "cubenet_test",
                "cetina_remote_host": ""
            }
        }
    }
    )";

    const std::string cache_nodes_config = R"(
{
    "givenodes": [
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303032",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": 18230
                },
                {
                    "protocol": "tcp",
                    "ip": "02:42:64:58:f2:60",
                    "port": 18230
                }
            ]
        },
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": 18230
                },
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": 18230
                },
                {
                    "protocol": "tcp",
                    "ip": "02:42:64:58:f2:60",
                    "port": 18230
                },
                {
                    "protocol": "noise_tcp",
                    "ip": "02:42:64:58:f2:60",
                    "port": 18230
                },
                {
                    "protocol": "invalid_protocl",
                    "ip": "02:42:64:58:f2:60",
                    "port": 18230
                },
                {
                    "protocol": "kcp",
                    "ip": "www.demo.com",
                    "port": 18230
                }
            ]
        }
    ],
    "findnodes": [
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303032",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": 18230
                },
                {
                    "protocol": "tcp",
                    "ip": "02:42:64:58:f2:60",
                    "port": 18230
                }
            ]
        }
    ]
}
)";

    std::string cache_file_path = "./.cache_nodes.json";
    std::ofstream outFile(cache_file_path);
    BOOST_CHECK(outFile.is_open());
    outFile << cache_nodes_config;
    outFile.close();

    auto p2p_network = std::make_shared<P2pNetworkImpl>();
    BOOST_CHECK(p2p_network);
    BOOST_CHECK((p2p_network->InitializeWithContent(node_config)));


    std::cout << "run case end P2pNetworkImplTestsExceptions2" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsExceptions2");
}

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsShutdownNodes) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsShutdownNodes");

    std::cout << "run case begin P2pNetworkImplTestsShutdownNodes" << std::endl;
    uint16_t first_port = first_port_ + 500;
    UtParams utparams{};
    utparams.first_port = first_port;
    Init(utparams);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    auto& p2p_network = nets_map_[1];
    p2p_network->Shutdown();
    p2p_network = nullptr;

    std::this_thread::sleep_for(std::chrono::seconds(10));

    // test send message
    {
        for (uint32_t i = 0; i < 1; ++i) {
            std::set<uint32_t> index_list;
            while (true) {
                auto rand_index = RandomUint32() % net_size_;
                if (rand_index == 1) {
                    continue;
                }
                index_list.insert(rand_index);
                if (index_list.size() == 4) {
                    break;
                }
            }
            std::vector<uint32_t> index_vec{index_list.begin(), index_list.end()};
            index_vec.push_back(1);

            auto host_index = index_vec[0];
            auto dest1_index = index_vec[1];
            auto dest2_index = index_vec[2];
            auto dest3_index = index_vec[4];

            auto host_p2p_network = nets_map_[host_index];
            auto dest1_nid = CreateNid(dest1_index);
            auto dest2_nid = CreateNid(dest2_index);
            auto dest3_nid = CreateNid(dest3_index);

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest1_nid.begin(), dest1_nid.end()}, msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            // using relay mode to send message
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status = host_p2p_network->SendDirectMessage(DefaultKadKeyPrefix,
                                                         {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index
                      << " to all, msg:" << HexSubstr(msg_str) << std::endl;

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), 3);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg,
                                                        NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index
                      << "," << dest2_index << "," << dest3_index << " msg:" << HexSubstr(msg_str)
                      << std::endl;
        }
    }
    
    std::this_thread::sleep_for(std::chrono::seconds(5));
    std::cout << "run case end P2pNetworkImplTestsShutdownNodes" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsShutdownNodes");
}

BOOST_AUTO_TEST_CASE(P2pNetworkImplTestsSendMessageForCallFunction) {

    CUBE_LOG_DEBUG("run case begin P2pNetworkImplTestsSendMessage");

    std::cout << "run case begin P2pNetworkImplTestsSendMessage" << std::endl;

    if (setenv("cube_ut_add_data_for_call_function", "1", 1) == 0) {
        std::cout << "env set success" << std::endl;
    } else {
        std::cerr << "env set fail" << std::endl;
        BOOST_CHECK(false);
    }

    uint16_t first_port = first_port_ + 600;
    UtParams utparams;
    utparams.first_port = first_port;
    Init(utparams);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    // test send message
    {
        for (uint32_t i = 0; i < 1; ++i) {
            std::set<uint32_t> index_list;
            while (true) {
                auto rand_index = RandomUint32() % net_size_;
                index_list.insert(rand_index);
                if (index_list.size() == 4) {
                    break;
                }
            }
            std::vector<uint32_t> index_vec{index_list.begin(), index_list.end()};

            auto host_index = index_vec[0];
            auto dest1_index = index_vec[1];
            auto dest2_index = index_vec[2];
            auto dest3_index = index_vec[3];

            auto host_p2p_network = nets_map_[host_index];
            auto dest1_nid = CreateNid(dest1_index);
            auto dest2_nid = CreateNid(dest2_index);
            auto dest3_nid = CreateNid(dest3_index);

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest1_nid.begin(), dest1_nid.end()}, msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status = host_p2p_network->SendDirectMessage(DefaultKadKeyPrefix,
                                                         {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index
                      << " to all, msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            msg_map_[HexSubstr(msg_str)] = MessageStat(HexSubstr(msg_str), 3);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg,
                                                        NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index
                      << "," << dest2_index << "," << dest3_index << " msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    std::cout << "will sleep 2 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(2));

    for (const auto& item : msg_map_) {
        auto& msg_stat = item.second;
        if (msg_stat.target_size_ == 0) {
            // this is SendDirectMessage
            continue;
        }
        std::cout << "msg:" << item.first << " target_size:" << msg_stat.target_size_
                  << " real_recv_size:" << msg_stat.real_recv_size_ << std::endl;
        BOOST_CHECK_EQUAL(msg_stat.target_size_, msg_stat.real_recv_size_);
    }

    std::cout << "run case end P2pNetworkImplTestsSendMessage" << std::endl;

    // Clear environment variable
    if (unsetenv("cube_ut_add_data_for_call_function") == 0) {
        std::cout << "env unset success" << std::endl;
    } else {
        std::cerr << "env unset fail" << std::endl;
    }

    CUBE_LOG_DEBUG("run case end P2pNetworkImplTestsSendMessage");
}


BOOST_AUTO_TEST_SUITE_END()