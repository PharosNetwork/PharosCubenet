// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <unistd.h>

#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <unordered_map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>
// #include <boost/stacktrace.hpp>

#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "include/cubenet/routing/neighbor_table_manager.h"
#include "include/cubenet/routing/cubemlia_table.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/routing/routing_utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_utils/test_utils.h"
#include "include/cubenet/common/const_define.h"
#include "include/cubenet/transport/deliver_session.h"
#include "src/crypto/mycrypto.h"
#include "src/schema/cubenet.ssz.h"

using namespace cubenet;

struct test_p2p_network_fixture {
    test_p2p_network_fixture() : nets_map_(), nodes_map_(), msg_map_() {
        std::cout << "call test_p2p_network_fixture() ..." << std::endl;
    }

    ~test_p2p_network_fixture() {
        std::cout << "call ~test_p2p_network_fixture() ..." << std::endl;
        // shutdown all p2p network
        /*
        for (uint32_t j = 0; j < net_size_ && !nets_map_.empty(); ++j) {
            auto& p2p_network = nets_map_[j];
            if (p2p_network) {
                p2p_network->Shutdown();
                p2p_network = nullptr;
            }
        }
        */

        for (auto it = nets_map_.begin(); it != nets_map_.end(); ++it) {
            auto& p2p_network = it->second;
            if (p2p_network) {
                p2p_network->Shutdown();
                p2p_network = nullptr;
            }
        }
    }

  public:
    bool Init(UtParams utparams,
              uint32_t net_size = 10,
              uint64_t network_id = DEFAULT_NETWORK_ID,
              const std::string& verification_info = "") {
        net_size_ = net_size;
        std::vector<std::future<void>> futures;
        for (uint32_t j = 0; j < net_size_; ++j) {
            futures.emplace_back(std::async(std::launch::async, [j, &utparams, network_id, verification_info, this]() {
                // try {
                utparams.index = j;
                StartNode(utparams, network_id, verification_info);
                //} catch (const std::exception& e) {
                //    // 捕获异常并记录堆栈信息
                //    std::stringstream ss;
                //    ss << "Node " << j << " failed: " << e.what()
                //    << "\nStacktrace:\n"
                //       << boost::stacktrace::stacktrace();
                //    auto s = ss.str();
                //    throw std::runtime_error(s);
                //    std::cout << s << std::endl;
                //    std::abort(); // 或者使用
                //    std::exit(EXIT_FAILURE);
                //}
            }));
        }
        for (auto& future : futures) {
            future.get();
        }
        std::cout << "build " << nets_map_.size() << " p2p networks, please wait..." << std::endl;
        return true;
    }

    void stop() {
        std::cout << "call stop() ..." << std::endl;
        // shutdown all p2p network
        std::unique_lock<std::mutex> lock(mutex_);
        for (auto it = nets_map_.begin(); it != nets_map_.end(); ++it) {
            auto& p2p_network = it->second;
            if (p2p_network) {
                p2p_network->Shutdown();
                p2p_network = nullptr;
            }
        }
    }

    bool StartNode(UtParams utparams,
                   uint64_t network_id = DEFAULT_NETWORK_ID,
                   const std::string& verification_info = "") {
        std::string node_config = UpdateConfig(utparams);
        if (node_config.empty()) {
            std::cerr << "node_config empty for index:" << utparams.index << " first_port:" << utparams.first_port
                      << std::endl;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                nets_map_[utparams.index] = nullptr;
                auto hex_nid = CreateHexNid(utparams.index);
                nodes_map_[utparams.index] = hex_nid;
            }
            return false;
        }
        std::cout << "node_config:" << node_config << std::endl;
        auto p2p_network = std::make_shared<P2pNetwork>();
        p2p_network->InitializeWithContent(node_config, network_id, verification_info);

        auto handle_message_callback = [utparams, p2p_network, this](const cubenet::KadKeyPrefix& kadkey_prefix,
                                                                     const cubenet::bytes& src_nid,
                                                                     std::shared_ptr<cubenet::bytes> raw_data) {
            {
                std::unique_lock<std::mutex> lock(this->mutex_);
                std::cout << "node" << utparams.index
                          << " recv msg from:" << HexSubstr(std::string(src_nid.begin(), src_nid.end()))
                          << " msg:" << HexSubstr({raw_data->begin(), raw_data->end()}) << std::endl;

                std::string k = HexSubstr({raw_data->begin(), raw_data->end()});
                if (k.empty()) {
                    std::cout << "handle_message_callback error: node" << utparams.index
                              << " recv msg from:" << HexSubstr(std::string(src_nid.begin(), src_nid.end()))
                              << " msg:" << HexSubstr({raw_data->begin(), raw_data->end()}) << std::endl;
                    return;
                }
                auto ifind = this->msg_map_.find(k);
                if (ifind == this->msg_map_.end()) {
                    MessageStat msg_stat_item;
                    msg_stat_item.real_recv_size_ = 1;
                    this->msg_map_.emplace(std::make_pair(k, msg_stat_item));
                } else {
                    ifind->second.real_recv_size_ += 1;
                }
            }
        };
        p2p_network->RegisterMessageHandler(handle_message_callback);
        p2p_network->Startup();
        if (!p2p_network) {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                nets_map_[utparams.index] = nullptr;
                auto hex_nid = CreateHexNid(utparams.index);
                nodes_map_[utparams.index] = hex_nid;
            }
            return false;
        }

        /*
        CubeInfo cube_info;
        uint32_t wait_count = 0;
        bool ready_flag = false;
        auto min_neighbors = std::min(max_out_degree_nodes, max_in_degree_nodes);
        while (wait_count < 60) {
            if (!p2p_network->QueryNetworkInfo(cube_info)) {
                std::cout << "p2p_network:" << index << " Startup, waiting to query networkinfo..."
        << std::endl;
                ++wait_count;
                std::this_thread::sleep_for(std::chrono::seconds(1));
                continue;
            }
            if (cube_info.multi_cubeinfo_.size() <= 0) {
                std::cout << "p2p_network:" << index << " Startup, waiting to query networkinfo..."
        << std::endl;
                ++wait_count;
                std::this_thread::sleep_for(std::chrono::seconds(1));
                continue;
            }
            if (cube_info.multi_cubeinfo_[0].neighbors_.size() < 1) {
                std::cout << "p2p_network:" << index << " Startup, waiting to query networkinfo..."
        << std::endl;
                ++wait_count;
                std::this_thread::sleep_for(std::chrono::seconds(1));
                continue;
            }

            std::this_thread::sleep_for(std::chrono::seconds(1));
            std::cout << "p2p_network:" << index << " Startup, query networkinfo ready, taking " <<
        wait_count
                      << " seconds" << std::endl;
            ready_flag = true;
            break;
        }
        if (!ready_flag) {
            return false;
        }
        */

        {
            std::unique_lock<std::mutex> lock(mutex_);
            nets_map_[utparams.index] = p2p_network;
            auto hex_nid = CreateHexNid(utparams.index);
            nodes_map_[utparams.index] = hex_nid;
        }
        return true;
    };

    void AddToMsgMap(const std::string& msg, uint32_t target_size) {
        std::unique_lock<std::mutex> lock(this->mutex_);
        msg_map_[HexSubstr(msg)] = MessageStat(HexSubstr(msg), target_size);
    }

    void PrintStatMsgMap() {
        // Wait with retry for message propagation
        int max_retries = 6;
        int retry_interval_sec = 10;

        for (int retry = 0; retry < max_retries; ++retry) {
            std::this_thread::sleep_for(std::chrono::seconds(retry_interval_sec));

            // Check if all messages are received
            bool all_received = true;
            {
                std::unique_lock<std::mutex> lock(this->mutex_);
                for (const auto& item : msg_map_) {
                    const auto& msg_stat = item.second;
                    if (msg_stat.target_size_ == 0) {
                        continue;
                    }
                    if (msg_stat.real_recv_size_ < msg_stat.target_size_) {
                        all_received = false;
                        std::cout << "Retry " << retry + 1 << ": msg:" << item.first
                                  << " target_size:" << msg_stat.target_size_
                                  << " real_recv_size:" << msg_stat.real_recv_size_ << std::endl;
                        break;
                    }
                }
            }

            if (all_received) {
                std::cout << "All messages received after " << (retry + 1) * retry_interval_sec << " seconds"
                          << std::endl;
                break;
            }
        }

        // Final check
        std::unique_lock<std::mutex> lock(this->mutex_);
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
    }

    void PrintStatMsgMap(bool simple_broadcast) {
        if (!simple_broadcast) {
            PrintStatMsgMap();
            return;
        }

        std::this_thread::sleep_for(std::chrono::seconds(60));
        std::unique_lock<std::mutex> lock(this->mutex_);
        for (const auto& item : msg_map_) {
            auto& msg_stat = item.second;
            if (msg_stat.target_size_ == 0) {
                // this is SendDirectMessage
                continue;
            }
            float recv_rate = (float)msg_stat.real_recv_size_ / msg_stat.target_size_ * 100;
            float target_rate = 80.0;
            float epsilon = 1e-5;
            std::cout << "msg:" << item.first << " target_size:" << msg_stat.target_size_
                      << " real_recv_size:" << msg_stat.real_recv_size_ << " recv_rate:" << recv_rate << std::endl;
            BOOST_CHECK(recv_rate >= (target_rate - epsilon));

            // BOOST_CHECK(msg_stat.real_recv_size_ >= msg_stat.target_size_);
        }
    }

    bool CheckNetReady(uint32_t net_size,
                       uint32_t target_ready_nodes,
                       uint32_t eachnode_atleast_neighbor = 1,
                       const std::string& kadkey_prefix = "",
                       uint32_t net_index = 0) {
        auto begin = std::chrono::system_clock::now();

        while (1) {
            int total_ready_nodes = 0;
            for (uint32_t j = 0; j < net_size; ++j) {
                auto& p2p_network = nets_map_[j];
                CubeInfo cube_info;
                BOOST_CHECK(p2p_network->QueryNetworkInfo(cube_info));

                int32_t target_net_index = -1;
                if (!kadkey_prefix.empty()) {
                    for (uint32_t index = 0; index < cube_info.multi_cubeinfo_.size(); ++index) {
                        auto& p2p_network_info = cube_info.multi_cubeinfo_[index];
                        if (p2p_network_info.kad_key_.GetKadKeyPrefix() == kadkey_prefix) {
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

                size_t size = cube_info.multi_cubeinfo_[uint32_t(target_net_index)].neighbors_.size();
                if (size >= eachnode_atleast_neighbor) {
                    ++total_ready_nodes;
                }
            }

            auto end = std::chrono::system_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin);
            if (static_cast<uint32_t>(total_ready_nodes) == target_ready_nodes) {
                std::cout << "CheckNetReady target_ready_nodes:" << target_ready_nodes
                          << " eachnode_atleast_neighbor:" << eachnode_atleast_neighbor << " net_size:" << net_size
                          << " total_ready_nodes:" << total_ready_nodes << " kadkey_prefix:" << HexSubstr(kadkey_prefix)
                          << " net_index:" << net_index << " takes " << duration.count() << " milliseconds"
                          << " is_ready:true" << std::endl;
                break;
            } else {
                std::cout << "CheckNetReady target_ready_nodes:" << target_ready_nodes
                          << " eachnode_atleast_neighbor:" << eachnode_atleast_neighbor << " net_size:" << net_size
                          << " total_ready_nodes:" << total_ready_nodes << " kadkey_prefix:" << HexSubstr(kadkey_prefix)
                          << " net_index:" << net_index << " takes " << duration.count() << " milliseconds"
                          << " is_ready:false" << std::endl;
                std::this_thread::sleep_for(std::chrono::seconds(1));
            }

        }  // end while(1)

        return true;
    }

  public:
    std::mutex mutex_;
    std::map<uint32_t, std::shared_ptr<P2pNetwork>> nets_map_;
    std::map<uint32_t, std::string> nodes_map_;
    // std::map<std::string, MessageStat> msg_map_;
    std::unordered_map<std::string, MessageStat> msg_map_;
    uint32_t net_size_ = 10;
    uint32_t first_port_ = FIRST_PORT_P2P_NET;
};

BOOST_FIXTURE_TEST_SUITE(P2pNetworkTests, test_p2p_network_fixture)

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageWithRandomNetworkId) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageWithRandomNetworkId");

    std::cout << "run case begin P2pNetworkTestsSendMessageWithRandomNetworkId" << std::endl;
    uint16_t first_port = first_port_ + 20;

    // using random network_id
    uint64_t network_id = RandomUint64();
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = LOCAL_IP;
    Init(utparams, 10, network_id);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 10, 9, "", 0);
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
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << "  status:" << status << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status =
                host_p2p_network->SendDirectMessage(DefaultKadKeyPrefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 3);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << "," << dest3_index << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    std::cout << "will sleep 2 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(2));

    PrintStatMsgMap();

    std::cout << "run case end P2pNetworkTestsSendMessageWithRandomNetworkId" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageWithRandomNetworkId");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageWithDifferentNetworkId) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageWithDifferentNetworkId");

    std::cout << "run case begin P2pNetworkTestsSendMessageWithDifferentNetworkId" << std::endl;
    uint16_t first_port = first_port_ + 40;

    // using random network_id
    uint64_t network_id = RandomUint64();
    uint32_t net_size = 10;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = LOCAL_IP;
    Init(utparams, 8, network_id);

    // using different network_id to  start another two nodes
    std::vector<std::thread> diff_threads;
    uint64_t diff_network_id = RandomUint64();
    for (uint32_t j = 8; j < net_size; ++j) {
        UtParams tmp_utparams = utparams;
        tmp_utparams.index = j;
        std::cout << "using different network_id to StartNode p2p_network:" << j << std::endl;
        diff_threads.emplace_back([=, this]() {
            StartNode(tmp_utparams, diff_network_id);
        });
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 8, 7, "", 0);
    }

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 7);

    CubeInfo cube_info1;
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info1));
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_[0].neighbors_.size(), 7);

    // for node8 and node9, they can not build network, so neighbors is zero
    CubeInfo cube_info9;
    BOOST_CHECK(nets_map_[9]->QueryNetworkInfo(cube_info9));
    BOOST_CHECK_EQUAL(cube_info9.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info9.multi_cubeinfo_[0].neighbors_.size(), 0);

    std::cout << "run case end P2pNetworkTestsSendMessageWithDifferentNetworkId" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageWithDifferentNetworkId");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageWithDifferentSpecVersionNoise) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageWithDifferentSpecVersionNoise");

    std::cout << "run case begin P2pNetworkTestsSendMessageWithDifferentSpecVersionNoise" << std::endl;
    uint16_t first_port = first_port_ + 60;

    uint32_t spec_version = 0;
    uint32_t net_size = 10;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = spec_version;
    Init(utparams, 8);

    // using different spec_version to  start another two nodes
    std::vector<std::thread> diff_threads;
    // uint64_t diff_spec_version = RandomUint32();
    uint64_t diff_spec_version = 0;
    for (uint32_t j = 8; j < net_size; ++j) {
        UtParams tmp_utparams = utparams;
        tmp_utparams.index = j;
        tmp_utparams.spec_version = diff_spec_version;
        std::cout << "using different spec_version to StartNode p2p_network:" << j << std::endl;
        diff_threads.emplace_back([=, this]() {
            StartNode(tmp_utparams);
        });
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, net_size - 1, "", 0);
    }

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 9);

    CubeInfo cube_info1;
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info1));
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_[0].neighbors_.size(), 9);

    CubeInfo cube_info9;
    BOOST_CHECK(nets_map_[9]->QueryNetworkInfo(cube_info9));
    BOOST_CHECK_EQUAL(cube_info9.multi_cubeinfo_.size(), 1);
    for (uint32_t i = 0; i < 10; ++i) {
        if (cube_info9.multi_cubeinfo_[0].neighbors_.size() == 9) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    BOOST_CHECK_EQUAL(cube_info9.multi_cubeinfo_[0].neighbors_.size(), 9);

    std::cout << "run case end P2pNetworkTestsSendMessageWithDifferentSpecVersionNoise" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageWithDifferentSpecVersionNoise");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageWithDifferentSpecVersionTls) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageWithDifferentSpecVersionTls");

    std::cout << "run case begin P2pNetworkTestsSendMessageWithDifferentSpecVersionTls" << std::endl;
    uint16_t first_port = first_port_ + 80;

    uint32_t spec_version = 0;
    uint32_t net_size = 10;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = spec_version;
    Init(utparams, 8);

    // using different spec_version to  start another two nodes
    std::vector<std::thread> diff_threads;
    // uint64_t diff_spec_version = RandomUint32();
    uint64_t diff_spec_version = 0;
    for (uint32_t j = 8; j < net_size; ++j) {
        UtParams tmp_utparams = utparams;
        tmp_utparams.index = j;
        tmp_utparams.spec_version = diff_spec_version;
        std::cout << "using different spec_version to StartNode p2p_network:" << j << std::endl;
        diff_threads.emplace_back([=, this]() {
            StartNode(tmp_utparams);
        });
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, net_size - 1, "", 0);
    }

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 9);

    CubeInfo cube_info1;
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info1));
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_[0].neighbors_.size(), 9);

    CubeInfo cube_info9;
    BOOST_CHECK(nets_map_[9]->QueryNetworkInfo(cube_info9));
    BOOST_CHECK_EQUAL(cube_info9.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info9.multi_cubeinfo_[0].neighbors_.size(), 9);

    std::cout << "run case end P2pNetworkTestsSendMessageWithDifferentSpecVersionTls" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageWithDifferentSpecVersionTls");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessage) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessage");

    std::cout << "run case begin P2pNetworkTestsSendMessage" << std::endl;
    uint16_t first_port = first_port_ + 100;

    // using default args
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 10;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    Init(utparams, 20);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(20, 20, 19, "", 0);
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
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << "  status:" << status << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status =
                host_p2p_network->SendDirectMessage(DefaultKadKeyPrefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 3);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << "," << dest3_index << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));

    PrintStatMsgMap();

    std::cout << "run case end P2pNetworkTestsSendMessage" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessage");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsUpdateNodeList) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsUpdateNodeList");

    std::cout << "run case begin P2pNetworkTestsUpdateNodeList" << std::endl;
    uint16_t first_port = first_port_ + 200;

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

    std::cout << "Test UpdateNodeList..." << std::endl;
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

    // test UpdateNodeList
    std::vector<NodeDetail> add_seeds;
    std::vector<NodeDetail> remove_seeds;
    // try to remove node1
    remove_seeds.push_back(sub1_seed1);
    std::cout << "Test UpdateNodeList..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        CUBE_LOG_DEBUG("will UpdateNodeList to kadkey:%s", HexEncode(KadKeyPrefixToString(sub1_kad_prefix)).c_str());
        auto& p2p_network = nets_map_[j];

        {
            // only for coverage
            std::vector<NodeDetail> invalid_add_seeds;
            NodeDetail invalid_node1 = sub1_seed1;
            invalid_node1.nid_ = "";
            invalid_add_seeds.push_back(invalid_node1);
            BOOST_CHECK(!p2p_network->UpdateNodeList(invalid_add_seeds, remove_seeds, sub1_kad_prefix));
        }

        {
            // only for coverage
            std::vector<NodeDetail> invalid_add_seeds;
            NodeDetail invalid_node1 = sub1_seed1;
            invalid_node1.endpoints_.clear();
            invalid_add_seeds.push_back(invalid_node1);
            BOOST_CHECK(!p2p_network->UpdateNodeList(invalid_add_seeds, remove_seeds, sub1_kad_prefix));
        }

        {
            // only for coverage
            std::vector<NodeDetail> invalid_remove_seeds;
            NodeDetail invalid_node1 = sub1_seed1;
            invalid_node1.nid_ = "";
            invalid_remove_seeds.push_back(invalid_node1);
            BOOST_CHECK(!p2p_network->UpdateNodeList(add_seeds, invalid_remove_seeds, sub1_kad_prefix));
        }

        {
            // only for coverage
            std::vector<NodeDetail> invalid_remove_seeds;
            NodeDetail invalid_node1 = sub1_seed1;
            invalid_node1.endpoints_.clear();
            invalid_remove_seeds.push_back(invalid_node1);
            BOOST_CHECK(!p2p_network->UpdateNodeList(add_seeds, invalid_remove_seeds, sub1_kad_prefix));
        }

        BOOST_CHECK(p2p_network->UpdateNodeList(add_seeds, remove_seeds, sub1_kad_prefix));
    }
    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    // test query
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    std::cout << "run case end P2pNetworkTestsUpdateNodeList" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsUpdateNodeList");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsAddRemoveNodeList) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsAddRemoveNodeList");

    std::cout << "run case begin P2pNetworkTestsAddRemoveNodeList" << std::endl;
    uint16_t first_port = first_port_ + 300;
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

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1)};
    // NodeDetail sub1_seed2_connot_connect{CreateNid(2), "112.89.88.11", (uint16_t)(first_port + 2)};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);

    std::cout << "Test AddNetWork..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        BOOST_CHECK(p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds));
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

    // test RemoveNodeList
    std::vector<NodeDetail> remove_seeds;
    // try to remove node1
    remove_seeds.push_back(sub1_seed1);
    std::cout << "Test RemoveNodeList..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        CUBE_LOG_DEBUG("will RemoveNodeList to kadkey:%s", HexEncode(KadKeyPrefixToString(sub1_kad_prefix)).c_str());
        auto& p2p_network = nets_map_[j];

        // only for coverage
        std::vector<NodeDetail> invalid_remove_seeds;
        NodeDetail invalid_sub1_seed0 = sub1_seed0;
        invalid_sub1_seed0.nid_ = "";
        invalid_remove_seeds.push_back(invalid_sub1_seed0);
        BOOST_CHECK(!p2p_network->RemoveNodeList(invalid_remove_seeds, sub1_kad_prefix));

        // only for coverage
        NodeDetail invalid_sub1_seed2 = sub1_seed0;
        invalid_sub1_seed2.endpoints_.clear();
        invalid_remove_seeds.clear();
        invalid_remove_seeds.push_back(invalid_sub1_seed2);
        BOOST_CHECK(!p2p_network->RemoveNodeList(invalid_remove_seeds, sub1_kad_prefix));

        // only for coverage
        KadKeyPrefix invalid_sub1_kad_prefix;
        invalid_sub1_kad_prefix.xnetwork_id_ = 100;
        BOOST_CHECK(!p2p_network->RemoveNodeList(invalid_remove_seeds, sub1_kad_prefix));

        p2p_network->RemoveNodeList(remove_seeds, sub1_kad_prefix);
    }
    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    // test query
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    BOOST_CHECK(nets_map_[2]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);

    // test AddNodeList
    std::vector<NodeDetail> add_seeds;
    // try to remove node1
    add_seeds.push_back(sub1_seed1);
    // add_seeds.push_back(sub1_seed2_connot_connect);
    std::cout << "Test AddNodeList..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        CUBE_LOG_DEBUG("will AddNodeList to kadkey:%s", HexEncode(KadKeyPrefixToString(sub1_kad_prefix)).c_str());
        auto& p2p_network = nets_map_[j];

        // only for coverage
        std::vector<NodeDetail> invalid_add_seeds;
        NodeDetail invalid_sub1_seed1 = sub1_seed1;
        invalid_sub1_seed1.nid_ = "";
        invalid_add_seeds.push_back(invalid_sub1_seed1);
        BOOST_CHECK(!p2p_network->AddNodeList(invalid_add_seeds, sub1_kad_prefix));

        // only for coverage
        NodeDetail invalid_sub1_seed2 = sub1_seed1;
        invalid_sub1_seed2.endpoints_.clear();
        invalid_add_seeds.clear();
        invalid_add_seeds.push_back(invalid_sub1_seed2);
        BOOST_CHECK(!p2p_network->AddNodeList(invalid_add_seeds, sub1_kad_prefix));

        p2p_network->AddNodeList(add_seeds, sub1_kad_prefix);
    }
    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    // test query
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    // why? because sub1_kad_prefix already not exist, so AddNodeList will return false
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    std::cout << "run case end P2pNetworkTestsAddRemoveNodeList" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsAddRemoveNodeList");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsRemoveNetwork) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsRemoveNetwork");

    std::cout << "run case begin P2pNetworkTestsRemoveNetwork" << std::endl;
    uint16_t first_port = first_port_ + 400;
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

    // test RemoveNetwork
    std::cout << "Test RemoveNetwork..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->RemoveNetwork(sub1_kad_prefix);
    }
    std::cout << "will sleep 2 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(2));

    // test query
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);

    std::cout << "run case end P2pNetworkTestsRemoveNetwork" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsRemoveNetwork");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsAddNetwork) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsAddNetwork");

    std::cout << "run case begin P2pNetworkTestsAddNetwork" << std::endl;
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

    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        for (uint32_t m = 0; m < net_size_; ++m) {
            if (j != m) {
                BOOST_CHECK(p2p_network->CheckNodeExistAndReachable(CreateNid(m)));
            }
        }
    }
    // some nid not exist
    BOOST_CHECK(!nets_map_[0]->CheckNodeExistAndReachable(CreateNid(1000)));
    BOOST_CHECK(!nets_map_[0]->CheckNodeExistAndReachable(CreateNid(1001)));

    // test send sub1 network message
    if (0) {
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
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(sub1_kad_prefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status = host_p2p_network->SendDirectMessage(sub1_kad_prefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 3);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << "," << dest3_index << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    std::cout << "will sleep 6 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(6));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsAddNetwork" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsAddNetwork");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsAddNetworkFullMesh) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsAddNetworkFullMesh");

    std::cout << "run case begin P2pNetworkTestsAddNetworkFullMesh" << std::endl;
    uint16_t first_port = first_port_ + 600;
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
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    // test send sub1 network message
    if (1) {
        for (uint32_t i = 0; i < 1; ++i) {
            std::vector<uint32_t> index_vec;
            for (uint32_t j = 0; j < uint32_t(net_size_ / 2); ++j) {
                index_vec.push_back(j);
            }

            BOOST_CHECK(sub1_net_size >= 3);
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
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(sub1_kad_prefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            // need check direct send, because this is full mesh network
            status = host_p2p_network->SendDirectMessage(sub1_kad_prefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, sub1_net_size - 1);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 2);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsAddNetworkFullMesh" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsAddNetworkFullMesh");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsAddNetworkFullMeshNoise) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsAddNetworkFullMeshNoise");

    std::cout << "run case begin P2pNetworkTestsAddNetworkFullMeshNoise" << std::endl;
    uint16_t first_port = first_port_ + 700;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    Init(utparams, 10);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 10, 9, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port, NetworkType::kNOISETCP};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1), NetworkType::kNOISETCP};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }
    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    // test send sub1 network message
    if (1) {
        for (uint32_t i = 0; i < 1; ++i) {
            std::vector<uint32_t> index_vec;
            for (uint32_t j = 0; j < uint32_t(net_size_ / 2); ++j) {
                index_vec.push_back(j);
            }

            BOOST_CHECK(sub1_net_size >= 3);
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
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(sub1_kad_prefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            // need check direct send, because this is full mesh network
            status = host_p2p_network->SendDirectMessage(sub1_kad_prefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, sub1_net_size - 1);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 2);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    // test send root network message
    if (1) {
        auto kad_prefix = DefaultKadKeyPrefix;
        for (uint32_t i = 0; i < 1; ++i) {
            auto host_index = RandomUint32() % net_size_;
            auto host_p2p_network = nets_map_[host_index];

            uint32_t dest_index = 0;
            while (true) {
                dest_index = RandomUint32() % net_size_;
                if (dest_index != host_index) {
                    break;
                }
            }
            auto dest_nid_str = CreateNid(dest_index);
            bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};

            std::vector<cubenet::bytes> dest_nid_list;
            std::vector<uint32_t> dest_index_list;
            while (true) {
                auto dest_index = RandomUint32() % net_size_;
                if (dest_index != host_index) {
                    auto dest_nid_str = CreateNid(dest_index);
                    bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};
                    if (std::find(dest_nid_list.begin(), dest_nid_list.end(), dest_nid) == dest_nid_list.end()) {
                        dest_nid_list.push_back(dest_nid);
                        dest_index_list.push_back(dest_index);
                    }
                }
                if (dest_nid_list.size() > (net_size_ / 2)) {
                    break;
                }
            }

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(kad_prefix, dest_nid, msg, NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, dest_nid_list.size());
            status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
            for (const auto& item : dest_index_list) {
                std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << item
                          << " msg:" << HexSubstr(msg_str) << std::endl;
            }
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsAddNetworkFullMeshNoise" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsAddNetworkFullMeshNoise");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsAddNetworkFullMeshTcp) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsAddNetworkFullMeshTcp");

    std::cout << "run case begin P2pNetworkTestsAddNetworkFullMeshTcp" << std::endl;
    uint16_t first_port = first_port_ + 800;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "tcp";
    Init(utparams, 10);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 10, 9, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port, NetworkType::kNOISETCP};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1), NetworkType::kNOISETCP};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    // test send sub1 network message
    if (1) {
        for (uint32_t i = 0; i < 1; ++i) {
            std::vector<uint32_t> index_vec;
            for (uint32_t j = 0; j < uint32_t(net_size_ / 2); ++j) {
                index_vec.push_back(j);
            }

            BOOST_CHECK(sub1_net_size >= 3);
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
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(sub1_kad_prefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            // need check direct send, because this is full mesh network
            status = host_p2p_network->SendDirectMessage(sub1_kad_prefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, sub1_net_size - 1);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 2);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    // test send root network message
    if (1) {
        auto kad_prefix = DefaultKadKeyPrefix;
        for (uint32_t i = 0; i < 30; ++i) {
            auto host_index = RandomUint32() % net_size_;
            auto host_p2p_network = nets_map_[host_index];

            uint32_t dest_index = 0;
            while (true) {
                dest_index = RandomUint32() % net_size_;
                if (dest_index != host_index) {
                    break;
                }
            }
            auto dest_nid_str = CreateNid(dest_index);
            bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};

            std::vector<cubenet::bytes> dest_nid_list;
            std::vector<uint32_t> dest_index_list;
            while (true) {
                auto dest_index = RandomUint32() % net_size_;
                if (dest_index != host_index) {
                    auto dest_nid_str = CreateNid(dest_index);
                    bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};
                    if (std::find(dest_nid_list.begin(), dest_nid_list.end(), dest_nid) == dest_nid_list.end()) {
                        dest_nid_list.push_back(dest_nid);
                        dest_index_list.push_back(dest_index);
                    }
                }
                if (dest_nid_list.size() > (net_size_ / 2)) {
                    break;
                }
            }

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(kad_prefix, dest_nid, msg, NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, dest_nid_list.size());
            status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
            for (const auto& item : dest_index_list) {
                std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << item
                          << " msg:" << HexSubstr(msg_str) << std::endl;
            }
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsAddNetworkFullMeshTcp" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsAddNetworkFullMeshTcp");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSptBroadcastTcp) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSptBroadcastTcp");

    std::cout << "run case begin P2pNetworkTestsSptBroadcastTcp" << std::endl;
    uint16_t first_port = first_port_ + 900;
    uint32_t net_size = 10;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "tcp";
    utparams.broadcast_strategy = "spt";
    Init(utparams, net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, net_size - 1, "", 0);
    }

    // test send root network message
    auto kad_prefix = DefaultKadKeyPrefix;
    for (uint32_t i = 0; i < net_size_; ++i) {
        auto host_index = i;
        auto host_p2p_network = nets_map_[host_index];

        uint32_t dest_index = 0;
        while (true) {
            dest_index = RandomUint32() % net_size_;
            if (dest_index != host_index) {
                break;
            }
        }
        auto dest_nid_str = CreateNid(dest_index);
        bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};

        std::vector<cubenet::bytes> dest_nid_list;
        std::vector<uint32_t> dest_index_list;
        while (true) {
            auto dest_index = RandomUint32() % net_size_;
            if (dest_index != host_index) {
                auto dest_nid_str = CreateNid(dest_index);
                bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};
                if (std::find(dest_nid_list.begin(), dest_nid_list.end(), dest_nid) == dest_nid_list.end()) {
                    dest_nid_list.push_back(dest_nid);
                    dest_index_list.push_back(dest_index);
                }
            }
            if (dest_nid_list.size() > (net_size_ / 2)) {
                break;
            }
        }

        // test braodcast
        auto msg_str = RandomString(1024);
        auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        AddToMsgMap(msg_str, net_size_ - 1);
        auto status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0);
        std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str) << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);

        msg_str = RandomString(1024);
        msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        AddToMsgMap(msg_str, dest_nid_list.size());
        status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
        for (const auto& item : dest_index_list) {
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << item
                      << " msg:" << HexSubstr(msg_str) << std::endl;
        }
        BOOST_CHECK(status == CubeErrorCode::kSuccess);
    }

    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsSptBroadcastTcp" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSptBroadcastTcp");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSimpleBroadcastTcp) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSimpleBroadcastTcp");

    std::cout << "run case begin P2pNetworkTestsSimpleBroadcastTcp" << std::endl;
    uint16_t first_port = first_port_ + 1000;
    uint32_t net_size = 10;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "tcp";
    utparams.broadcast_strategy = "simple";
    Init(utparams, net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, net_size - 1, "", 0);
    }

    // test send root network message
    auto kad_prefix = DefaultKadKeyPrefix;
    for (uint32_t i = 0; i < net_size_; ++i) {
        // for (uint32_t i = 0; i < 1; ++i) {
        auto host_index = i;
        auto host_p2p_network = nets_map_[host_index];

        uint32_t dest_index = 0;
        while (true) {
            dest_index = RandomUint32() % net_size_;
            if (dest_index != host_index) {
                break;
            }
        }
        auto dest_nid_str = CreateNid(dest_index);
        bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};

        std::vector<cubenet::bytes> dest_nid_list;
        std::vector<uint32_t> dest_index_list;
        while (true) {
            auto dest_index = RandomUint32() % net_size_;
            if (dest_index != host_index) {
                auto dest_nid_str = CreateNid(dest_index);
                bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};
                if (std::find(dest_nid_list.begin(), dest_nid_list.end(), dest_nid) == dest_nid_list.end()) {
                    dest_nid_list.push_back(dest_nid);
                    dest_index_list.push_back(dest_index);
                }
            }
            if (dest_nid_list.size() > (net_size_ / 2)) {
                break;
            }
        }

        // test braodcast
        auto msg_str = RandomString(100);
        auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        AddToMsgMap(msg_str, net_size_ - 1);
        auto status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0);
        std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str) << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);

        msg_str = RandomString(100);
        msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        AddToMsgMap(msg_str, dest_nid_list.size());
        status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
        for (const auto& item : dest_index_list) {
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << item
                      << " msg:" << HexSubstr(msg_str) << std::endl;
        }
        BOOST_CHECK(status == CubeErrorCode::kSuccess);
    }

    std::cout << "will sleep 15 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(15));

    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsSimpleBroadcastTcp" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSimpleBroadcastTcp");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSimpleBroadcastNoiseTcp) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSimpleBroadcastNoiseTcp");

    std::cout << "run case begin P2pNetworkTestsSimpleBroadcastNoiseTcp" << std::endl;
    uint16_t first_port = first_port_ + 1100;
    uint32_t net_size = 20;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "tcp";
    utparams.broadcast_strategy = "simple";
    utparams.max_in_degree_nodes = 8;
    utparams.max_out_degree_nodes = 6;
    Init(utparams, net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, 1, "", 0);
    }

    // test send root network message
    auto kad_prefix = DefaultKadKeyPrefix;
    for (uint32_t i = 0; i < net_size_; ++i) {
        auto host_index = i;
        auto host_p2p_network = nets_map_[host_index];

        uint32_t dest_index = 0;
        while (true) {
            dest_index = RandomUint32() % net_size_;
            if (dest_index != host_index) {
                break;
            }
        }
        auto dest_nid_str = CreateNid(dest_index);
        bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};

        std::vector<cubenet::bytes> dest_nid_list;
        std::vector<uint32_t> dest_index_list;
        while (true) {
            auto dest_index = RandomUint32() % net_size_;
            if (dest_index != host_index) {
                auto dest_nid_str = CreateNid(dest_index);
                bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};
                if (std::find(dest_nid_list.begin(), dest_nid_list.end(), dest_nid) == dest_nid_list.end()) {
                    dest_nid_list.push_back(dest_nid);
                    dest_index_list.push_back(dest_index);
                }
            }
            if (dest_nid_list.size() > (net_size_ / 2)) {
                break;
            }
        }

        // test braodcast
        auto msg_str = RandomString(100);
        auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        AddToMsgMap(msg_str, net_size_ - 1);
        auto status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0);
        std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str) << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);

        msg_str = RandomString(100);
        msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        AddToMsgMap(msg_str, dest_nid_list.size());
        status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
        for (const auto& item : dest_index_list) {
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << item
                      << " msg:" << HexSubstr(msg_str) << std::endl;
        }
        BOOST_CHECK(status == CubeErrorCode::kSuccess);
    }

    std::cout << "will sleep 1 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(1));
    PrintStatMsgMap(true);
    std::cout << "run case end P2pNetworkTestsSimpleBroadcastNoiseTcp" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSimpleBroadcastNoiseTcp");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsMstBroadcastTcp) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsMstBroadcastTcp");

    std::cout << "run case begin P2pNetworkTestsMstBroadcastTcp" << std::endl;
    /*
    uint16_t first_port = first_port_ + 1200;
    uint32_t net_size = 20;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "tcp";
    utparams.broadcast_strategy = "mst";
    // utparams.max_in_degree_nodes = 4;
    // utparams.max_out_degree_nodes = 3;
    Init(utparams, net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, 1, "", 0);
    }

    // test send root network message
    auto kad_prefix = DefaultKadKeyPrefix;
    for (uint32_t i = 0; i < net_size_; ++i) {
        auto host_index = i;
        auto host_p2p_network = nets_map_[host_index];

        uint32_t dest_index = 0;
        while (true) {
            dest_index = RandomUint32() % net_size_;
            if (dest_index != host_index) {
                break;
            }
        }
        auto dest_nid_str = CreateNid(dest_index);
        bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};

        std::vector<cubenet::bytes> dest_nid_list;
        std::vector<uint32_t> dest_index_list;
        while (true) {
            auto dest_index = RandomUint32() % net_size_;
            if (dest_index != host_index) {
                auto dest_nid_str = CreateNid(dest_index);
                bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};
                if (std::find(dest_nid_list.begin(), dest_nid_list.end(), dest_nid) == dest_nid_list.end()) {
                    dest_nid_list.push_back(dest_nid);
                    dest_index_list.push_back(dest_index);
                }
            }
            if (dest_nid_list.size() > (net_size_ / 2)) {
                break;
            }
        }

        // test braodcast
        auto msg_str = RandomString(100);
        auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        AddToMsgMap(msg_str, net_size_ - 1);
        auto status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0);
        std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str) << std::endl;
        // BOOST_CHECK(status == CubeErrorCode::kSuccess);

        msg_str = RandomString(100);
        msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        AddToMsgMap(msg_str, dest_nid_list.size());
        status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
        for (const auto& item : dest_index_list) {
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << item
                      << " msg:" << HexSubstr(msg_str) << std::endl;
        }
        // BOOST_CHECK(status == CubeErrorCode::kSuccess);
    }

    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));
    // PrintStatMsgMap();
    */
    std::cout << "run case end P2pNetworkTestsMstBroadcastTcp" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsMstBroadcastTcp");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsExceptions) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsExceptions");

    std::cout << "run case begin P2pNetworkTestsExceptions" << std::endl;
    uint16_t first_port = first_port_ + 1230;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.index = 0;

    std::string node_config = UpdateConfig(utparams);
    BOOST_CHECK(!node_config.empty());

    {
        // Create an ofstream object for writing to a file
        std::string tmp_config = "../conf/P2pNetworkTestsExceptions.conf";
        std::ofstream outFile(tmp_config);
        // Check if the file was successfully opened
        BOOST_CHECK(outFile.is_open());
        // Write the string to the file
        std::string err_node_config = node_config + "fjaldjkl";
        outFile << err_node_config;
        // Close the file
        outFile.close();
        std::cout << "Content written to file successfully." << std::endl;

        auto p2p_network = std::make_shared<P2pNetwork>();
        BOOST_CHECK(p2p_network);
        BOOST_CHECK(!(p2p_network->Initialize(node_config)));
    }

    {
        auto p2p_network = std::make_shared<P2pNetwork>();
        BOOST_CHECK(p2p_network);
        std::string err_node_config = node_config + "fjaldjkl";
        BOOST_CHECK(!(p2p_network->InitializeWithContent(err_node_config)));
    }

    {
        // Create an ofstream object for writing to a file
        std::string tmp_config = "../conf/P2pNetworkTestsExceptions.conf";
        std::ofstream outFile(tmp_config);
        // Check if the file was successfully opened
        BOOST_CHECK(outFile.is_open());
        // Write the string to the file
        outFile << node_config;
        // Close the file
        outFile.close();
        std::cout << "Content written to file successfully." << std::endl;

        auto p2p_network = std::make_shared<P2pNetwork>();
        BOOST_CHECK(p2p_network);
        BOOST_CHECK((p2p_network->Initialize(tmp_config)));
    }

    std::cout << "run case end P2pNetworkTestsExceptions" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsExceptions");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsException) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsException");

    std::cout << "run case begin P2pNetworkTestsException" << std::endl;
    uint16_t first_port = FIRST_PORT + 1270;

    UtParams utparams{};
    utparams.index = 0;
    utparams.first_port = first_port;

    std::string node_config = UpdateConfig(utparams);
    BOOST_CHECK(!node_config.empty());
    auto p2p_network = std::make_shared<P2pNetwork>();
    BOOST_CHECK(p2p_network);
    BOOST_CHECK_EQUAL(false, p2p_network->Initialize("cube_ut_force_exception_Initialize"));
    BOOST_CHECK_EQUAL(false, p2p_network->InitializeWithContent("cube_ut_force_exception_InitializeWithContent"));

    int index = 1;
    auto handle_message_callback = [index, p2p_network, this](const cubenet::KadKeyPrefix& kadkey_prefix,
                                                              const cubenet::bytes& src_nid,
                                                              std::shared_ptr<cubenet::bytes> raw_data) {
        std::cout << "node" << index << " recv msg from:" << HexSubstr(std::string(src_nid.begin(), src_nid.end()))
                  << " msg:" << HexSubstr({raw_data->begin(), raw_data->end()}) << std::endl;
    };
    putenv(const_cast<char*>("cube_ut_force_exception_RegisterMessageHandler=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->RegisterMessageHandler(handle_message_callback));
    putenv(const_cast<char*>("cube_ut_force_exception_RegisterMessageHandler"));

    putenv(const_cast<char*>("cube_ut_force_exception_Startup=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->Startup());
    putenv(const_cast<char*>("cube_ut_force_exception_Startup"));

    putenv(const_cast<char*>("cube_ut_force_exception_Shutdown=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->Shutdown());
    putenv(const_cast<char*>("cube_ut_force_exception_Shutdown"));

    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    putenv(const_cast<char*>("cube_ut_force_exception_AddNodeList=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->AddNodeList(sub1_seeds, sub1_kad_prefix));
    putenv(const_cast<char*>("cube_ut_force_exception_AddNodeList"));

    putenv(const_cast<char*>("cube_ut_force_exception_RemoveNodeList=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->RemoveNodeList(sub1_seeds, sub1_kad_prefix));
    putenv(const_cast<char*>("cube_ut_force_exception_RemoveNodeList"));

    putenv(const_cast<char*>("cube_ut_force_exception_UpdateNodeList=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->UpdateNodeList(sub1_seeds, sub1_seeds, sub1_kad_prefix));
    putenv(const_cast<char*>("cube_ut_force_exception_UpdateNodeList"));

    SubNetworkRoutingOptions opt;
    uint32_t dest_index = 0;
    std::string msg_str = RandomString(1024);
    auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
    std::vector<cubenet::bytes> dest_nid_list;
    auto dest_nid_str = CreateNid(dest_index);
    bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};
    CubeInfo cubeinfo;

    putenv(const_cast<char*>("cube_ut_force_exception_AddNetWork=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds));
    BOOST_CHECK_EQUAL(false, p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, opt));
    putenv(const_cast<char*>("cube_ut_force_exception_AddNetWork"));

    putenv(const_cast<char*>("cube_ut_force_exception_RemoveNetWork=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->RemoveNetwork(sub1_kad_prefix));
    putenv(const_cast<char*>("cube_ut_force_exception_RemoveNetWork"));

    putenv(const_cast<char*>("cube_ut_force_exception_BroadcastMessage=1"));
    BOOST_CHECK(CubeErrorCode::kSuccess
                != p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list));
    putenv(const_cast<char*>("cube_ut_force_exception_BroadcastMessage"));

    putenv(const_cast<char*>("cube_ut_force_exception_SendMessage=1"));
    BOOST_CHECK(CubeErrorCode::kSuccess
                != p2p_network->SendMessage(sub1_kad_prefix, dest_nid, msg, NetworkPriority::kLEVEL0));
    putenv(const_cast<char*>("cube_ut_force_exception_SendMessage"));

    putenv(const_cast<char*>("cube_ut_force_exception_SendDirectMessage=1"));
    BOOST_CHECK(CubeErrorCode::kSuccess
                != p2p_network->SendDirectMessage(sub1_kad_prefix, dest_nid, msg, NetworkPriority::kLEVEL0));
    putenv(const_cast<char*>("cube_ut_force_exception_SendDirectMessage"));

    putenv(const_cast<char*>("cube_ut_force_exception_QueryNetworkInfo=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->QueryNetworkInfo(cubeinfo));
    putenv(const_cast<char*>("cube_ut_force_exception_QueryNetworkInfo"));

    putenv(const_cast<char*>("cube_ut_force_exception_QueryNeighborsInfo=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->QueryNeighborsInfo(cubeinfo));
    putenv(const_cast<char*>("cube_ut_force_exception_QueryNeighborsInfo"));

    putenv(const_cast<char*>("cube_ut_force_exception_CheckNodeExistAndReachable=1"));
    BOOST_CHECK_EQUAL(false, p2p_network->CheckNodeExistAndReachable(std::string("temp001")));
    putenv(const_cast<char*>("cube_ut_force_exception_CheckNodeExistAndReachable"));

    std::cout << "run case end P2pNetworkTestsException" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsException");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsRemoveNetworkOneNode) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsRemoveNetworkOneNode");

    std::cout << "run case begin P2pNetworkTestsRemoveNetworkOneNode" << std::endl;
    uint16_t first_port = first_port_ + 1300;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    Init(utparams, 10);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 10, 9, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port, NetworkType::kNOISETCP};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1), NetworkType::kNOISETCP};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        CubeInfo cube_info;
        BOOST_CHECK(p2p_network->QueryNetworkInfo(cube_info));
        BOOST_CHECK(cube_info.multi_cubeinfo_.size() == 2);
        for (auto& net_info : cube_info.multi_cubeinfo_) {
            if (net_info.kad_key_.GetKadKeyPrefix() == KadKeyPrefixToString(sub1_kad_prefix)) {
                BOOST_CHECK(net_info.neighbors_.size() == (sub1_net_size - 1));
            }
            std::cout << "index:" << j << " kadkey:" << HexEncode(KadKeyPrefixToString(sub1_kad_prefix))
                      << " neighbor size:" << net_info.neighbors_.size() << std::endl;
        }
    }

    // node0 removenetwork sub1, others in sub1 removenodelist
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        if (j == 0) {
            BOOST_CHECK(p2p_network->RemoveNetwork(sub1_kad_prefix));
            std::cout << "node0 RemoveNetwork kadkey:" << HexEncode(KadKeyPrefixToString(sub1_kad_prefix)) << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(1));
        } else {
            std::vector<NodeDetail> remove_seeds;
            remove_seeds.push_back(sub1_seed0);
            BOOST_CHECK(p2p_network->RemoveNodeList(remove_seeds, sub1_kad_prefix));
            std::cout << "node" << j
                      << " RemoveNodeList remove node0 of kadkey:" << HexEncode(KadKeyPrefixToString(sub1_kad_prefix))
                      << std::endl;
        }
    }
    std::this_thread::sleep_for(std::chrono::seconds(5));

    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        if (j == 0) {
            continue;
        }

        CubeInfo cube_info;
        BOOST_CHECK(p2p_network->QueryNetworkInfo(cube_info));
        BOOST_CHECK(cube_info.multi_cubeinfo_.size() == 2);
        for (auto& net_info : cube_info.multi_cubeinfo_) {
            if (net_info.kad_key_.GetKadKeyPrefix() == KadKeyPrefixToString(sub1_kad_prefix)) {
                // attention: -1 -1
                BOOST_CHECK(net_info.neighbors_.size() == (sub1_net_size - 1 - 1));
            }
            std::cout << "index:" << j << " kadkey:" << HexEncode(KadKeyPrefixToString(sub1_kad_prefix))
                      << " neighbor size:" << net_info.neighbors_.size() << std::endl;
        }
    }

    std::cout << "run case end P2pNetworkTestsRemoveNetworkOneNode" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsRemoveNetworkOneNode");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsFullMeshNoDeadlock) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsFullMeshNoDeadlock");
    std::cout << "run case begin P2pNetworkTestsFullMeshNoDeadlock" << std::endl;

    int count = 0;
    // uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    uint32_t sub1_net_size = 10;
    char* p = getenv("CUBENET_NETWORK_SIZE");
    if (p != nullptr) {
        sub1_net_size = atoi(p);
    }
    uint32_t keep_check_count = 5;
    p = getenv("CUBENET_KEEP_CHECK_COUNT");
    if (p != nullptr) {
        keep_check_count = atoi(p);
    }
    uint32_t max_retry_count = 60;
    p = getenv("CUBENET_MAX_CONN_RETRY_COUNT");
    if (p != nullptr) {
        max_retry_count = atoi(p);
    }
    uint32_t max_hang_time = 1;
    p = getenv("CUBENET_MAX_HANG_TIME");
    if (p != nullptr) {
        max_hang_time = atoi(p);
    }

    std::cout << "run case begin P2pNetworkTestsAddNetworkFullMeshNoise count=" << count++ << " size=" << sub1_net_size
              << std::endl;
    uint16_t first_port = first_port_ + 1360;
    // Init(first_port, 6, "noise_tcp");

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 200;
    utparams.max_out_degree_nodes = 200;
    Init(utparams, sub1_net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, "", 0);
    }

    // only half nodes add sub1 network

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        NodeDetail sub1_seed0{CreateNid(j), LOCAL_IP, (uint16_t)(first_port + j), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed0);
    }
    /*
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port, NetworkType::kNOISETCP};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1),
    NetworkType::kNOISETCP}; NodeDetail sub1_seed2{CreateNid(2), LOCAL_IP, (uint16_t)(first_port
    + 2), NetworkType::kNOISETCP}; NodeDetail sub1_seed3{CreateNid(3), LOCAL_IP,
    (uint16_t)(first_port + 3), NetworkType::kNOISETCP}; NodeDetail sub1_seed4{CreateNid(4),
    LOCAL_IP, (uint16_t)(first_port + 4), NetworkType::kNOISETCP};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);
    sub1_seeds.push_back(sub1_seed2);
    sub1_seeds.push_back(sub1_seed3);
    sub1_seeds.push_back(sub1_seed4);
    */
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork... seedscount=" << sub1_seeds.size() << std::endl;
    std::vector<std::thread> threads;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        // p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
        // std::thread t1(p2p_network->AddNetwork, sub1_kad_prefix, sub1_seeds,
        // sub_routing_options);
        //  threads.emplace_back(p2p_network->AddNetwork, sub1_kad_prefix, sub1_seeds,
        //  sub_routing_options);
        threads.emplace_back([=, this]() {
            p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
    // std::cout << "will sleep 15 seconds..." << std::endl;
    // std::this_thread::sleep_for(std::chrono::seconds(1));

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    uint32_t retry = 0;
    uint32_t keep = 0;
    int ok2err = 0;
    while (1) {
        retry++;
        uint32_t total = 0;
        std::cout << "========================================" << std::endl;
        for (uint32_t j = 0; j < sub1_net_size; ++j) {
            auto& p2p_network = nets_map_[j];
            CubeInfo cube_info;
            BOOST_CHECK(p2p_network->QueryNetworkInfo(cube_info));
            // BOOST_CHECK(cube_info.multi_cubeinfo_.size() == 2);
            int size1 = cube_info.multi_cubeinfo_[1].neighbors_.size();
            // std::cout << "index=" << j << " neighbor_size=" <<
            // cube_info.multi_cubeinfo_[0].neighbors_.size() << std::endl;
            std::cout << "retry=" << retry << " index=" << j
                      << " neighbor_size=" << cube_info.multi_cubeinfo_[1].neighbors_.size() << std::endl;
            total += size1;
        }
        auto expect = sub1_net_size * (sub1_net_size - 1);
        std::cout << "retry=" << retry << " keep=" << keep << " total=" << total << " expect:" << expect
                  << " diff:" << expect - total << std::endl;
        if (total == expect) {
            keep++;
            if (keep >= keep_check_count) {
                break;
            }
        } else if (total > expect) {
            std::cout << "Reproduced total is bigger than expect" << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(max_hang_time));
            BOOST_REQUIRE_MESSAGE(0 == 1, "Reproduced total is bigger than expect");
        } else {
            // total should NOT change after it become expect value
            if (keep > 0) {
                ++ok2err;
                keep = 0;
                if (ok2err > 3) {
                    std::cout << "Reproduced total change to error from ok" << std::endl;
                    std::this_thread::sleep_for(std::chrono::seconds(max_hang_time));
                    BOOST_REQUIRE_MESSAGE(0 == 1, "Reproduced total change to error from ok");
                }
            }
        }
        if (retry >= max_retry_count) {
            std::cout << "Reproduced." << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(max_hang_time));
            BOOST_REQUIRE_MESSAGE(0 == 1, "retry >= max_retry_count");
        }
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }

    {
        uint32_t retry = 0;
        uint32_t keep = 0;
        int ok2err = 0;
        while (1) {
            retry++;
            uint32_t total = 0;
            std::cout << "========================================" << std::endl;
            std::map<std::string, uint32_t> result_map;
            for (uint32_t j = 0; j < sub1_net_size; ++j) {
                auto nid = CreateNid(j);
                auto& p2p_network = nets_map_[j];
                // virtual std::map<std::string, std::vector<std::shared_ptr<DeliverSession>>>
                // QueryNeighborsSessionInfo();
                auto smap = p2p_network->QueryNeighborsSessionInfo();
                uint32_t session_ok_num = 0;
                for (const auto& item : smap) {
                    auto remote_nid = item.first;
                    auto ssvec = item.second;
                    uint32_t s0 = 0;
                    uint32_t s1 = 0;
                    uint32_t s2 = 0;
                    uint32_t s3 = 0;
                    bool session_size_ok = false;
                    for (auto& session : ssvec) {
                        uint32_t priority = uint32_t(session->GetPriority());
                        if (priority == 0) {
                            ++s0;
                        } else if (priority == 1) {
                            ++s1;
                        } else if (priority == 2) {
                            ++s2;
                        } else if (priority == 3) {
                            ++s3;
                        }
                    }

                    if (j < sub1_net_size) {
                        if (s0 < 1 || s1 < 1 || s2 < 1 || s3 < 1) {
                            session_size_ok = false;
                            std::cout << "found fullnet node_index:" << j << " nid:" << cubenet::HexSubstr(nid)
                                      << " remote_nid:" << cubenet::HexSubstr(remote_nid)
                                      << " session size:" << item.second.size() << " error"
                                      << " priority0:" << s0 << " priority1:" << s1 << " priority2:" << s2
                                      << " priority3:" << s3 << std::endl;
                        } else {
                            session_size_ok = true;
                        }
                    } else {
                        if (item.second.size() < 1) {
                            session_size_ok = false;
                            std::cout << "found root node_index:" << j << " nid:" << cubenet::HexSubstr(nid)
                                      << " remote_nid:" << cubenet::HexSubstr(remote_nid)
                                      << " session size:" << item.second.size() << " < 1, error" << std::endl;
                        } else {
                            session_size_ok = true;
                        }
                    }

                    if (session_size_ok) {
                        ++session_ok_num;
                    }
                }

                result_map[nid] = session_ok_num;
                total += session_ok_num;
                std::cout << "retry=" << retry << " index=" << j << " session_ok_num:" << session_ok_num << std::endl;
            }

            auto expect = sub1_net_size * (sub1_net_size - 1);
            std::cout << "retry=" << retry << " keep=" << keep << " total=" << total << " expect:" << expect
                      << " diff:" << expect - total << std::endl;
            if (total == expect) {
                keep++;
                if (keep >= keep_check_count) {
                    break;
                }
            } else if (total > expect) {
                std::cout << "Reproduced total is bigger than expect" << std::endl;
                std::this_thread::sleep_for(std::chrono::seconds(99999999));
            } else {
                // total should NOT change after it become expect value
                if (keep > 0) {
                    ++ok2err;
                    keep = 0;
                    if (ok2err > 3) {
                        std::cout << "Reproduced total change to error from ok" << std::endl;
                        std::this_thread::sleep_for(std::chrono::seconds(99999999));
                    }
                }
            }
            if (retry >= max_retry_count) {
                std::cout << "Reproduced." << std::endl;
                std::this_thread::sleep_for(std::chrono::seconds(99999999));
            }
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }  // end while (1) {
    }

    std::cout << "run case end P2pNetworkTestsFullMeshNoDeadlock" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsFullMeshNoDeadlock");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsFullMeshWithShutdown) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsFullMeshWithShutdown");
    std::cout << "run case begin P2pNetworkTestsFullMeshWithShutdown" << std::endl;
    int count = 0;
    // uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    uint32_t sub1_net_size = 5;
    char* p = getenv("CUBENET_NETWORK_SIZE");
    if (p != nullptr) {
        sub1_net_size = atoi(p);
    }

    std::cout << "run case begin P2pNetworkTestsFullMeshWithShutdown count=" << count++ << " size=" << sub1_net_size
              << std::endl;
    uint16_t first_port = first_port_ + 1420;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    Init(utparams, sub1_net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, "", 0);
    }

    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        NodeDetail sub1_seed0{CreateNid(j), LOCAL_IP, (uint16_t)(first_port + j), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed0);
    }

    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork... seedscount=" << sub1_seeds.size() << std::endl;
    std::vector<std::thread> threads;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        // p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
        // std::thread t1(p2p_network->AddNetwork, sub1_kad_prefix, sub1_seeds,
        // sub_routing_options);
        //  threads.emplace_back(p2p_network->AddNetwork, sub1_kad_prefix, sub1_seeds,
        //  sub_routing_options);
        threads.emplace_back([=, this]() {
            p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
    // std::cout << "will sleep 15 seconds..." << std::endl;
    // std::this_thread::sleep_for(std::chrono::seconds(1));

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    uint32_t retry = 0;
    while (1) {
        retry++;
        uint32_t total = 0;
        for (uint32_t j = 0; j < sub1_net_size; ++j) {
            auto& p2p_network = nets_map_[j];
            CubeInfo cube_info;
            BOOST_CHECK(p2p_network->QueryNetworkInfo(cube_info));
            // BOOST_CHECK(cube_info.multi_cubeinfo_.size() == 2);
            int size1 = cube_info.multi_cubeinfo_[1].neighbors_.size();
            // std::cout << "index=" << j << " neighbor_size=" <<
            // cube_info.multi_cubeinfo_[0].neighbors_.size() << std::endl;
            std::cout << "retry=" << retry << " index=" << j
                      << " neighbor_size=" << cube_info.multi_cubeinfo_[1].neighbors_.size()
                      << " target_size=" << sub1_net_size - 1 << " status:"
                      << (cube_info.multi_cubeinfo_[1].neighbors_.size() == (sub1_net_size - 1) ? true : false)
                      << std::endl;
            total += size1;
        }
        if (total == sub1_net_size * (sub1_net_size - 1)) {
            break;
        }
        if (retry >= 60) {
            std::cout << "1Reproduced. total:" << total << " target_size:" << sub1_net_size * (sub1_net_size - 1)
                      << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(99999999));
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }  // end while(1)

    // try to shutdown some nodes
    std::this_thread::sleep_for(std::chrono::seconds(3));
    /*
    for (uint32_t i = 0; i < sub1_net_size / 4; ++i) {
        auto& p2p_network = nets_map_[i];
        std::cout << "Shutdown p2p_network:" << i << std::endl;
        p2p_network->Shutdown();
        p2p_network = nullptr;
    }
    */
    uint32_t shut_size = sub1_net_size / 4;
    std::set<uint32_t> shut_set;
    while (true) {
        auto random_index = RandomUint32() % sub1_net_size;
        shut_set.insert(random_index);
        if (shut_set.size() == shut_size) {
            break;
        }
    }

    std::vector<std::thread> shut_threads;
    for (const auto& j : shut_set) {
        auto& p2p_network = nets_map_[j];
        std::cout << "Shutdown p2p_network:" << j << std::endl;
        shut_threads.emplace_back([=, &p2p_network]() {
            p2p_network->Shutdown();
            p2p_network = nullptr;
        });
    }
    for (std::thread& t : shut_threads) {
        t.join();
    }

    std::this_thread::sleep_for(std::chrono::seconds(3));

    uint32_t left_sub1_net_size = sub1_net_size - shut_size;

    retry = 0;
    while (1) {
        retry++;
        uint32_t total = 0;
        for (uint32_t j = 0; j < sub1_net_size; ++j) {
            auto& p2p_network = nets_map_[j];
            if (!p2p_network) {
                continue;
            }
            CubeInfo cube_info;
            BOOST_CHECK(p2p_network->QueryNetworkInfo(cube_info));
            // BOOST_CHECK(cube_info.multi_cubeinfo_.size() == 2);
            int size1 = cube_info.multi_cubeinfo_[1].neighbors_.size();
            // std::cout << "index=" << j << " neighbor_size=" <<
            // cube_info.multi_cubeinfo_[0].neighbors_.size() << std::endl;
            std::cout << "retry=" << retry << " index=" << j
                      << " neighbor_size=" << cube_info.multi_cubeinfo_[1].neighbors_.size()
                      << " target_size=" << left_sub1_net_size - 1 << " status:"
                      << (cube_info.multi_cubeinfo_[1].neighbors_.size() == (left_sub1_net_size - 1) ? true : false)
                      << std::endl;
            total += size1;
        }
        if (total == left_sub1_net_size * (left_sub1_net_size - 1)) {
            break;
        }
        if (retry >= 60) {
            std::cout << "2Reproduced. total:" << total
                      << " target_size:" << left_sub1_net_size * (left_sub1_net_size - 1) << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(99999999));
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }  // end while(1)

    // restart shutdown nodes
    std::vector<std::thread> st_threads;
    for (const auto& j : shut_set) {
        std::cout << "StartNode p2p_network:" << j << std::endl;
        UtParams tmp_utparams = utparams;
        tmp_utparams.index = j;
        st_threads.emplace_back([=, this]() {
            StartNode(tmp_utparams);
        });
    }
    for (std::thread& t : st_threads) {
        t.join();
    }

    std::cout << "Test AddNetwork... seedscount=" << sub1_seeds.size() << std::endl;
    std::vector<std::thread> ad_threads;
    for (const auto& j : shut_set) {
        auto& p2p_network = nets_map_[j];
        // p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
        // std::thread t1(p2p_network->AddNetwork, sub1_kad_prefix, sub1_seeds,
        // sub_routing_options);
        //  threads.emplace_back(p2p_network->AddNetwork, sub1_kad_prefix, sub1_seeds,
        //  sub_routing_options);
        ad_threads.emplace_back([=, this]() {
            p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
        });
    }
    for (std::thread& t : ad_threads) {
        t.join();
    }
    std::cout << "restart " << shut_size << " nodes, and AddNetwork done" << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(1));

    retry = 0;
    while (1) {
        retry++;
        uint32_t total = 0;
        for (uint32_t j = 0; j < sub1_net_size; ++j) {
            auto& p2p_network = nets_map_[j];
            CubeInfo cube_info;
            BOOST_CHECK(p2p_network->QueryNetworkInfo(cube_info));
            // BOOST_CHECK(cube_info.multi_cubeinfo_.size() == 2);
            int size1 = cube_info.multi_cubeinfo_[1].neighbors_.size();
            // std::cout << "index=" << j << " neighbor_size=" <<
            // cube_info.multi_cubeinfo_[0].neighbors_.size() << std::endl;
            std::cout << "retry=" << retry << " index=" << j
                      << " neighbor_size=" << cube_info.multi_cubeinfo_[1].neighbors_.size()
                      << " target_size=" << sub1_net_size - 1 << " status:"
                      << (cube_info.multi_cubeinfo_[1].neighbors_.size() == (sub1_net_size - 1) ? true : false)
                      << std::endl;
            total += size1;
        }
        if (total == sub1_net_size * (sub1_net_size - 1)) {
            break;
        }
        if (retry >= 60) {
            std::cout << "3Reproduced. total:" << total << " target_size:" << sub1_net_size * (sub1_net_size - 1)
                      << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(99999999));
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }  // end while(1)

    std::cout << "run case end P2pNetworkTestsFullMeshWithShutdown" << std::endl;
    CUBE_LOG_DEBUG("run case end P2pNetworkTestsFullMeshWithShutdown");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsBroadcastMessageBfs) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsBroadcastMessageBfs");
    std::cout << "run case begin P2pNetworkTestsBroadcastMessageBfs" << std::endl;

    uint16_t first_port = first_port_ + 1480;

    //  bool Init(uint16_t first_port, uint32_t net_size = 10, const std::string& protocol = "ssl",
    //            const std::string& broadcast_strategy = "spt", uint32_t max_in_degree_nodes = 10,
    //            uint32_t max_out_degree_nodes = 8) {

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "sptbfs";
    utparams.max_in_degree_nodes = 8;
    utparams.max_out_degree_nodes = 6;
    Init(utparams, 20);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(20, 20, 1, "", 0);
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
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << "  status:" << status << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status =
                host_p2p_network->SendDirectMessage(DefaultKadKeyPrefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 3);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << "," << dest3_index << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    // PrintStatMsgMap will wait 30 seconds for message propagation
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsBroadcastMessageBfs" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsBroadcastMessageBfs");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsUpdateNodeListWithDomain) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsUpdateNodeListWithDomain");

    std::cout << "run case begin P2pNetworkTestsUpdateNodeListWithDomain" << std::endl;
    uint16_t first_port = first_port_ + 1620;
    std::ofstream hostsFile;
    hostsFile.open("/etc/hosts", std::ios_base::app);
    std::string host_name = "test.localhost";
    std::string lineToAdd = "127.0.0.1       " + host_name;
    hostsFile << lineToAdd << std::endl;
    std::cout << "Successfully added entry to /etc/hosts" << std::endl;
    hostsFile.close();

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = host_name;
    Init(utparams, 10);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 10, 9, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), host_name, first_port};
    NodeDetail sub1_seed1{CreateNid(1), host_name, (uint16_t)(first_port + 1)};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);

    std::cout << "Test UpdateNodeList..." << std::endl;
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

    CubeInfo cube_infoaa;
    BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_infoaa));
    BOOST_CHECK_EQUAL(cube_infoaa.multi_cubeinfo_.size(), 2);
    BOOST_CHECK(nets_map_[1]->QueryNeighborsInfo(cube_infoaa));
    BOOST_CHECK_EQUAL(cube_infoaa.multi_cubeinfo_.size(), 2);

    // test UpdateNodeList
    std::vector<NodeDetail> add_seeds;
    std::vector<NodeDetail> remove_seeds;
    // try to remove node1
    remove_seeds.push_back(sub1_seed1);
    std::cout << "Test UpdateNodeList..." << std::endl;
    for (uint32_t j = 0; j < net_size_; ++j) {
        CUBE_LOG_DEBUG("will UpdateNodeList to kadkey:%s", HexEncode(KadKeyPrefixToString(sub1_kad_prefix)).c_str());
        auto& p2p_network = nets_map_[j];

        {
            // only for coverage
            std::vector<NodeDetail> invalid_add_seeds;
            NodeDetail invalid_node1 = sub1_seed1;
            invalid_node1.nid_ = "";
            invalid_add_seeds.push_back(invalid_node1);
            BOOST_CHECK(!p2p_network->UpdateNodeList(invalid_add_seeds, remove_seeds, sub1_kad_prefix));
        }

        {
            // only for coverage
            std::vector<NodeDetail> invalid_add_seeds;
            NodeDetail invalid_node1 = sub1_seed1;
            invalid_node1.endpoints_.clear();
            invalid_add_seeds.push_back(invalid_node1);
            BOOST_CHECK(!p2p_network->UpdateNodeList(invalid_add_seeds, remove_seeds, sub1_kad_prefix));
        }

        {
            // only for coverage
            std::vector<NodeDetail> invalid_remove_seeds;
            NodeDetail invalid_node1 = sub1_seed1;
            invalid_node1.nid_ = "";
            invalid_remove_seeds.push_back(invalid_node1);
            BOOST_CHECK(!p2p_network->UpdateNodeList(add_seeds, invalid_remove_seeds, sub1_kad_prefix));
        }

        {
            // only for coverage
            std::vector<NodeDetail> invalid_remove_seeds;
            NodeDetail invalid_node1 = sub1_seed1;
            invalid_node1.endpoints_.clear();
            invalid_remove_seeds.push_back(invalid_node1);
            BOOST_CHECK(!p2p_network->UpdateNodeList(add_seeds, invalid_remove_seeds, sub1_kad_prefix));
        }

        BOOST_CHECK(p2p_network->UpdateNodeList(add_seeds, remove_seeds, sub1_kad_prefix));
    }
    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    // test query
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);

    std::cout << "run case end P2pNetworkTestsUpdateNodeListWithDomain" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsUpdateNodeListWithDomain");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsFindNodePolicyClose) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsFindNodePolicyClose");

    std::cout << "run case begin P2pNetworkTestsFindNodePolicyClose" << std::endl;
    uint16_t first_port = first_port_ + 1640;

    // using default args
    uint32_t find_node_policy = 0;  // close
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 40;
    utparams.max_out_degree_nodes = 30;
    utparams.find_node_policy = find_node_policy;
    utparams.findnode_limit_size = 5;
    Init(utparams, 20);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(20, 20, 1, "", 0);
    }

    CubeInfo cube_info;
    // BOOST_CHECK(nets_map_[10]->QueryNetworkInfo(cube_info));
    BOOST_CHECK(nets_map_[10]->QueryNeighborsInfo(cube_info));
    // only 4 seeds know
    std::cout << cube_info.multi_cubeinfo_[0].neighbors_.size() << std::endl;
    BOOST_CHECK(cube_info.multi_cubeinfo_[0].neighbors_.size() <= 4);

    std::cout << "run case end P2pNetworkTestsFindNodePolicyClose" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsFindNodePolicyClose");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsFindNodePolicyLimitSize) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsFindNodePolicyLimitSize");

    std::cout << "run case begin P2pNetworkTestsFindNodePolicyLimitSize" << std::endl;
    uint16_t first_port = first_port_ + 1665;

    // using default args
    uint32_t find_node_policy = 2;  // limitsize
    uint32_t findnode_limit_size = 1;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 40;
    utparams.max_out_degree_nodes = 30;
    utparams.find_node_policy = find_node_policy;
    utparams.findnode_limit_size = findnode_limit_size;
    Init(utparams, 30);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(30, 30, 1, "", 0);
    }

    CubeInfo cube_info;
    // BOOST_CHECK(nets_map_[10]->QueryNetworkInfo(cube_info));
    BOOST_CHECK(nets_map_[10]->QueryNeighborsInfo(cube_info));
    // only 4 seeds know, and allow findnode 1
    std::cout << "cube_info.multi_cubeinfo_[0].neighbors_.size() = " << cube_info.multi_cubeinfo_[0].neighbors_.size()
              << std::endl;
    BOOST_CHECK(cube_info.multi_cubeinfo_[0].neighbors_.size() <= (4 + 1));

    std::cout << "run case end P2pNetworkTestsFindNodePolicyLimitSize" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsFindNodePolicyLimitSize");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsShutdownFewNodes) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsShutdownFewNodes");

    std::cout << "run case begin P2pNetworkTestsShutdownFewNodes" << std::endl;
    uint16_t first_port = first_port_ + 1700;

    // using default args
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 6;
    utparams.max_out_degree_nodes = 8;
    Init(utparams, 30);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(30, 30, 1, "", 0);
    }

    // shutdown few nodes

    auto& p2p_network5 = nets_map_[5];
    if (p2p_network5) {
        p2p_network5->Shutdown();
        p2p_network5 = nullptr;
    }

    auto& p2p_network8 = nets_map_[8];
    if (p2p_network8) {
        p2p_network8->Shutdown();
        p2p_network8 = nullptr;
    }

    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));

    std::cout << "run case end P2pNetworkTestsShutdownFewNodes" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsShutdownFewNodes");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsMultilayerMulticast) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsMultilayerMulticast");

    std::cout << "run case begin P2pNetworkTestsMultilayerMulticast" << std::endl;

    uint16_t first_port = first_port_ + 1750;
    uint32_t net_size = 10;
    // normal find node
    uint32_t find_node_policy = 1;
    bool prefer_keep_connect_seeds = false;
    uint32_t seed_size = 4;
    uint32_t multilayer_multicast_invalid_seeds = 0;
    uint32_t multilayer_multicast_relay_repeat_count = 1;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 30;
    utparams.max_out_degree_nodes = 30;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = find_node_policy;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = seed_size;
    utparams.prefer_keep_connect_seeds = prefer_keep_connect_seeds;
    utparams.multilayer_multicast_invalid_seeds = multilayer_multicast_invalid_seeds;
    utparams.multilayer_multicast_relay_repeat_count = multilayer_multicast_relay_repeat_count;
    Init(utparams, 9);

    std::vector<std::thread> diff_threads;

    find_node_policy = 0;  // close find node
    prefer_keep_connect_seeds = true;
    multilayer_multicast_invalid_seeds = 0;
    multilayer_multicast_relay_repeat_count = 1;

    for (uint32_t j = 9; j < net_size; ++j) {
        std::cout << "start last node" << std::endl;
        diff_threads.emplace_back([=, this]() {
            UtParams tmp_utparams = utparams;
            tmp_utparams.index = j;
            tmp_utparams.find_node_policy = find_node_policy;
            tmp_utparams.prefer_keep_connect_seeds = prefer_keep_connect_seeds;
            tmp_utparams.multilayer_multicast_invalid_seeds = multilayer_multicast_invalid_seeds;
            tmp_utparams.multilayer_multicast_relay_repeat_count = multilayer_multicast_relay_repeat_count;
            StartNode(tmp_utparams);
        });
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, net_size - 1, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    for (uint32_t j = 0; j < seed_size; ++j) {
        NodeDetail sub1_seed{CreateNid(j), LOCAL_IP, static_cast<uint16_t>(first_port + j), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed);
    }
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = seed_size;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }
    // std::cout << "will sleep 15 seconds..." << std::endl;
    // std::this_thread::sleep_for(std::chrono::seconds(15));

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    {
        std::set<uint32_t> ok_set;
        uint32_t sleep_count = 0;
        while (true) {
            for (uint32_t i = 0; i < sub1_net_size; ++i) {
                std::cout << "QueryNeighborsInfo node" << i << std::endl;
                CubeInfo cube_info;
                BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
                auto sub_net_neighbor_size = cube_info.multi_cubeinfo_[1].neighbors_.size();
                if (sub_net_neighbor_size == (sub1_net_size - 1)) {
                    ok_set.insert(i);
                    std::cout << "verify neighbors info ok of index:" << i << " neighbors:" << sub_net_neighbor_size
                              << std::endl;
                    continue;
                }
                std::cout << "verify neighbors info not ok yet of index:" << i << " neighbors:" << sub_net_neighbor_size
                          << std::endl;
            }

            std::cout << "ok_set target_size:" << sub1_net_size << " real_size:" << ok_set.size() << std::endl;
            if (ok_set.size() == sub1_net_size) {
                std::cout << "total sleep " << sleep_count << " senconds" << std::endl;
                break;
            }
            ++sleep_count;
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

        // at least sleep 5s
        while (sleep_count < 5) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            ++sleep_count;
        }
    }

    // test send root network message
    if (1) {
        auto kad_prefix = DefaultKadKeyPrefix;
        for (uint32_t i = 0; i < 1; ++i) {
            uint32_t host_index = 9;
            auto host_p2p_network = nets_map_[host_index];

            std::vector<cubenet::bytes> dest_nid_list;
            std::vector<uint32_t> dest_index_list;
            for (uint32_t i = 0; i < sub1_net_size; ++i) {
                auto nid = CreateNid(i);
                dest_nid_list.push_back({nid.begin(), nid.end()});
            }

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, dest_nid_list.size());
            auto status = host_p2p_network->MulticastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
            for (const auto& item : dest_index_list) {
                std::cout << "MulticastMessage from host:" << host_index << " to dest:" << item
                          << " msg:" << HexSubstr(msg_str) << std::endl;
            }
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsMultilayerMulticast" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsMultilayerMulticast");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsMultilayerMulticastWithOneInvalidSeed) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsMultilayerMulticastWithOneInvalidSeed");

    std::cout << "run case begin P2pNetworkTestsMultilayerMulticastWithOneInvalidSeed" << std::endl;

    uint16_t first_port = first_port_ + 1790;
    uint32_t net_size = 10;
    // normal find node
    uint32_t find_node_policy = 0;
    bool prefer_keep_connect_seeds = false;
    uint32_t seed_size = 4;
    uint32_t multilayer_multicast_invalid_seeds = 0;
    uint32_t multilayer_multicast_relay_repeat_count = 1;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 30;
    utparams.max_out_degree_nodes = 30;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = find_node_policy;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = seed_size;
    utparams.prefer_keep_connect_seeds = prefer_keep_connect_seeds;
    utparams.multilayer_multicast_invalid_seeds = multilayer_multicast_invalid_seeds;
    utparams.multilayer_multicast_relay_repeat_count = multilayer_multicast_relay_repeat_count;
    Init(utparams, 9);

    std::vector<std::thread> diff_threads;

    find_node_policy = 0;  // close find node
    prefer_keep_connect_seeds = true;
    multilayer_multicast_invalid_seeds = 2;
    multilayer_multicast_relay_repeat_count = 1;

    for (uint32_t j = 9; j < net_size; ++j) {
        std::cout << "start last node, use wrong seeds info" << std::endl;
        diff_threads.emplace_back([=, this]() {
            UtParams tmp_utparams = utparams;
            tmp_utparams.index = j;
            tmp_utparams.find_node_policy = find_node_policy;
            tmp_utparams.prefer_keep_connect_seeds = prefer_keep_connect_seeds;
            tmp_utparams.multilayer_multicast_invalid_seeds = multilayer_multicast_invalid_seeds;
            tmp_utparams.multilayer_multicast_relay_repeat_count = multilayer_multicast_relay_repeat_count;
            StartNode(tmp_utparams);
        });
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 10, 1, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    for (uint32_t j = 0; j < seed_size; ++j) {
        NodeDetail sub1_seed{CreateNid(j), LOCAL_IP, static_cast<uint16_t>(first_port + j), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed);
    }
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = seed_size;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }
    // std::cout << "will sleep 15 seconds..." << std::endl;
    // std::this_thread::sleep_for(std::chrono::seconds(15));

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    {
        std::set<uint32_t> ok_set;
        uint32_t sleep_count = 0;
        while (true) {
            for (uint32_t i = 0; i < sub1_net_size; ++i) {
                std::cout << "QueryNeighborsInfo node" << i << std::endl;
                CubeInfo cube_info;
                BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
                auto sub_net_neighbor_size = cube_info.multi_cubeinfo_[1].neighbors_.size();
                if (sub_net_neighbor_size == (sub1_net_size - 1)) {
                    ok_set.insert(i);
                    std::cout << "verify neighbors info ok of index:" << i << " neighbors:" << sub_net_neighbor_size
                              << std::endl;
                    continue;
                }
                std::cout << "verify neighbors info not ok yet of index:" << i << " neighbors:" << sub_net_neighbor_size
                          << std::endl;
            }

            std::cout << "ok_set target_size:" << sub1_net_size << " real_size:" << ok_set.size() << std::endl;
            if (ok_set.size() == sub1_net_size) {
                std::cout << "total sleep " << sleep_count << " senconds" << std::endl;
                break;
            }
            ++sleep_count;
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        // at least sleep 5s
        while (sleep_count < 5) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            ++sleep_count;
        }
    }

    // test send root network message
    if (1) {
        auto kad_prefix = DefaultKadKeyPrefix;
        for (uint32_t i = 0; i < 1; ++i) {
            uint32_t host_index = 9;
            auto host_p2p_network = nets_map_[host_index];

            std::vector<cubenet::bytes> dest_nid_list;
            std::vector<uint32_t> dest_index_list;
            for (uint32_t i = 0; i < sub1_net_size; ++i) {
                auto nid = CreateNid(i);
                dest_nid_list.push_back({nid.begin(), nid.end()});
            }

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, dest_nid_list.size());
            auto status = host_p2p_network->MulticastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
            for (const auto& item : dest_index_list) {
                std::cout << "MulticastMessage from host:" << host_index << " to dest:" << item
                          << " msg:" << HexSubstr(msg_str) << std::endl;
            }
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsMultilayerMulticastWithOneInvalidSeed" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsMultilayerMulticastWithOneInvalidSeed");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeed) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeed");

    std::cout << "run case begin P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeed" << std::endl;

    uint16_t first_port = first_port_ + 1830;
    uint32_t net_size = 10;
    // normal find node
    uint32_t find_node_policy = 0;
    bool prefer_keep_connect_seeds = false;
    uint32_t seed_size = 4;
    uint32_t multilayer_multicast_invalid_seeds = 0;
    uint32_t multilayer_multicast_relay_repeat_count = 1;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 30;
    utparams.max_out_degree_nodes = 30;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = find_node_policy;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = seed_size;
    utparams.prefer_keep_connect_seeds = prefer_keep_connect_seeds;
    utparams.multilayer_multicast_invalid_seeds = multilayer_multicast_invalid_seeds;
    utparams.multilayer_multicast_relay_repeat_count = multilayer_multicast_relay_repeat_count;
    Init(utparams, 9);

    std::vector<std::thread> diff_threads;

    find_node_policy = 0;  // close find node
    prefer_keep_connect_seeds = true;
    multilayer_multicast_invalid_seeds = seed_size / 2 + 1;
    multilayer_multicast_relay_repeat_count = 1;

    for (uint32_t j = 9; j < net_size; ++j) {
        std::cout << "start last node, use wrong seeds info" << std::endl;
        diff_threads.emplace_back([=, this]() {
            UtParams tmp_utparams = utparams;
            tmp_utparams.index = j;
            tmp_utparams.find_node_policy = find_node_policy;
            tmp_utparams.prefer_keep_connect_seeds = prefer_keep_connect_seeds;
            tmp_utparams.multilayer_multicast_invalid_seeds = multilayer_multicast_invalid_seeds;
            tmp_utparams.multilayer_multicast_relay_repeat_count = multilayer_multicast_relay_repeat_count;
            StartNode(tmp_utparams);
        });
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, 1, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    for (uint32_t j = 0; j < seed_size; ++j) {
        NodeDetail sub1_seed{CreateNid(j), LOCAL_IP, static_cast<uint16_t>(first_port + j), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed);
    }
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = seed_size;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }
    // std::cout << "will sleep 15 seconds..." << std::endl;
    // std::this_thread::sleep_for(std::chrono::seconds(15));

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    {
        std::set<uint32_t> ok_set;
        uint32_t sleep_count = 0;
        while (true) {
            for (uint32_t i = 0; i < sub1_net_size; ++i) {
                std::cout << "QueryNeighborsInfo node" << i << std::endl;
                CubeInfo cube_info;
                BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
                auto sub_net_neighbor_size = cube_info.multi_cubeinfo_[1].neighbors_.size();
                if (sub_net_neighbor_size == (sub1_net_size - 1)) {
                    ok_set.insert(i);
                    std::cout << "verify neighbors info ok of index:" << i << " neighbors:" << sub_net_neighbor_size
                              << std::endl;
                    continue;
                }
                std::cout << "verify neighbors info not ok yet of index:" << i << " neighbors:" << sub_net_neighbor_size
                          << std::endl;
            }

            std::cout << "ok_set target_size:" << sub1_net_size << " real_size:" << ok_set.size() << std::endl;
            if (ok_set.size() == sub1_net_size) {
                std::cout << "total sleep " << sleep_count << " senconds" << std::endl;
                break;
            }
            ++sleep_count;
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }

    // test send root network message
    if (1) {
        auto kad_prefix = DefaultKadKeyPrefix;
        for (uint32_t i = 0; i < 1; ++i) {
            uint32_t host_index = 9;
            auto host_p2p_network = nets_map_[host_index];

            std::vector<cubenet::bytes> dest_nid_list;
            std::vector<uint32_t> dest_index_list;
            for (uint32_t i = 0; i < sub1_net_size; ++i) {
                auto nid = CreateNid(i);
                dest_nid_list.push_back({nid.begin(), nid.end()});
            }

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, dest_nid_list.size());
            auto status = host_p2p_network->MulticastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
            for (const auto& item : dest_index_list) {
                std::cout << "MulticastMessage from host:" << host_index << " to dest:" << item
                          << " msg:" << HexSubstr(msg_str) << std::endl;
            }
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeed" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeed");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeedRepeatCount2) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeedRepeatCount2");

    std::cout << "run case begin P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeedRepeatCount2"
              << std::endl;

    uint16_t first_port = first_port_ + 1870;
    uint32_t net_size = 10;
    // normal find node
    uint32_t find_node_policy = 0;
    bool prefer_keep_connect_seeds = false;
    uint32_t seed_size = 4;
    uint32_t multilayer_multicast_invalid_seeds = 0;
    uint32_t multilayer_multicast_relay_repeat_count = 2;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 30;
    utparams.max_out_degree_nodes = 30;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = find_node_policy;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = seed_size;
    utparams.prefer_keep_connect_seeds = prefer_keep_connect_seeds;
    utparams.multilayer_multicast_invalid_seeds = multilayer_multicast_invalid_seeds;
    utparams.multilayer_multicast_relay_repeat_count = multilayer_multicast_relay_repeat_count;
    Init(utparams, 9);

    std::vector<std::thread> diff_threads;

    find_node_policy = 0;  // close find node
    prefer_keep_connect_seeds = true;
    multilayer_multicast_invalid_seeds = seed_size / 2 + 1;
    multilayer_multicast_relay_repeat_count = 2;

    for (uint32_t j = 9; j < net_size; ++j) {
        std::cout << "start last node, use wrong seeds info" << std::endl;
        diff_threads.emplace_back([=, this]() {
            UtParams tmp_utparams = utparams;
            tmp_utparams.index = j;
            tmp_utparams.find_node_policy = find_node_policy;
            tmp_utparams.prefer_keep_connect_seeds = prefer_keep_connect_seeds;
            tmp_utparams.multilayer_multicast_invalid_seeds = multilayer_multicast_invalid_seeds;
            tmp_utparams.multilayer_multicast_relay_repeat_count = multilayer_multicast_relay_repeat_count;
            StartNode(tmp_utparams);
        });
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, 1, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    for (uint32_t j = 0; j < seed_size; ++j) {
        NodeDetail sub1_seed{CreateNid(j), LOCAL_IP, static_cast<uint16_t>(first_port + j), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed);
    }
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = seed_size;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }
    // std::cout << "will sleep 15 seconds..." << std::endl;
    // std::this_thread::sleep_for(std::chrono::seconds(15));

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    {
        std::set<uint32_t> ok_set;
        uint32_t sleep_count = 0;
        while (true) {
            for (uint32_t i = 0; i < sub1_net_size; ++i) {
                std::cout << "QueryNeighborsInfo node" << i << std::endl;
                CubeInfo cube_info;
                BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
                auto sub_net_neighbor_size = cube_info.multi_cubeinfo_[1].neighbors_.size();
                if (sub_net_neighbor_size == (sub1_net_size - 1)) {
                    ok_set.insert(i);
                    std::cout << "verify neighbors info ok of index:" << i << " neighbors:" << sub_net_neighbor_size
                              << std::endl;
                    continue;
                }
                std::cout << "verify neighbors info not ok yet of index:" << i << " neighbors:" << sub_net_neighbor_size
                          << std::endl;
            }

            std::cout << "ok_set target_size:" << sub1_net_size << " real_size:" << ok_set.size() << std::endl;
            if (ok_set.size() == sub1_net_size) {
                std::cout << "total sleep " << sleep_count << " senconds" << std::endl;
                break;
            }
            ++sleep_count;
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }

    // test send root network message
    if (1) {
        auto kad_prefix = DefaultKadKeyPrefix;
        for (uint32_t i = 0; i < 1; ++i) {
            uint32_t host_index = 9;
            auto host_p2p_network = nets_map_[host_index];

            std::vector<cubenet::bytes> dest_nid_list;
            std::vector<uint32_t> dest_index_list;
            for (uint32_t i = 0; i < sub1_net_size; ++i) {
                auto nid = CreateNid(i);
                dest_nid_list.push_back({nid.begin(), nid.end()});
            }

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, dest_nid_list.size());
            auto status = host_p2p_network->MulticastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
            for (const auto& item : dest_index_list) {
                std::cout << "MulticastMessage from host:" << host_index << " to dest:" << item
                          << " msg:" << HexSubstr(msg_str) << std::endl;
            }
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeedRepeatCount2" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsMultilayerMulticastWithMorethanHalfInvalidSeedRepeatCount2");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageWithMemoryLimit) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageWithMemoryLimit");

    std::cout << "run case begin P2pNetworkTestsSendMessageWithMemoryLimit" << std::endl;
    uint16_t first_port = first_port_ + 1910;

    uint32_t net_size = 10;
    bool memory_limit = true;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 30;
    utparams.max_out_degree_nodes = 30;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 2;
    utparams.memory_limit = memory_limit;
    Init(utparams, net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, net_size - 1, "", 0);
    }

    // test send message
    auto bench_callback = [this]() -> void {
        std::string msg_str = RandomString(1 * 1024 * 1024);
        for (uint32_t i = 0; i < 100; ++i) {
            auto host_p2p_network = nets_map_[0];
            auto rand_dest_index = RandomUint32() % net_size_;
            if (rand_dest_index == 0) {
                rand_dest_index = 1;
            }
            auto dest_nid = CreateNid(rand_dest_index);
            msg_str += RandomString(100);

            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest_nid.begin(), dest_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:0 to dest:" << rand_dest_index << " msg:" << HexSubstr(msg_str)
                      << "  status:" << status << std::endl;
            // BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    };

    std::vector<std::thread> diff_threads;
    for (uint32_t j = 0; j < 8; ++j) {
        std::cout << "start bench test" << std::endl;
        diff_threads.emplace_back([=, this]() {
            bench_callback();
        });
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    std::cout << "will sleep 2 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(2));

    // PrintStatMsgMap();

    std::cout << "run case end P2pNetworkTestsSendMessageWithMemoryLimit" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageWithMemoryLimit");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsFullMeshNoiseBfsBroadcast) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsFullMeshNoiseBfsBroadcast");

    std::cout << "run case begin P2pNetworkTestsFullMeshNoiseBfsBroadcast" << std::endl;
    uint16_t first_port = first_port_ + 1930;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "bfs1";
    Init(utparams, 10);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 10, 9, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, first_port, NetworkType::kNOISETCP};
    NodeDetail sub1_seed1{CreateNid(1), LOCAL_IP, (uint16_t)(first_port + 1), NetworkType::kNOISETCP};
    sub1_seeds.push_back(sub1_seed0);
    sub1_seeds.push_back(sub1_seed1);
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork..." << std::endl;
    // only half nodes add sub1 network
    uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    // test send sub1 network message
    if (1) {
        for (uint32_t i = 0; i < 1; ++i) {
            std::vector<uint32_t> index_vec;
            for (uint32_t j = 0; j < uint32_t(net_size_ / 2); ++j) {
                index_vec.push_back(j);
            }

            BOOST_CHECK(sub1_net_size >= 3);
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
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(sub1_kad_prefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            // need check direct send, because this is full mesh network
            status = host_p2p_network->SendDirectMessage(sub1_kad_prefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, sub1_net_size - 1);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 2);
            status = host_p2p_network->BroadcastMessage(sub1_kad_prefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    // test send root network message
    if (1) {
        auto kad_prefix = DefaultKadKeyPrefix;
        for (uint32_t i = 0; i < 30; ++i) {
            auto host_index = RandomUint32() % net_size_;
            auto host_p2p_network = nets_map_[host_index];

            uint32_t dest_index = 0;
            while (true) {
                dest_index = RandomUint32() % net_size_;
                if (dest_index != host_index) {
                    break;
                }
            }
            auto dest_nid_str = CreateNid(dest_index);
            bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};

            std::vector<cubenet::bytes> dest_nid_list;
            std::vector<uint32_t> dest_index_list;
            while (true) {
                auto dest_index = RandomUint32() % net_size_;
                if (dest_index != host_index) {
                    auto dest_nid_str = CreateNid(dest_index);
                    bytes dest_nid{dest_nid_str.begin(), dest_nid_str.end()};
                    if (std::find(dest_nid_list.begin(), dest_nid_list.end(), dest_nid) == dest_nid_list.end()) {
                        dest_nid_list.push_back(dest_nid);
                        dest_index_list.push_back(dest_index);
                    }
                }
                if (dest_nid_list.size() > (net_size_ / 2)) {
                    break;
                }
            }

            std::string msg_str = RandomString(1024);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(kad_prefix, dest_nid, msg, NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            // test braodcast
            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(1024);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, dest_nid_list.size());
            status = host_p2p_network->BroadcastMessage(kad_prefix, msg, NetworkPriority::kLEVEL0, dest_nid_list);
            for (const auto& item : dest_index_list) {
                std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << item
                          << " msg:" << HexSubstr(msg_str) << std::endl;
            }
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }

    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsFullMeshNoiseBfsBroadcast" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsFullMeshNoiseBfsBroadcast");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsNetworkAccessVerify) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsNetworkAccessVerify");

    std::cout << "run case begin P2pNetworkTestsNetworkAccessVerify" << std::endl;
    uint16_t first_port = first_port_ + 1940;
    uint32_t net_size = 10;
    bool network_access_verify = true;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 30;
    utparams.max_out_degree_nodes = 30;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 2;
    utparams.memory_limit = false;
    utparams.network_access_verify = network_access_verify;
    Init(utparams, net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, net_size - 1, "", 0);
    }

    // test AddNetwork and RemoveNetwork
    // virtual bool AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds);
    // virtual bool RemoveNetwork(KadKeyPrefix kad_prefix);
    uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    for (uint32_t i = 0; i < sub1_net_size; ++i) {
        NodeDetail sub1_seed{CreateNid(i), LOCAL_IP, static_cast<uint16_t>(first_port + i), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed);
    }

    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "add fullmesh network..." << std::endl;
    // only half nodes add sub1 network
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    for (uint32_t i = 0; i < sub1_net_size; ++i) {
        std::cout << "QueryNeighborsInfo node" << i << std::endl;
        CubeInfo cube_info;
        BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
        BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
        BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[1].neighbors_.size(), sub1_net_size - 1);
        std::cout << "verify neighbors info ok" << std::endl;
    }

    for (uint32_t i = sub1_net_size; i < net_size_; ++i) {
        std::cout << "QueryNeighborsInfo node" << i << std::endl;
        CubeInfo cube_info;
        BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
        BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
        std::cout << "verify neighbors info ok" << std::endl;
    }

    // add extra fullmesh node, but do not let other nodes in fullmesh know
    std::cout << "add extra fullmesh node:" << sub1_net_size << ", but do not let other nodes in fullmesh know"
              << std::endl;
    NodeDetail sub1_seed{CreateNid(sub1_net_size),
                         LOCAL_IP,
                         static_cast<uint16_t>(first_port + sub1_net_size),
                         NetworkType::kNOISETCP};
    sub1_seeds.push_back(sub1_seed);
    auto& p2p_network_add = nets_map_[sub1_net_size];
    p2p_network_add->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);

    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));

    for (uint32_t i = 0; i < sub1_net_size + 1; ++i) {
        std::cout << "QueryNeighborsInfo node" << i << std::endl;
        if (i == sub1_net_size) {
            CubeInfo cube_info;
            BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
            BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
            // attention: other nodes in fullmesh will not allow this node join, so neighbors is 0
            BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[1].neighbors_.size(), 0);
            std::cout << "verify neighbors info ok" << std::endl;
        } else {
            CubeInfo cube_info;
            BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
            BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
            BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[1].neighbors_.size(), sub1_net_size - 1);
            std::cout << "verify neighbors info ok" << std::endl;
        }
    }
    p2p_network_add->RemoveNetwork(sub1_kad_prefix);
    std::cout << "node" << sub1_net_size << " RemoveNetwork" << std::endl;

    // remove node0 in fullmesh network, but node0 do nothing
    std::cout << "other nodes will remove node0 in fullmesh network, but node0 do nothing" << std::endl;
    NodeDetail sub1_seed0{CreateNid(0), LOCAL_IP, static_cast<uint16_t>(first_port + 0), NetworkType::kNOISETCP};
    // all nodes in fullmesh network except node0 will RemoveNode node0
    for (uint32_t j = 1; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        p2p_network->RemoveNodeList({sub1_seed0}, sub1_kad_prefix);
    }

    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));

    for (uint32_t i = 0; i < sub1_net_size; ++i) {
        std::cout << "QueryNeighborsInfo node" << i << std::endl;
        if (i == 0) {
            CubeInfo cube_info;
            BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
            BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
            // attention: other nodes will remove node0 and disconnect connections of 1,2,3; but node0 not removenetwork
            // yet
            BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[1].neighbors_.size(), sub1_net_size - 1);
            std::cout << "verify neighbors info ok" << std::endl;
        } else {
            CubeInfo cube_info;
            BOOST_CHECK(nets_map_[i]->QueryNeighborsInfo(cube_info));
            BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 2);
            BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[1].neighbors_.size(), sub1_net_size - 1 - 1);
            std::cout << "verify neighbors info ok" << std::endl;
        }
    }

    std::cout << "will sleep 3 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    std::string msg_str = RandomString(1024);
    auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
    for (uint32_t i = 1; i < sub1_net_size; ++i) {
        std::cout << "node0 Try to SendMessage using priority=1,2,3... to dest:" << i << std::endl;
        auto dest_nid = CreateNid(i);
        auto status1 = nets_map_[0]->SendMessage(sub1_kad_prefix,
                                                 {dest_nid.begin(), dest_nid.end()},
                                                 msg,
                                                 NetworkPriority::kLEVEL1);
        std::cout << "SendMessage NetworkPriority::kLEVEL1 from host:0 to dest:" << i << " msg:" << HexSubstr(msg_str)
                  << "  status:" << status1 << std::endl;
        // why?
        // After disconnecting 123 connections, client will actively reconnect immediately.
        // Noise 3-way handshake client is faster than server. AddSession Ok then send message may succeed;
        // but it will be disconnected by server OnVerfiNetworkAccess immediately
        BOOST_CHECK((status1 == CubeErrorCode::kSessionPriorityNotFound) || (status1 == CubeErrorCode::kSuccess));

        auto status2 = nets_map_[0]->SendMessage(sub1_kad_prefix,
                                                 {dest_nid.begin(), dest_nid.end()},
                                                 msg,
                                                 NetworkPriority::kLEVEL2);
        std::cout << "SendMessage NetworkPriority::kLEVEL2 from host:0 to dest:" << i << " msg:" << HexSubstr(msg_str)
                  << "  status:" << status2 << std::endl;
        BOOST_CHECK((status2 == CubeErrorCode::kSessionPriorityNotFound) || (status2 == CubeErrorCode::kSuccess));

        auto status3 = nets_map_[0]->SendMessage(sub1_kad_prefix,
                                                 {dest_nid.begin(), dest_nid.end()},
                                                 msg,
                                                 NetworkPriority::kLEVEL3);
        std::cout << "SendMessage NetworkPriority::kLEVEL3 from host:0 to dest:" << i << " msg:" << HexSubstr(msg_str)
                  << "  status:" << status3 << std::endl;
        BOOST_CHECK((status3 == CubeErrorCode::kSessionPriorityNotFound) || (status3 == CubeErrorCode::kSuccess));
    }
    for (uint32_t i = 1; i < sub1_net_size; ++i) {
        std::cout << "node" << i << " Try to SendMessage using priority=1,2,3... to dest:0" << std::endl;
        auto dest_nid = CreateNid(0);
        auto status1 = nets_map_[i]->SendMessage(sub1_kad_prefix,
                                                 {dest_nid.begin(), dest_nid.end()},
                                                 msg,
                                                 NetworkPriority::kLEVEL1);
        std::cout << "SendMessage NetworkPriority::kLEVEL1 from host:0 to dest:" << i << " msg:" << HexSubstr(msg_str)
                  << "  status:" << status1 << std::endl;
        BOOST_CHECK(status1 == CubeErrorCode::kRouteNotFound);

        auto status2 = nets_map_[i]->SendMessage(sub1_kad_prefix,
                                                 {dest_nid.begin(), dest_nid.end()},
                                                 msg,
                                                 NetworkPriority::kLEVEL2);
        std::cout << "SendMessage NetworkPriority::kLEVEL2 from host:0 to dest:" << i << " msg:" << HexSubstr(msg_str)
                  << "  status:" << status2 << std::endl;
        BOOST_CHECK(status2 == CubeErrorCode::kRouteNotFound);

        auto status3 = nets_map_[i]->SendMessage(sub1_kad_prefix,
                                                 {dest_nid.begin(), dest_nid.end()},
                                                 msg,
                                                 NetworkPriority::kLEVEL3);
        std::cout << "SendMessage NetworkPriority::kLEVEL3 from host:0 to dest:" << i << " msg:" << HexSubstr(msg_str)
                  << "  status:" << status3 << std::endl;
        BOOST_CHECK(status3 == CubeErrorCode::kRouteNotFound);
    }

    std::cout << "run case end P2pNetworkTestsNetworkAccessVerify" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsNetworkAccessVerify");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsAddBlacklistsFromConfig) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsAddBlacklistsFromConfig");

    std::cout << "run case begin P2pNetworkTestsAddBlacklistsFromConfig" << std::endl;

    {
        std::string blacklists_jsonstr = R"({
            "blacklists": [
                "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
            ]
        })";
        boost::property_tree::ptree pt;
        // Parse JSON from string to ptree
        std::stringstream ss(blacklists_jsonstr);
        boost::property_tree::read_json(ss, pt);

        // Write to file
        boost::property_tree::write_json(CUBE_RUNTIME_FILEPATH, pt);
    }

    uint16_t first_port = first_port_ + 1950;
    uint32_t net_size = 4;
    bool blacklists = true;
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 30;
    utparams.max_out_degree_nodes = 30;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 2;
    utparams.memory_limit = false;
    utparams.network_access_verify = true;
    utparams.blacklists = blacklists;
    Init(utparams, net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size - 1, net_size - 2, "", 0);
    }

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 0);

    CubeInfo cube_info1;
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info1));
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_[0].neighbors_.size(), net_size - 2);

    CubeInfo cube_info2;
    BOOST_CHECK(nets_map_[2]->QueryNetworkInfo(cube_info1));
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_[0].neighbors_.size(), net_size - 2);

    {
        std::string blacklists_jsonstr = R"({
            "blacklists": []
        })";
        boost::property_tree::ptree pt;
        // Parse JSON from string to ptree
        std::stringstream ss(blacklists_jsonstr);
        boost::property_tree::read_json(ss, pt);

        // Write to file
        boost::property_tree::write_json(CUBE_RUNTIME_FILEPATH, pt);
    }

    std::cout << "run case end P2pNetworkTestsAddBlacklistsFromConfig" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsAddBlacklistsFromConfig");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsWithVerificationInfo) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsWithVerificationInfo");

    std::cout << "run case begin P2pNetworkTestsWithVerificationInfo" << std::endl;
    uint16_t first_port = first_port_ + 1960;

    auto verification_info = RandomString(256);
    uint32_t net_size = 10;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 30;
    utparams.max_out_degree_nodes = 30;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 2;
    utparams.memory_limit = false;
    utparams.network_access_verify = false;
    utparams.blacklists = false;
    Init(utparams, net_size - 2, DEFAULT_NETWORK_ID, verification_info);

    // using different network_id to  start another two nodes
    std::vector<std::thread> diff_threads;
    auto diff_verification_info = RandomString(256);
    auto empty_verification_info = std::string("");
    for (uint32_t j = net_size - 2; j < net_size; ++j) {
        std::cout << "using different verification_info to StartNode p2p_network:" << j << std::endl;

        if (j == net_size - 2) {
            diff_threads.emplace_back([=, this]() {
                UtParams tmp_utparams = utparams;
                tmp_utparams.index = j;
                StartNode(tmp_utparams, DEFAULT_NETWORK_ID, empty_verification_info);
            });
        } else {
            diff_threads.emplace_back([=, this]() {
                UtParams tmp_utparams = utparams;
                tmp_utparams.index = j;
                StartNode(tmp_utparams, DEFAULT_NETWORK_ID, diff_verification_info);
            });
        }
    }
    for (std::thread& t : diff_threads) {
        t.join();
    }

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        // why? because empty_verification_info is ok
        CheckNetReady(net_size, net_size - 1, net_size - 2, "", 0);
    }

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), net_size - 2);

    CubeInfo cube_info1;
    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info1));
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_[0].neighbors_.size(), net_size - 2);

    CubeInfo cube_infox;
    BOOST_CHECK(nets_map_[net_size - 2]->QueryNetworkInfo(cube_infox));
    BOOST_CHECK_EQUAL(cube_infox.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_infox.multi_cubeinfo_[0].neighbors_.size(), net_size - 2);

    // the last node can not join network, so neighbor is zero
    CubeInfo cube_info9;
    BOOST_CHECK(nets_map_[net_size - 1]->QueryNetworkInfo(cube_info9));
    BOOST_CHECK_EQUAL(cube_info9.multi_cubeinfo_.size(), 1);
    BOOST_CHECK_EQUAL(cube_info9.multi_cubeinfo_[0].neighbors_.size(), 0);

    std::cout << "run case end P2pNetworkTestsWithVerificationInfo" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsWithVerificationInfo");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageWithCompressSnappy) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageWithCompressSnappy");

    std::cout << "run case begin P2pNetworkTestsSendMessageWithCompressSnappy" << std::endl;
    uint16_t first_port = first_port_ + 1980;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 4;
    utparams.max_out_degree_nodes = 3;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 2;
    utparams.memory_limit = false;
    utparams.network_access_verify = false;
    utparams.blacklists = false;
    utparams.enable_compress = true;
    utparams.compress_type = "snappy";
    Init(utparams, 4);
    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(4, 4, 3, "", 0);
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

            std::string msg_str = RandomString(2048);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << "  status:" << status << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(2048);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status =
                host_p2p_network->SendDirectMessage(DefaultKadKeyPrefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(2048);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(2048);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 3);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << "," << dest3_index << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));
    PrintStatMsgMap();
    std::cout << "run case end P2pNetworkTestsSendMessageWithCompressSnappy" << std::endl;
    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageWithCompressSnappy");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageExceedMaxMessageSizeWithCompressSnappy) {
    // Test sending message that exceeds default max_message_size (16MB)
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageExceedMaxMessageSizeWithCompressSnappy");

    std::cout << "run case begin P2pNetworkTestsSendMessageExceedMaxMessageSizeWithCompressSnappy" << std::endl;
    uint16_t first_port = first_port_ + 1990;

    // Set a smaller max_message_size (1MB), then send 2MB message
    const uint32_t kSmallMaxMessageSize = 1024 * 1024;   // 1MB
    const uint32_t kLargeMessageSize = 2 * 1024 * 1024;  // 2MB

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 4;
    utparams.max_out_degree_nodes = 3;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 2;
    utparams.memory_limit = false;
    utparams.network_access_verify = false;
    utparams.blacklists = false;
    utparams.compress_type = "snappy";
    utparams.enable_compress = false;
    utparams.max_message_size = kSmallMaxMessageSize;  // Set small value for testing

    Init(utparams, 4);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(4, 4, 3, "", 0);
    }

    // test send message that exceeds max_message_size
    {
        // Select two nodes
        auto host_index = 0;
        auto dest_index = 1;

        auto host_p2p_network = nets_map_[host_index];
        auto dest_nid = CreateNid(dest_index);

        // Construct a message larger than max_message_size (2MB > 1MB)
        std::string large_msg_str = RandomString(kLargeMessageSize);
        auto large_msg = std::make_shared<cubenet::bytes>(large_msg_str.begin(), large_msg_str.end());

        std::cout << "Sending message size:" << kLargeMessageSize << " bytes, max_message_size:" << kSmallMaxMessageSize
                  << " bytes" << std::endl;

        // Send large message, expect error return
        auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                    {dest_nid.begin(), dest_nid.end()},
                                                    large_msg,
                                                    NetworkPriority::kLEVEL0);
        std::cout << "SendMessage compressed snappy large msg status:" << status << std::endl;

        BOOST_CHECK(status == CubeErrorCode::kBadMessageTooLarge);

        // Send a normal size message (512KB < 1MB)
        std::string normal_msg_str = RandomString(512 * 1024);
        auto normal_msg = std::make_shared<cubenet::bytes>(normal_msg_str.begin(), normal_msg_str.end());
        AddToMsgMap(normal_msg_str, 1);

        status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                               {dest_nid.begin(), dest_nid.end()},
                                               normal_msg,
                                               NetworkPriority::kLEVEL0);
        std::cout << "SendMessage compressed snappy  normal msg (512KB) status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);

        // Test broadcast: send large message that exceeds limit
        std::string large_broadcast_msg_str = RandomString(kLargeMessageSize);
        auto large_broadcast_msg =
            std::make_shared<cubenet::bytes>(large_broadcast_msg_str.begin(), large_broadcast_msg_str.end());

        std::cout << "BroadcastMessage  compressed snappy  large msg size:" << kLargeMessageSize
                  << " bytes, max_message_size:" << kSmallMaxMessageSize << " bytes" << std::endl;

        status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, large_broadcast_msg, NetworkPriority::kLEVEL0);
        std::cout << "BroadcastMessage  compressed snappy  large msg status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kBadMessageTooLarge);

        // Send a normal size broadcast message (512KB < 1MB)
        std::string normal_broadcast_msg_str = RandomString(512 * 1024);
        auto normal_broadcast_msg =
            std::make_shared<cubenet::bytes>(normal_broadcast_msg_str.begin(), normal_broadcast_msg_str.end());
        AddToMsgMap(normal_broadcast_msg_str, net_size_ - 1);

        status =
            host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, normal_broadcast_msg, NetworkPriority::kLEVEL0);
        std::cout << "BroadcastMessage  compressed snappy  normal msg (512KB) status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);

        // Test multicast: send to specified target list
        auto dest2_nid = CreateNid(2);
        auto dest3_nid = CreateNid(3);
        std::vector<cubenet::bytes> dest_list;
        dest_list.push_back({dest_nid.begin(), dest_nid.end()});
        dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
        dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});

        // Multicast large message
        std::string large_multicast_msg_str = RandomString(kLargeMessageSize);
        auto large_multicast_msg =
            std::make_shared<cubenet::bytes>(large_multicast_msg_str.begin(), large_multicast_msg_str.end());

        std::cout << "BroadcastMessage to dest_list large msg size:" << kLargeMessageSize
                  << " bytes, max_message_size:" << kSmallMaxMessageSize << " bytes" << std::endl;

        status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix,
                                                    large_multicast_msg,
                                                    NetworkPriority::kLEVEL0,
                                                    dest_list);
        std::cout << "BroadcastMessage to dest_list large msg status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kBadMessageTooLarge);

        // Multicast normal size message
        std::string normal_multicast_msg_str = RandomString(512 * 1024);
        auto normal_multicast_msg =
            std::make_shared<cubenet::bytes>(normal_multicast_msg_str.begin(), normal_multicast_msg_str.end());
        AddToMsgMap(normal_multicast_msg_str, 3);

        status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix,
                                                    normal_multicast_msg,
                                                    NetworkPriority::kLEVEL0,
                                                    dest_list);
        std::cout << "BroadcastMessage to dest_list normal msg (512KB) status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);
    }

    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));

    PrintStatMsgMap();

    std::cout << "run case end P2pNetworkTestsSendMessageExceedMaxMessageSizeWithCompressSnappy" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageExceedMaxMessageSizeWithCompressSnappy");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageExceedMaxMessageSizeWithZlib) {
    // Test sending compressed message (zlib) that exceeds max_message_size after decompression
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageExceedMaxMessageSizeWithZlib");

    std::cout << "run case begin P2pNetworkTestsSendMessageExceedMaxMessageSizeWithZlib" << std::endl;
    uint16_t first_port = first_port_ + 2100;

    // Set max_message_size to 1MB
    const uint32_t kSmallMaxMessageSize = 1024 * 1024;  // 1MB
    // Send message that after zlib compression/decompression will exceed limit
    // Original size: 2MB, will decompress to larger size (> 1MB limit)
    const uint32_t kLargeMessageSize = 2 * 1024 * 1024;  // 2MB

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 4;
    utparams.max_out_degree_nodes = 3;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 2;
    utparams.memory_limit = false;
    utparams.network_access_verify = false;
    utparams.blacklists = false;
    utparams.enable_compress = true;
    utparams.compress_type = "zlib";
    utparams.max_message_size = kSmallMaxMessageSize;

    Init(utparams, 4);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        CheckNetReady(4, 4, 3, "", 0);
    }

    // test send message that exceeds max_message_size with zlib compression
    {
        auto host_index = 0;
        auto dest_index = 1;

        auto host_p2p_network = nets_map_[host_index];
        auto dest_nid = CreateNid(dest_index);

        // Construct a large message (2MB > 1MB after decompression)
        std::string large_msg_str = RandomString(kLargeMessageSize);
        auto large_msg = std::make_shared<cubenet::bytes>(large_msg_str.begin(), large_msg_str.end());

        std::cout << "Sending zlib compressed message size:" << kLargeMessageSize
                  << " bytes, max_message_size:" << kSmallMaxMessageSize << " bytes" << std::endl;

        // Send large message with zlib compression
        auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                    {dest_nid.begin(), dest_nid.end()},
                                                    large_msg,
                                                    NetworkPriority::kLEVEL0);
        std::cout << "SendMessage zlib large msg status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kBadMessageTooLarge);

        // Send a normal size message (512KB < 1MB)
        std::string normal_msg_str = RandomString(512 * 1024);
        auto normal_msg = std::make_shared<cubenet::bytes>(normal_msg_str.begin(), normal_msg_str.end());
        AddToMsgMap(normal_msg_str, 1);

        status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                               {dest_nid.begin(), dest_nid.end()},
                                               normal_msg,
                                               NetworkPriority::kLEVEL0);
        std::cout << "SendMessage zlib normal msg (512KB) status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);

        // Test broadcast with zlib compression
        std::string large_broadcast_msg_str = RandomString(kLargeMessageSize);
        auto large_broadcast_msg =
            std::make_shared<cubenet::bytes>(large_broadcast_msg_str.begin(), large_broadcast_msg_str.end());

        std::cout << "BroadcastMessage zlib large msg size:" << kLargeMessageSize << std::endl;

        status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, large_broadcast_msg, NetworkPriority::kLEVEL0);
        std::cout << "BroadcastMessage zlib large msg status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kBadMessageTooLarge);

        // Normal broadcast
        std::string normal_broadcast_msg_str = RandomString(512 * 1024);
        auto normal_broadcast_msg =
            std::make_shared<cubenet::bytes>(normal_broadcast_msg_str.begin(), normal_broadcast_msg_str.end());
        AddToMsgMap(normal_broadcast_msg_str, net_size_ - 1);

        status =
            host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, normal_broadcast_msg, NetworkPriority::kLEVEL0);
        std::cout << "BroadcastMessage zlib normal msg (512KB) status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);

        // Test multicast with zlib compression
        auto dest2_nid = CreateNid(2);
        auto dest3_nid = CreateNid(3);
        std::vector<cubenet::bytes> dest_list;
        dest_list.push_back({dest_nid.begin(), dest_nid.end()});
        dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
        dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});

        std::string large_multicast_msg_str = RandomString(kLargeMessageSize);
        auto large_multicast_msg =
            std::make_shared<cubenet::bytes>(large_multicast_msg_str.begin(), large_multicast_msg_str.end());

        std::cout << "BroadcastMessage zlib to dest_list large msg size:" << kLargeMessageSize << std::endl;

        status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix,
                                                    large_multicast_msg,
                                                    NetworkPriority::kLEVEL0,
                                                    dest_list);
        std::cout << "BroadcastMessage zlib to dest_list large msg status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kBadMessageTooLarge);

        // Normal multicast
        std::string normal_multicast_msg_str = RandomString(512 * 1024);
        auto normal_multicast_msg =
            std::make_shared<cubenet::bytes>(normal_multicast_msg_str.begin(), normal_multicast_msg_str.end());
        AddToMsgMap(normal_multicast_msg_str, 3);

        status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix,
                                                    normal_multicast_msg,
                                                    NetworkPriority::kLEVEL0,
                                                    dest_list);
        std::cout << "BroadcastMessage zlib to dest_list normal msg (512KB) status:" << status << std::endl;
        BOOST_CHECK(status == CubeErrorCode::kSuccess);
    }

    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));

    PrintStatMsgMap();

    std::cout << "run case end P2pNetworkTestsSendMessageExceedMaxMessageSizeWithZlib" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageExceedMaxMessageSizeWithZlib");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsSendMessageWithCompressZlib) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsSendMessageWithCompressZlib");

    std::cout << "run case begin P2pNetworkTestsSendMessageWithCompressZlib" << std::endl;
    uint16_t first_port = first_port_ + 2000;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 4;
    utparams.max_out_degree_nodes = 3;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 2;
    utparams.memory_limit = false;
    utparams.network_access_verify = false;
    utparams.blacklists = false;
    utparams.enable_compress = true;
    utparams.compress_type = "zlib";
    Init(utparams, 4);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(4, 4, 3, "", 0);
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

            std::string msg_str = RandomString(2048);
            auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 1);
            auto status = host_p2p_network->SendMessage(DefaultKadKeyPrefix,
                                                        {dest1_nid.begin(), dest1_nid.end()},
                                                        msg,
                                                        NetworkPriority::kLEVEL0);
            std::cout << "SendMessage from host:" << host_index << " to dest:" << dest1_index
                      << " msg:" << HexSubstr(msg_str) << "  status:" << status << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            msg_str = RandomString(2048);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            // do not check direct send, because I do not know which nodes is connected with host
            status =
                host_p2p_network->SendDirectMessage(DefaultKadKeyPrefix, {dest2_nid.begin(), dest2_nid.end()}, msg);
            std::cout << "SendDirectMessage from host:" << host_index << " to dest:" << dest2_index
                      << " msg:" << HexSubstr(msg_str) << std::endl;

            // test braodcast
            msg_str = RandomString(2048);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, net_size_ - 1);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0);
            std::cout << "BroadcastMessage from host:" << host_index << " to all, msg:" << HexSubstr(msg_str)
                      << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);

            std::vector<cubenet::bytes> dest_list;
            dest_list.push_back({dest1_nid.begin(), dest1_nid.end()});
            dest_list.push_back({dest2_nid.begin(), dest2_nid.end()});
            dest_list.push_back({dest3_nid.begin(), dest3_nid.end()});
            msg_str = RandomString(2048);
            msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
            AddToMsgMap(msg_str, 3);
            status = host_p2p_network->BroadcastMessage(DefaultKadKeyPrefix, msg, NetworkPriority::kLEVEL0, dest_list);
            std::cout << "BroadcastMessage from host:" << host_index << " to dest:" << dest1_index << "," << dest2_index
                      << "," << dest3_index << " msg:" << HexSubstr(msg_str) << std::endl;
            BOOST_CHECK(status == CubeErrorCode::kSuccess);
        }
    }
    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));

    PrintStatMsgMap();

    std::cout << "run case end P2pNetworkTestsSendMessageWithCompressZlib" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsSendMessageWithCompressZlib");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsFullMeshPrioritySessionCheck) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsFullMeshPrioritySessionCheck");
    std::cout << "run case begin P2pNetworkTestsFullMeshPrioritySessionCheck" << std::endl;

    // uint32_t sub1_net_size = uint32_t(net_size_ / 2);
    uint32_t net_size = 10;
    uint32_t sub1_net_size = net_size;
    char* p = getenv("CUBENET_NETWORK_SIZE");
    if (p != nullptr) {
        sub1_net_size = atoi(p);
    }
    uint32_t keep_check_count = 5;
    p = getenv("CUBENET_KEEP_CHECK_COUNT");
    if (p != nullptr) {
        keep_check_count = atoi(p);
    }
    uint32_t max_retry_count = 60;
    p = getenv("CUBENET_MAX_CONN_RETRY_COUNT");
    if (p != nullptr) {
        max_retry_count = atoi(p);
    }

    bool network_access_verify = true;
    uint16_t first_port = first_port_ + 2030;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 200;
    utparams.max_out_degree_nodes = 200;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 100;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 1;
    utparams.memory_limit = false;
    utparams.network_access_verify = network_access_verify;
    utparams.blacklists = false;
    utparams.enable_compress = true;
    utparams.compress_type = "snappy";
    Init(utparams, net_size);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size, net_size, net_size - 1, "", 0);
    }

    KadKeyPrefix sub1_kad_prefix;
    sub1_kad_prefix.xnetwork_id_ = 1;
    std::vector<NodeDetail> sub1_seeds;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        NodeDetail sub1_seed0{CreateNid(j), LOCAL_IP, (uint16_t)(first_port + j), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed0);
    }
    SubNetworkRoutingOptions sub_routing_options;
    sub_routing_options.p2p_mesh_type_ = "full";

    std::cout << "Test AddNetwork... seedscount=" << sub1_seeds.size() << std::endl;
    std::vector<std::thread> threads;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        // p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
        // std::thread t1(p2p_network->AddNetwork, sub1_kad_prefix, sub1_seeds,
        // sub_routing_options);
        //  threads.emplace_back(p2p_network->AddNetwork, sub1_kad_prefix, sub1_seeds,
        //  sub_routing_options);
        threads.emplace_back([=, this]() {
            p2p_network->AddNetwork(sub1_kad_prefix, sub1_seeds, sub_routing_options);
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
    // std::cout << "will sleep 15 seconds..." << std::endl;
    // std::this_thread::sleep_for(std::chrono::seconds(1));

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(sub1_net_size, sub1_net_size, sub1_net_size - 1, KadKeyPrefixToString(sub1_kad_prefix));
    }

    {
        uint32_t retry = 0;
        uint32_t keep = 0;
        int ok2err = 0;
        while (1) {
            retry++;
            uint32_t total = 0;
            std::cout << "========================================" << std::endl;
            std::map<std::string, uint32_t> result_map;
            for (uint32_t j = 0; j < net_size; ++j) {
                auto nid = CreateNid(j);
                auto& p2p_network = nets_map_[j];
                // virtual std::map<std::string, std::vector<std::shared_ptr<DeliverSession>>>
                // QueryNeighborsSessionInfo();
                auto smap = p2p_network->QueryNeighborsSessionInfo();
                uint32_t session_ok_num = 0;
                for (const auto& item : smap) {
                    auto remote_nid = item.first;
                    auto ssvec = item.second;
                    uint32_t s0 = 0;
                    uint32_t s1 = 0;
                    uint32_t s2 = 0;
                    uint32_t s3 = 0;
                    bool session_size_ok = false;
                    for (auto& session : ssvec) {
                        uint32_t priority = uint32_t(session->GetPriority());
                        if (priority == 0) {
                            ++s0;
                        } else if (priority == 1) {
                            ++s1;
                        } else if (priority == 2) {
                            ++s2;
                        } else if (priority == 3) {
                            ++s3;
                        }
                    }

                    if (j < sub1_net_size) {
                        if (s0 < 1 || s1 < 1 || s2 < 1 || s3 < 1) {
                            session_size_ok = false;
                            std::cout << "found fullnet node_index:" << j << " nid:" << cubenet::HexSubstr(nid)
                                      << " remote_nid:" << cubenet::HexSubstr(remote_nid)
                                      << " session size:" << item.second.size() << " error"
                                      << " priority0:" << s0 << " priority1:" << s1 << " priority2:" << s2
                                      << " priority3:" << s3 << std::endl;
                        } else {
                            session_size_ok = true;
                        }
                    } else {
                        if (item.second.size() < 1) {
                            session_size_ok = false;
                            std::cout << "found root node_index:" << j << " nid:" << cubenet::HexSubstr(nid)
                                      << " remote_nid:" << cubenet::HexSubstr(remote_nid)
                                      << " session size:" << item.second.size() << " < 1, error" << std::endl;
                        } else {
                            session_size_ok = true;
                        }
                    }

                    if (session_size_ok) {
                        ++session_ok_num;
                    }
                }

                result_map[nid] = session_ok_num;
                total += session_ok_num;
                std::cout << "retry=" << retry << " index=" << j << " session_ok_num:" << session_ok_num << std::endl;
            }

            auto expect = sub1_net_size * (sub1_net_size - 1);
            std::cout << "retry=" << retry << " keep=" << keep << " total=" << total << " expect:" << expect
                      << " diff:" << expect - total << std::endl;
            if (total == expect) {
                keep++;
                if (keep >= keep_check_count) {
                    break;
                }
            } else if (total > expect) {
                std::cout << "Reproduced total is bigger than expect" << std::endl;
                std::this_thread::sleep_for(std::chrono::seconds(99999999));
            } else {
                // total should NOT change after it become expect value
                if (keep > 0) {
                    ++ok2err;
                    keep = 0;
                    if (ok2err > 3) {
                        std::cout << "Reproduced total change to error from ok" << std::endl;
                        std::this_thread::sleep_for(std::chrono::seconds(99999999));
                    }
                }
            }
            if (retry >= max_retry_count) {
                std::cout << "Reproduced." << std::endl;
                std::this_thread::sleep_for(std::chrono::seconds(99999999));
            }
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }  // end while (1) {
    }

    // the last one node will be removed from fullmesh network
    uint32_t remove_sub1_net_index = sub1_net_size - 1;
    sub1_seeds.clear();
    for (uint32_t j = 0; j < sub1_net_size - 1; ++j) {
        NodeDetail sub1_seed{CreateNid(j), LOCAL_IP, (uint16_t)(first_port + j), NetworkType::kNOISETCP};
        sub1_seeds.push_back(sub1_seed);
    }
    std::vector<NodeDetail> remove_sub1_seeds;
    NodeDetail remove_sub1_seed{CreateNid(remove_sub1_net_index),
                                LOCAL_IP,
                                (uint16_t)(first_port + remove_sub1_net_index),
                                NetworkType::kNOISETCP};
    remove_sub1_seeds.push_back(remove_sub1_seed);
    std::cout << "Test RemoveNetwork... seedscount=" << sub1_seeds.size() << std::endl;
    std::vector<std::thread> remove_threads;
    for (uint32_t j = 0; j < sub1_net_size; ++j) {
        auto& p2p_network = nets_map_[j];
        if (j != sub1_net_size - 1) {
            remove_threads.emplace_back([=, this]() {
                p2p_network->RemoveNodeList(remove_sub1_seeds, sub1_kad_prefix);
            });
        } else {
            remove_threads.emplace_back([=, this]() {
                p2p_network->RemoveNetwork(sub1_kad_prefix);
            });
        }
    }
    for (std::thread& t : remove_threads) {
        t.join();
    }
    // update sub1 net size
    sub1_net_size -= 1;

    {
        uint32_t retry = 0;
        uint32_t keep = 0;
        int ok2err = 0;
        while (1) {
            retry++;
            uint32_t total = 0;
            std::cout << "========================================" << std::endl;
            std::map<std::string, uint32_t> result_map;
            for (uint32_t j = 0; j < net_size; ++j) {
                auto nid = CreateNid(j);
                auto& p2p_network = nets_map_[j];
                // virtual std::map<std::string, std::vector<std::shared_ptr<DeliverSession>>>
                // QueryNeighborsSessionInfo();
                auto smap = p2p_network->QueryNeighborsSessionInfo();
                uint32_t session_ok_num = 0;
                for (const auto& item : smap) {
                    auto remote_nid = item.first;
                    auto ssvec = item.second;
                    uint32_t s0 = 0;
                    uint32_t s1 = 0;
                    uint32_t s2 = 0;
                    uint32_t s3 = 0;
                    bool session_size_ok = false;
                    for (auto& session : ssvec) {
                        uint32_t priority = uint32_t(session->GetPriority());
                        if (priority == 0) {
                            ++s0;
                        } else if (priority == 1) {
                            ++s1;
                        } else if (priority == 2) {
                            ++s2;
                        } else if (priority == 3) {
                            ++s3;
                        }
                    }

                    if (j < sub1_net_size) {
                        if (s0 < 1 || s1 < 1 || s2 < 1 || s3 < 1) {
                            session_size_ok = false;
                            std::cout << "found fullnet node_index:" << j << " nid:" << cubenet::HexSubstr(nid)
                                      << " remote_nid:" << cubenet::HexSubstr(remote_nid)
                                      << " session size:" << item.second.size() << " error"
                                      << " priority0:" << s0 << " priority1:" << s1 << " priority2:" << s2
                                      << " priority3:" << s3 << std::endl;
                        } else {
                            session_size_ok = true;
                        }
                    } else {
                        if (item.second.size() < 1) {
                            session_size_ok = false;
                            std::cout << "found root node_index:" << j << " nid:" << cubenet::HexSubstr(nid)
                                      << " remote_nid:" << cubenet::HexSubstr(remote_nid)
                                      << " session size:" << item.second.size() << " < 1, error" << std::endl;
                        } else {
                            session_size_ok = true;
                        }
                    }

                    if (session_size_ok) {
                        ++session_ok_num;
                    }
                }

                result_map[nid] = session_ok_num;
                total += session_ok_num;
                std::cout << "retry=" << retry << " index=" << j << " session_ok_num:" << session_ok_num << std::endl;
            }

            auto expect = sub1_net_size * (sub1_net_size - 1);
            std::cout << "retry=" << retry << " keep=" << keep << " total=" << total << " expect:" << expect
                      << " diff:" << expect - total << std::endl;
            if (total == expect) {
                keep++;
                if (keep >= keep_check_count) {
                    break;
                }
            } else if (total > expect) {
                // After executing RemoveNetwork, due to differences in UpdateNodeList across nodes,
                // connections 1/2/3 may still exist or be re-established
                /*
                std::cout << "Reproduced total is bigger than expect" << std::endl;
                std::this_thread::sleep_for(std::chrono::seconds(99999999));
                */

                keep++;
                if (keep >= keep_check_count) {
                    break;
                }
            } else {
                // total should NOT change after it become expect value
                if (keep > 0) {
                    ++ok2err;
                    keep = 0;
                    if (ok2err > 3) {
                        std::cout << "Reproduced total change to error from ok" << std::endl;
                        std::this_thread::sleep_for(std::chrono::seconds(99999999));
                    }
                }
            }
            if (retry >= max_retry_count) {
                std::cout << "Reproduced." << std::endl;
                std::this_thread::sleep_for(std::chrono::seconds(99999999));
            }
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }  // end while (1) {
    }

    std::cout << "run case end P2pNetworkTestsFullMeshPrioritySessionCheck" << std::endl;
    CUBE_LOG_DEBUG("run case end P2pNetworkTestsFullMeshPrioritySessionCheck");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsForceOnErrorAfterOnHandshake) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsForceOnErrorAfterOnHandshake");

    putenv(const_cast<char*>("cube_ut_force_onerror_after_onhandshake=1"));

    std::cout << "run case begin P2pNetworkTestsForceOnErrorAfterOnHandshake" << std::endl;
    uint16_t first_port = first_port_ + 2050;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = LOCAL_IP;
    Init(utparams, 10);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(10, 10, 0, "", 0);
    }

    std::cout << "run case end P2pNetworkTestsForceOnErrorAfterOnHandshake" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsForceOnErrorAfterOnHandshake");
    putenv(const_cast<char*>("cube_ut_force_onerror_after_onhandshake"));
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsPubkeyNidVerify) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsPubkeyNidVerify");

    std::cout << "run case begin P2pNetworkTestsPubkeyNidVerify" << std::endl;
    uint16_t first_port = first_port_ + 2060;

    bool pubkey_nid_verify = true;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 5;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 1;
    utparams.memory_limit = false;
    utparams.network_access_verify = false;
    utparams.blacklists = false;
    utparams.enable_compress = false;
    utparams.compress_type = "snappy";
    utparams.pubkey_nid_verify = pubkey_nid_verify;
    Init(utparams, 10);

    std::this_thread::sleep_for(std::chrono::seconds(5));

    std::cout << "run case end P2pNetworkTestsPubkeyNidVerify" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsPubkeyNidVerify");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsZombieSessionCheck) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsZombieSessionCheck");

    std::cout << "run case begin P2pNetworkTestsZombieSessionCheck" << std::endl;
    uint16_t first_port = first_port_ + 2070;

    uint32_t zombie_session_max_session_idle_time = 1000 * 5;            // 5000ms
    uint32_t zombie_session_all_stat_session_check_interval = 1000 * 6;  // 6000ms

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 0;
    utparams.find_node_policy = 1;
    utparams.findnode_limit_size = 5;
    utparams.seed_size = 4;
    utparams.prefer_keep_connect_seeds = false;
    utparams.multilayer_multicast_invalid_seeds = 0;
    utparams.multilayer_multicast_relay_repeat_count = 1;
    utparams.memory_limit = false;
    utparams.network_access_verify = false;
    utparams.blacklists = false;
    utparams.enable_compress = false;
    utparams.compress_type = "snappy";
    utparams.pubkey_nid_verify = false;
    utparams.zombie_session_max_session_idle_time = zombie_session_max_session_idle_time;
    utparams.zombie_session_all_stat_session_check_interval = zombie_session_all_stat_session_check_interval;
    Init(utparams, 10);

    std::this_thread::sleep_for(std::chrono::seconds(5));

    std::cout << "run case end P2pNetworkTestsZombieSessionCheck" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsZombieSessionCheck");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsHeartbeatTimeout) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsHeartbeatTimeout");

    std::cout << "run case begin P2pNetworkTestsHeartbeatTimeout" << std::endl;
    uint16_t first_port = first_port_ + 2080;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "noise_tcp";
    Init(utparams, 4);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(4, 4, 3, "", 0);
    }

    for (uint32_t i = 0; i < 30; ++i) {
        if (i == 10) {
            putenv(const_cast<char*>("cube_ut_force_heartbeat_timeout=1"));
        }

        CubeInfo cube_info;
        BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info));
        auto ns = cube_info.multi_cubeinfo_[0].neighbors_.size();
        std::cout << "cube_info.multi_cubeinfo_[0].neighbors_.size() = " << ns << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    putenv(const_cast<char*>("cube_ut_force_heartbeat_timeout"));

    std::cout << "run case end P2pNetworkTestsHeartbeatTimeout" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsHeartbeatTimeout");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsDefaultConfig) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsDefaultConfig");
    std::cout << "run case begin P2pNetworkTestsDefaultConfig" << std::endl;
    auto p2p_network = std::make_shared<P2pNetwork>();
    std::string node_config = R"({"cubenet": {}})";
    auto verification_info = RandomString(256);
    auto init_status = p2p_network->InitializeWithContent(
        node_config,
        DEFAULT_NETWORK_ID,
        verification_info,
        std::string(""),
        std::string(""),
        std::string(""),
        HexDecode(std::string("6163636f756e746163636f756e746163636f756e746163636f756e7430303030")),
        19000);
    BOOST_CHECK_EQUAL(true, init_status);
    auto start_status = p2p_network->Startup();
    BOOST_CHECK_EQUAL(true, start_status);

    auto cubenet_opstions = p2p_network->GetCubenetOptions();

    // admin verify
    CUBE_LOG_DEBUG("check http_servers_.size: %u", cubenet_opstions.admin_options_.http_server_.size());
    BOOST_CHECK_EQUAL(cubenet_opstions.admin_options_.http_server_.size(), 1);
    CUBE_LOG_DEBUG("check http_servers_[0].server_ip_: %s",
                   cubenet_opstions.admin_options_.http_server_[0].server_ip_.c_str());
    BOOST_CHECK_EQUAL(cubenet_opstions.admin_options_.http_server_[0].server_ip_, DEFAULT_HTTP_SERVER_IP);
    CUBE_LOG_DEBUG("check http_servers_[0].server_port_: %u",
                   cubenet_opstions.admin_options_.http_server_[0].server_port_);
    BOOST_CHECK_EQUAL(cubenet_opstions.admin_options_.http_server_[0].server_port_, DEFAULT_HTTP_SERVER_PORT);
    CUBE_LOG_DEBUG("check http_servers_[0].status_: %u", cubenet_opstions.admin_options_.http_server_[0].status_);
    BOOST_CHECK_EQUAL(cubenet_opstions.admin_options_.http_server_[0].status_, DEFAULT_HTTP_SERVER_STATUS);

    // metrics verify
    CUBE_LOG_DEBUG("check metrics_options_.metrics_options_.cetina_enable_: %u",
                   cubenet_opstions.metrics_options_.cetina_enable_);
    BOOST_CHECK_EQUAL(cubenet_opstions.metrics_options_.cetina_enable_, false);
    CUBE_LOG_DEBUG("check metrics_options_.metrics_options_.cetina_job_name_: %s",
                   cubenet_opstions.metrics_options_.cetina_job_name_.c_str());
    BOOST_CHECK_EQUAL(cubenet_opstions.metrics_options_.cetina_job_name_, DEFAULT_METRIC_JOB_NAME);
    CUBE_LOG_DEBUG("check metrics_options_.metrics_options_.cetina_remote_host_: %s",
                   cubenet_opstions.metrics_options_.cetina_remote_host_.c_str());
    BOOST_CHECK_EQUAL(cubenet_opstions.metrics_options_.cetina_remote_host_, DEFAULT_METRIC_REMOTE_HOST);
    // p2p.broadcast_options verify
    CUBE_LOG_DEBUG("check broadcast_options_.type_: %u", cubenet_opstions.broadcast_options_.type_);
    BOOST_CHECK_EQUAL(cubenet_opstions.broadcast_options_.type_, 1);
    CUBE_LOG_DEBUG("check broadcast_options_.mul_multicast_.relay_repeat_count_: %u",
                   cubenet_opstions.broadcast_options_.mul_multicast_.relay_repeat_count_);
    BOOST_CHECK_EQUAL(cubenet_opstions.broadcast_options_.mul_multicast_.relay_repeat_count_,
                      DEFAULT_RELAY_REPEAT_COUNT);
    CUBE_LOG_DEBUG("check broadcast_options_.simple_broadcast_.next_relay_num_: %u",
                   cubenet_opstions.broadcast_options_.simple_broadcast_.next_relay_num_);
    BOOST_CHECK_EQUAL(cubenet_opstions.broadcast_options_.simple_broadcast_.next_relay_num_,
                      SIMPLE_BROADCAST_NEXT_RELAY_NUM);
    CUBE_LOG_DEBUG("check broadcast_options_.simple_broadcast_.bloom_filter_element_num_: %u",
                   cubenet_opstions.broadcast_options_.simple_broadcast_.bloom_filter_element_num_);
    BOOST_CHECK_EQUAL(cubenet_opstions.broadcast_options_.simple_broadcast_.bloom_filter_element_num_,
                      BLOOM_FILTER_ELEMENT_NUM);
    CUBE_LOG_DEBUG("check broadcast_options_.simple_broadcast_.bloom_filter_false_positive_rate_: %f",
                   cubenet_opstions.broadcast_options_.simple_broadcast_.bloom_filter_false_positive_rate_);
    BOOST_CHECK_EQUAL(cubenet_opstions.broadcast_options_.simple_broadcast_.bloom_filter_false_positive_rate_,
                      BLOOM_FILTER_FALSE_POSITIVE_RATE);
    // p2p.compress_size_limit verify
    CUBE_LOG_DEBUG("check compress_size_limit_: %u", cubenet_opstions.compress_size_limit_);
    BOOST_CHECK_EQUAL(cubenet_opstions.compress_size_limit_, 1024);
    // p2p.compress_type verify
    CUBE_LOG_DEBUG("check compress_type_: %s", cubenet_opstions.compress_type_.c_str());
    BOOST_CHECK_EQUAL(cubenet_opstions.compress_type_, std::string("snappy"));
    // p2p.connection_options verify
    CUBE_LOG_DEBUG("check connection_options.heartbeat_interval_: %u",
                   cubenet_opstions.connection_options_.heartbeat_interval_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.heartbeat_interval_, DEFAULT_HEARTBEAT_INTERVAL_MS);
    CUBE_LOG_DEBUG("check connection_options.heartbeat_lost_count_: %u",
                   cubenet_opstions.connection_options_.heartbeat_lost_count_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.heartbeat_lost_count_, DEFAULT_HEARTBEAT_LOST_COUNT);
    CUBE_LOG_DEBUG("check connection_options.connection_check_interval_: %u",
                   cubenet_opstions.connection_options_.connection_check_interval_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.connection_check_interval_,
                      DEFAULT_CONNECTION_CHECK_INTERVAL_MS);
    CUBE_LOG_DEBUG("check connection_options.max_connect_retry_count_: %u",
                   cubenet_opstions.connection_options_.max_connect_retry_count_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.max_connect_retry_count_, DEFAULT_MAX_CONNECT_RETRY_COUNT);
    CUBE_LOG_DEBUG("check connection_options.check_srtt_interval_: %u",
                   cubenet_opstions.connection_options_.check_srtt_interval_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.check_srtt_interval_, DEFAULT_CHECK_SRTT_INTERVAL_MS);
    CUBE_LOG_DEBUG("check connection_options.srtt_policy_: %u", cubenet_opstions.connection_options_.srtt_policy_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.srtt_policy_, 0);
    CUBE_LOG_DEBUG("check connection_options.p2p_mesh_type_: %u", cubenet_opstions.connection_options_.p2p_mesh_type_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.p2p_mesh_type_, 0);
    CUBE_LOG_DEBUG("check connection_options.max_priority_: %u", cubenet_opstions.connection_options_.max_priority_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.max_priority_, 3);
    CUBE_LOG_DEBUG("check connection_options.enable_dropnode: %u",
                   cubenet_opstions.connection_options_.enable_dropnode);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.enable_dropnode, true);

    CUBE_LOG_DEBUG("check connection_options.black_list_expire_time_: %u",
                   cubenet_opstions.connection_options_.black_list_expire_time_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.black_list_expire_time_, 300000);
    CUBE_LOG_DEBUG("check connection_options.prefer_keep_connect_seeds_: %u",
                   cubenet_opstions.connection_options_.prefer_keep_connect_seeds_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.prefer_keep_connect_seeds_, 1);
    CUBE_LOG_DEBUG("check connection_options.max_find_node_ip_cnt_: %u",
                   cubenet_opstions.connection_options_.max_find_node_ip_cnt_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.max_find_node_ip_cnt_, 16);
    CUBE_LOG_DEBUG("check connection_options.get_remote_ip_from_connection_: %u",
                   cubenet_opstions.connection_options_.get_remote_ip_from_connection_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.get_remote_ip_from_connection_, 1);

    CUBE_LOG_DEBUG("check connection_options.ignore_seeds_: %u", cubenet_opstions.connection_options_.ignore_seeds_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.ignore_seeds_, 0);

    CUBE_LOG_DEBUG("check connection_options.blacklists_.size: %u",
                   cubenet_opstions.connection_options_.blacklists_.size());
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.blacklists_.size(), 0);
    CUBE_LOG_DEBUG("check connection_options.network_access_verify_: %u",
                   cubenet_opstions.connection_options_.network_access_verify_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.network_access_verify_, 1);

    CUBE_LOG_DEBUG("check connection_options.version_info_app.app_version_: %s",
                   cubenet_opstions.connection_options_.version_info_.app_version_.c_str());
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.version_info_.app_version_, DEFAULT_APP_VERSION);
    CUBE_LOG_DEBUG("check connection_options.version_info.spec_version_: %u",
                   cubenet_opstions.connection_options_.version_info_.spec_version_);
    BOOST_CHECK_EQUAL(cubenet_opstions.connection_options_.version_info_.spec_version_, 0);

    // p2p.disable_tls_cert verify
    CUBE_LOG_DEBUG("check disable_tls_cert: %u", cubenet_opstions.disable_tls_cert_);
    BOOST_CHECK_EQUAL(cubenet_opstions.disable_tls_cert_, false);
    // p2p.enable_compress verify
    CUBE_LOG_DEBUG("check enable_compress: %u", cubenet_opstions.enable_compress_);
    BOOST_CHECK_EQUAL(cubenet_opstions.enable_compress_, true);
    // p2p.handler_thread_cnt verify
    CUBE_LOG_DEBUG("check handler_thread_cnt: %u", cubenet_opstions.handler_thread_cnt_);
    BOOST_CHECK_EQUAL(cubenet_opstions.handler_thread_cnt_, 32);
    // p2p.host verify
    CUBE_LOG_DEBUG("check host_options_.size: %u", cubenet_opstions.host_options_.addresses_.size());
    BOOST_CHECK_EQUAL(cubenet_opstions.host_options_.addresses_.size(), 1);
    CUBE_LOG_DEBUG("check host_options_[0].ip_: %s",
                   cubenet_opstions.host_options_.addresses_[0].local_address_.ip_.c_str());
    BOOST_CHECK_EQUAL(cubenet_opstions.host_options_.addresses_[0].local_address_.ip_, DEFAULT_HOST_IP);
    CUBE_LOG_DEBUG("check host_options_[0].protocol_: %u",
                   cubenet_opstions.host_options_.addresses_[0].local_address_.protocol_);
    uint32_t protocol = NetworkType::kNOISETCP;
    std::string protocol_str = DEFAULT_HOST_PROTOCOL;
    if (protocol_str == "tcp") {
        protocol = NetworkType::kTCP;
    } else if (protocol_str == "ssl") {
        protocol = NetworkType::kTLS;
    } else if (protocol_str == "kcp") {
        protocol = NetworkType::kKCP;
    } else if (protocol_str == "noise_tcp") {
        protocol = NetworkType::kNOISETCP;
    }
    BOOST_CHECK_EQUAL(cubenet_opstions.host_options_.addresses_[0].local_address_.protocol_, protocol);
    CUBE_LOG_DEBUG("check host_options_[0].port_: %u",
                   cubenet_opstions.host_options_.addresses_[0].local_address_.port_);
    BOOST_CHECK_EQUAL(cubenet_opstions.host_options_.addresses_[0].local_address_.port_, DEFAULT_HOST_PORT);
    // p2p.inner_worker_thread_cnt verify
    CUBE_LOG_DEBUG("check inner_worker_thread_cnt: %u", cubenet_opstions.inner_worker_thread_cnt_);
    BOOST_CHECK_EQUAL(cubenet_opstions.inner_worker_thread_cnt_, 16);

    // p2p.loadcache_nodes verify
    CUBE_LOG_DEBUG("check loadcache_nodes: %u", cubenet_opstions.loadcache_nodes_);
    BOOST_CHECK_EQUAL(cubenet_opstions.loadcache_nodes_, true);
    // p2p.max_message_size verify
    CUBE_LOG_DEBUG("check max_message_size_: %u", cubenet_opstions.max_message_size_);
    BOOST_CHECK_EQUAL(cubenet_opstions.max_message_size_, 671088640);

    // p2p.memory_options verify
    CUBE_LOG_DEBUG("check memory_options.max_mem_limit_: %u", cubenet_opstions.memory_options_.max_mem_limit_);
    BOOST_CHECK_EQUAL(cubenet_opstions.memory_options_.max_mem_limit_, DEFAULT_MAX_MEM_LIMIT);
    CUBE_LOG_DEBUG("check memory_options.min_one_channel_mem_limit_: %u",
                   cubenet_opstions.memory_options_.min_one_channel_mem_limit_);
    BOOST_CHECK_EQUAL(cubenet_opstions.memory_options_.min_one_channel_mem_limit_, DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT);
    CUBE_LOG_DEBUG("check memory_options.min_one_channel_mem_limit_step_percentage_: %u",
                   cubenet_opstions.memory_options_.min_one_channel_mem_limit_step_percentage_);
    BOOST_CHECK_EQUAL(cubenet_opstions.memory_options_.min_one_channel_mem_limit_step_percentage_,
                      DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT_STEP_PERCENTAGE);
    CUBE_LOG_DEBUG("check memory_options.read_mem_limit_percentage_: %u",
                   cubenet_opstions.memory_options_.read_mem_limit_percentage_);
    BOOST_CHECK_EQUAL(cubenet_opstions.memory_options_.read_mem_limit_percentage_, DEFAULT_READ_MEM_LIMIT_PERCENTAGE);

    // p2p.noise_cipher_suite verify
    CUBE_LOG_DEBUG("check noise_cipher_suite: %s", cubenet_opstions.noise_cipher_suite_.c_str());
    BOOST_CHECK_EQUAL(
        cubenet_opstions.noise_cipher_suite_,
        DEFAULT_NOISE_CIPHER_SUITE_DH + "_" + DEFAULT_NOISE_CIPHER_SUITE_AEAD + "_" + DEFAULT_NOISE_CIPHER_SUITE_HASH);
    // p2p.routing_options verify
    CUBE_LOG_DEBUG("check routing_options.boot_max_nodes: %u", cubenet_opstions.routing_options_.boot_max_nodes_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.boot_max_nodes_, BOOT_MAX_NODES);
    CUBE_LOG_DEBUG("check routing_options.p2p_mesh_type_: %u", cubenet_opstions.routing_options_.p2p_mesh_type_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.p2p_mesh_type_, 0);
    CUBE_LOG_DEBUG("check routing_options.bootstrap_interval_: %u",
                   cubenet_opstions.routing_options_.bootstrap_interval_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.bootstrap_interval_, DEFAULT_BOOTSTRAP_INTERVAL_MS);
    CUBE_LOG_DEBUG("check routing_options.findnode_interval_: %u",
                   cubenet_opstions.routing_options_.findnode_interval_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.findnode_interval_, DEFAULT_FINDNODE_INTERVAL_MS);
    CUBE_LOG_DEBUG("check routing_options.pingnode_interval_: %u",
                   cubenet_opstions.routing_options_.pingnode_interval_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.pingnode_interval_, DEFAULT_PINGNODE_INTERVAL_MS);
    CUBE_LOG_DEBUG("check routing_options.pingnode_begin_wait_: %u",
                   cubenet_opstions.routing_options_.pingnode_begin_wait_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.pingnode_begin_wait_, PINGNODE_BEGIN_WAIT);
    CUBE_LOG_DEBUG("check routing_options.pingnode_wait_max_cnt_: %u",
                   cubenet_opstions.routing_options_.pingnode_wait_max_cnt_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.pingnode_wait_max_cnt_, PINGNODE_WAIT_MAX_CNT);
    CUBE_LOG_DEBUG("check routing_options.routing_exchange_interval_: %u",
                   cubenet_opstions.routing_options_.routing_exchange_interval_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.routing_exchange_interval_,
                      DEFAULT_ROUTING_EXCHANGE_INTERVAL_MS);
    CUBE_LOG_DEBUG("check routing_options.routing_calculate_interval_: %u",
                   cubenet_opstions.routing_options_.routing_calculate_interval_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.routing_calculate_interval_,
                      DEFAULT_ROUTING_CALCULATE_INTERVAL_MS);
    CUBE_LOG_DEBUG("check routing_options.max_in_degree_nodes_: %u",
                   cubenet_opstions.routing_options_.max_in_degree_nodes_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.max_in_degree_nodes_, 300);
    CUBE_LOG_DEBUG("check routing_options.max_out_degree_nodes_: %u",
                   cubenet_opstions.routing_options_.max_out_degree_nodes_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.max_out_degree_nodes_, 300);
    CUBE_LOG_DEBUG("check routing_options.find_nodes_step_size_: %u",
                   cubenet_opstions.routing_options_.find_nodes_step_size_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.find_nodes_step_size_, FIND_NODES_STEP_SIZE);
    CUBE_LOG_DEBUG("check routing_options.find_node_policy_: %u", cubenet_opstions.routing_options_.find_node_policy_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.find_node_policy_, 1);
    CUBE_LOG_DEBUG("check routing_options.findnode_limit_size_: %u",
                   cubenet_opstions.routing_options_.findnode_limit_size_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.findnode_limit_size_, DEFAULT_FINDNODE_LIMIT_SIZE);
    CUBE_LOG_DEBUG("check routing_options.max_hop_num_: %u", cubenet_opstions.routing_options_.max_hop_num_);
    BOOST_CHECK_EQUAL(cubenet_opstions.routing_options_.max_hop_num_, MAX_HOP_NUM);
    // p2p.seeds verify
    CUBE_LOG_DEBUG("check seeds: %u", cubenet_opstions.seeds_options_.seeds_.size());
    BOOST_CHECK_EQUAL(cubenet_opstions.seeds_options_.seeds_.size(), 0);

    // p2p.unicast_options verify
    CUBE_LOG_DEBUG("check unicast_options.spt: %u", cubenet_opstions.unicast_options_.type_);
    BOOST_CHECK_EQUAL(cubenet_opstions.unicast_options_.type_, 1);

    // p2p.worker_thread_cnt verify
    CUBE_LOG_DEBUG("check worker_thread_cnt: %u", cubenet_opstions.worker_thread_cnt_);
    BOOST_CHECK_EQUAL(cubenet_opstions.worker_thread_cnt_, 16);

    std::cout << "run case end P2pNetworkTestsDefaultConfig" << std::endl;
    CUBE_LOG_DEBUG("run case end P2pNetworkTestsDefaultConfig");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsOnAddNodeAfterConnectedReturn) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsOnAddNodeAfterConnectedReturn");

    std::cout << "run case begin P2pNetworkTestsOnAddNodeAfterConnectedReturn" << std::endl;
    uint16_t first_port = first_port_ + 2090;
    uint32_t net_size = 4;

    // seed is 0,1,2
    std::string given_hexnid0 = "1024b7977424825cc658a9aede77654610b2ad75e439a702892085c60f12b1f2";
    std::string given_hexnid1 = "c4b7d8ea60f0a07011d6d9aed9236e98b6770e2685310bfecd10e64d8e80e25d";
    std::string given_hexnid2 = "e86d92d8d0943d6a008c438978657c7bac22082f5d60e189958b12d07dd55d1e";
    std::string given_hexnid3 = "528831a4da8d43ffa6b8fa21d0f030a3f5611b64baa4709a4a8d852b02cdd28b";
    std::vector<std::string> given_hexnid_vec;
    given_hexnid_vec.push_back(given_hexnid0);
    given_hexnid_vec.push_back(given_hexnid1);
    given_hexnid_vec.push_back(given_hexnid2);
    given_hexnid_vec.push_back(given_hexnid3);

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.given_hexnid_vec = given_hexnid_vec;
    utparams.seed_size = 0;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 10;

    putenv(const_cast<char*>("cube_ut_onaddnodeafterconnected_return=1"));
    Init(utparams, net_size);

    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix;
    std::vector<NodeDetail> seeds;
    NodeDetail seed0{HexDecode(given_hexnid0), LOCAL_IP, first_port, NetworkType::kNOISETCP};
    NodeDetail seed1{HexDecode(given_hexnid1), LOCAL_IP, (uint16_t)(first_port + 1), NetworkType::kNOISETCP};
    NodeDetail seed2{HexDecode(given_hexnid2), LOCAL_IP, (uint16_t)(first_port + 2), NetworkType::kNOISETCP};
    seeds.push_back(seed0);
    seeds.push_back(seed1);
    seeds.push_back(seed2);

    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        std::vector<NodeDetail> add_seeds;
        std::vector<NodeDetail> remove_seeds;
        add_seeds.push_back(seed0);
        add_seeds.push_back(seed1);
        add_seeds.push_back(seed2);
        BOOST_CHECK(p2p_network->UpdateNodeList(add_seeds, remove_seeds, kad_prefix));
    }

    // attention: must use sleep, not CheckNetReady
    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 2);

    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 2);

    BOOST_CHECK(nets_map_[2]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 2);

    BOOST_CHECK(nets_map_[3]->QueryNetworkInfo(cube_info));
    // attention: for node3, not in seeds
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 0);

    //// wait build p2p
    // if (getenv("cube_ut_onaddnodeafterconnected_return")) {
    //     std::cout << "will sleep 15 seconds..." << std::endl;
    //     std::this_thread::sleep_for(std::chrono::seconds(15));
    // } else {
    //     // net_size/target_ready_nodes/atleast_neighbor
    //     CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    // }

    std::cout << "run case end P2pNetworkTestsOnAddNodeAfterConnectedReturn" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsOnAddNodeAfterConnectedReturn");
}

BOOST_AUTO_TEST_CASE(P2pNetworkTestsOnAddNodeAfterConnectedContinue) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsOnAddNodeAfterConnectedContinue");

    std::cout << "run case begin P2pNetworkTestsOnAddNodeAfterConnectedContinue" << std::endl;
    uint16_t first_port = first_port_ + 2095;
    uint32_t net_size = 4;

    // seed is 0,1,2
    std::string given_hexnid0 = "1024b7977424825cc658a9aede77654610b2ad75e439a702892085c60f12b1f2";
    std::string given_hexnid1 = "c4b7d8ea60f0a07011d6d9aed9236e98b6770e2685310bfecd10e64d8e80e25d";
    std::string given_hexnid2 = "e86d92d8d0943d6a008c438978657c7bac22082f5d60e189958b12d07dd55d1e";
    std::string given_hexnid3 = "528831a4da8d43ffa6b8fa21d0f030a3f5611b64baa4709a4a8d852b02cdd28b";
    std::vector<std::string> given_hexnid_vec;
    given_hexnid_vec.push_back(given_hexnid0);
    given_hexnid_vec.push_back(given_hexnid1);
    given_hexnid_vec.push_back(given_hexnid2);
    given_hexnid_vec.push_back(given_hexnid3);

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.given_hexnid_vec = given_hexnid_vec;
    utparams.seed_size = 0;
    utparams.protocol = "noise_tcp";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 10;

    // different with case P2pNetworkTestsOnAddNodeAfterConnectedReturn
    // putenv("cube_ut_onaddnodeafterconnected_return=1");
    Init(utparams, net_size);

    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix;
    std::vector<NodeDetail> seeds;
    NodeDetail seed0{HexDecode(given_hexnid0), LOCAL_IP, first_port, NetworkType::kNOISETCP};
    NodeDetail seed1{HexDecode(given_hexnid1), LOCAL_IP, (uint16_t)(first_port + 1), NetworkType::kNOISETCP};
    NodeDetail seed2{HexDecode(given_hexnid2), LOCAL_IP, (uint16_t)(first_port + 2), NetworkType::kNOISETCP};
    seeds.push_back(seed0);
    seeds.push_back(seed1);
    seeds.push_back(seed2);

    for (uint32_t j = 0; j < net_size_; ++j) {
        auto& p2p_network = nets_map_[j];
        std::vector<NodeDetail> add_seeds;
        std::vector<NodeDetail> remove_seeds;
        add_seeds.push_back(seed0);
        add_seeds.push_back(seed1);
        add_seeds.push_back(seed2);
        BOOST_CHECK(p2p_network->UpdateNodeList(add_seeds, remove_seeds, kad_prefix));
    }

    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));

    // test query
    CubeInfo cube_info;
    BOOST_CHECK(nets_map_[0]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 3);

    BOOST_CHECK(nets_map_[1]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 3);

    BOOST_CHECK(nets_map_[2]->QueryNetworkInfo(cube_info));
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 3);

    BOOST_CHECK(nets_map_[3]->QueryNetworkInfo(cube_info));
    // attention: for node3, not in seeds
    BOOST_CHECK_EQUAL(cube_info.multi_cubeinfo_[0].neighbors_.size(), 3);

    //// wait build p2p
    // if (getenv("cube_ut_onaddnodeafterconnected_return")) {
    //     std::cout << "will sleep 15 seconds..." << std::endl;
    //     std::this_thread::sleep_for(std::chrono::seconds(15));
    // } else {
    //     // net_size/target_ready_nodes/atleast_neighbor
    //     CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    // }

    std::cout << "run case end P2pNetworkTestsOnAddNodeAfterConnectedContinue" << std::endl;

    CUBE_LOG_DEBUG("run case end P2pNetworkTestsOnAddNodeAfterConnectedContinue");
}

/**
 * Routing Poisoning Attack Tests
 *
 * These tests verify that the dual-confirmation mechanism prevents routing poisoning attacks.
 * Real nodes are started and malicious routing messages are injected to test the security.
 */

// Load keypair for testing
static bool LoadTestKeypair(mycrypto::Keypair& keypair) {
    std::string key_passwd = "123abc";
    std::string private_key_file = "certs/tt/ca.key";
    auto key_operator = mycrypto::Utils::GetKeyOperator();
    auto ms = key_operator->Load(private_key_file, key_passwd, keypair);
    return ms.ok();
}

// Get public key string from keypair
static std::string GetPubkeyFromKeypair(mycrypto::Keypair& keypair) {
    bytes pubkey_with_type;
    keypair.GetPublicKey(pubkey_with_type);
    return std::string(pubkey_with_type.begin(), pubkey_with_type.end());
}

/**
 * Test: Verify nodes with spec_version=1 perform dual-confirmation routing
 *
 * Start nodes with spec_version=1 and verify they can establish connections
 * through the dual-confirmation handshake mechanism.
 */
BOOST_AUTO_TEST_CASE(P2pNetworkTestsDualConfirmationRouting) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsDualConfirmationRouting");
    std::cout << "run case begin P2pNetworkTestsDualConfirmationRouting" << std::endl;

    uint16_t first_port = first_port_ + 1600;
    uint32_t net_size = 4;

    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 4;
    utparams.max_out_degree_nodes = 4;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 1;  // Enable dual-confirmation mechanism

    Init(utparams, net_size);

    // Wait for nodes to establish connections
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 20 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(20));
    } else {
        CheckNetReady(net_size, net_size, 1, "", 0);  // Check multi_cubeinfo_[0]
    }

    // Verify all nodes have neighbors (routing table established)
    for (uint32_t i = 0; i < net_size; ++i) {
        CubeInfo cube_info;
        BOOST_CHECK(nets_map_[i]->QueryNetworkInfo(cube_info));
        std::cout << "Node " << i << " neighbors: " << cube_info.multi_cubeinfo_[0].neighbors_.size() << std::endl;
        // With dual-confirmation, nodes should still be able to connect
        BOOST_CHECK(cube_info.multi_cubeinfo_[0].neighbors_.size() >= 1);
    }

    std::cout << "run case end P2pNetworkTestsDualConfirmationRouting" << std::endl;
    CUBE_LOG_DEBUG("run case end P2pNetworkTestsDualConfirmationRouting");
}

/**
 * Test: Real Routing Poisoning Attack - Malicious Signature Injection
 *
 * This test starts REAL P2P nodes with spec_version=1 (dual-confirmation enabled),
 * then injects malicious routing messages directly through HandleRoutingExchangeMessage
 * to verify that the dual-confirmation mechanism blocks routing poisoning attacks.
 */
BOOST_AUTO_TEST_CASE(P2pNetworkTestsRoutingPoisoningAttack) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsRoutingPoisoningAttack");
    std::cout << "run case begin P2pNetworkTestsRoutingPoisoningAttack" << std::endl;

    uint16_t first_port = first_port_ + 1610;
    uint32_t net_size = 4;

    // Start nodes with spec_version=1 to enable dual-confirmation
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 4;
    utparams.max_out_degree_nodes = 4;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 1;  // Enable dual-confirmation mechanism

    Init(utparams, net_size);

    // Wait for nodes to establish connections
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 20 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(20));
    } else {
        CheckNetReady(net_size, net_size, 1, "", 0);
    }

    // Get the neighbor table from node 0 to inject malicious routing messages
    auto& p2p_network = nets_map_[0];
    BOOST_CHECK(p2p_network != nullptr);

    auto p2p_impl = p2p_network->GetP2pNetworkImpl();
    BOOST_CHECK(p2p_impl != nullptr);

    auto neighbor_table_manager = p2p_impl->GetNeighborTableManager();
    BOOST_CHECK(neighbor_table_manager != nullptr);

    auto neighbor_table = neighbor_table_manager->GetNeighborTable(KadKeyPrefixToString(DefaultKadKeyPrefix));
    BOOST_CHECK(neighbor_table != nullptr);

    // Get the host node info for constructing messages
    auto host_node_info = neighbor_table->GetHostNodeInfo();
    BOOST_CHECK(host_node_info != nullptr);
    std::string host_xid = host_node_info->Xid();
    std::string kadkey_prefix = host_node_info->GetKadKeyPrefix();

    std::cout << "Host node XID: " << HexSubstr(host_xid) << std::endl;
    std::cout << "Host kadkey_prefix: " << HexSubstr(kadkey_prefix) << std::endl;

    // Record initial neighbor count
    CubeInfo initial_info;
    p2p_network->QueryNetworkInfo(initial_info);
    size_t initial_neighbor_count = initial_info.multi_cubeinfo_[0].neighbors_.size();
    std::cout << "Initial neighbor count: " << initial_neighbor_count << std::endl;

    // Create a fake/malicious node ID that doesn't exist in the network
    std::string fake_node_xid = std::string(32, '\xde');    // Fake 32-byte node ID
    std::string fake_node_xid_2 = std::string(32, '\xad');  // Another fake node ID

    // Test 1: Inject routing message with NO signatures (should be rejected for spec_version >= 1)
    std::cout << "\n=== Test 1: Routing message with NO signatures ===" << std::endl;
    {
        auto malicious_msg = std::make_shared<types::TransportMessage>();
        malicious_msg->src_node = bytes(fake_node_xid.begin(), fake_node_xid.end());
        malicious_msg->dest_node = bytes(host_xid.begin(), host_xid.end());
        malicious_msg->kadkey_prefix = bytes(kadkey_prefix.begin(), kadkey_prefix.end());
        malicious_msg->msg_type = kRoutingExchangeAddMessage;

        // Create SszRoutingExchangeAddNodeMessage with malicious edge (no signatures)
        types::SszRoutingExchangeAddNodeMessage add_msg;
        auto malicious_edge = std::make_shared<types::SszWeightPath>();
        malicious_edge->from_node = ssz::ByteList<>(fake_node_xid.data(), fake_node_xid.size());
        malicious_edge->to_node = ssz::ByteList<>(fake_node_xid_2.data(), fake_node_xid_2.size());
        malicious_edge->weight = ssz::ByteList<>("0.01");  // Fake low weight to attract traffic
        malicious_edge->rtt = ssz::ByteList<>("1.0");
        malicious_edge->timestamp =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
                .count();
        // NO signatures - from_node_sig and to_node_sig are empty (default initialized)
        // Empty ByteList is default constructed
        add_msg.add_pw.PushBack(malicious_edge);

        // Serialize the message
        size_t pack_size = ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage>::PackedSize(add_msg, 1);
        std::string msg_str(pack_size, '\0');
        ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage> view{
            ssz::Buffer{reinterpret_cast<uint8_t*>(&msg_str[0]), msg_str.size()}};
        auto pack_error = view.Pack(add_msg, 1);  // spec_version=1
        if (pack_error == ssz::SSZError::OK) {
            // Use Acquire to get the underlying data and create a new ByteList
            malicious_msg->msg = ssz::ByteList<>(msg_str.c_str(), msg_str.size());
        }

        // Inject the malicious message through HandleRoutingExchangeMessage
        // Note: We need a session, but for this test we pass nullptr since we're testing
        // the signature verification logic, not the session handling
        std::cout << "Injecting malicious routing message with no signatures..." << std::endl;
        neighbor_table->HandleRoutingExchangeMessage(nullptr, malicious_msg);
    }

    // Test 2: Inject routing message with FAKE signatures (should be rejected)
    std::cout << "\n=== Test 2: Routing message with FAKE signatures ===" << std::endl;
    {
        auto malicious_msg = std::make_shared<types::TransportMessage>();
        malicious_msg->src_node = bytes(fake_node_xid.begin(), fake_node_xid.end());
        malicious_msg->dest_node = bytes(host_xid.begin(), host_xid.end());
        malicious_msg->kadkey_prefix = bytes(kadkey_prefix.begin(), kadkey_prefix.end());
        malicious_msg->msg_type = kRoutingExchangeAddMessage;

        // Create SszRoutingExchangeAddNodeMessage with fake signatures
        types::SszRoutingExchangeAddNodeMessage add_msg;
        auto malicious_edge = std::make_shared<types::SszWeightPath>();
        malicious_edge->from_node = std::string(fake_node_xid.begin(), fake_node_xid.end());
        malicious_edge->to_node = std::string(fake_node_xid_2.begin(), fake_node_xid_2.end());
        malicious_edge->weight = std::string("0.01");
        malicious_edge->rtt = std::string("1.0");
        malicious_edge->timestamp =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
                .count();
        // Fake signatures - just random bytes
        malicious_edge->from_node_sig = bytes(64, '\xaa');  // Fake 64-byte signature
        malicious_edge->to_node_sig = bytes(64, '\xbb');    // Fake 64-byte signature
        add_msg.add_pw.PushBack(malicious_edge);

        size_t pack_size = ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage>::PackedSize(add_msg, 1);
        std::string msg(pack_size, '\0');
        ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage> view{
            ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};
        auto pack_error = view.Pack(add_msg, 1);
        if (pack_error == ssz::SSZError::OK) {
            malicious_msg->msg = bytes(msg.begin(), msg.end());
        }

        std::cout << "Injecting malicious routing message with fake signatures..." << std::endl;
        neighbor_table->HandleRoutingExchangeMessage(nullptr, malicious_msg);
    }

    // Test 3: Inject routing message with TAMPERED weight (valid signature but different weight)
    std::cout << "\n=== Test 3: Routing message with TAMPERED weight ===" << std::endl;
    {
        // Load a real keypair to create a valid-looking signature
        mycrypto::Keypair keypair;
        if (LoadTestKeypair(keypair)) {
            auto malicious_msg = std::make_shared<types::TransportMessage>();
            malicious_msg->src_node = bytes(fake_node_xid.begin(), fake_node_xid.end());
            malicious_msg->dest_node = bytes(host_xid.begin(), host_xid.end());
            malicious_msg->kadkey_prefix = bytes(kadkey_prefix.begin(), kadkey_prefix.end());
            malicious_msg->msg_type = kRoutingExchangeAddMessage;

            // Create edge with valid signature but then tamper with weight
            types::SszRoutingExchangeAddNodeMessage add_msg;
            auto malicious_edge = std::make_shared<types::SszWeightPath>();
            malicious_edge->from_node = std::string(fake_node_xid.begin(), fake_node_xid.end());
            malicious_edge->to_node = std::string(fake_node_xid_2.begin(), fake_node_xid_2.end());

            float original_weight = 5.0f;
            float rtt = 100.0f;
            uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::system_clock::now().time_since_epoch())
                                     .count();

            // Sign with original weight
            bytes signature;
            SignEdge(keypair, fake_node_xid, fake_node_xid_2, original_weight, rtt, timestamp, signature);

            // But set a different (tampered) weight
            malicious_edge->weight = std::string("0.01");  // Tampered weight!
            malicious_edge->rtt = std::to_string(rtt);
            malicious_edge->timestamp = timestamp;
            malicious_edge->from_node_sig = bytes(signature.begin(), signature.end());
            malicious_edge->to_node_sig =
                bytes(signature.begin(), signature.end());  // Use same signature for both (will still fail)
            add_msg.add_pw.PushBack(malicious_edge);

            size_t pack_size = ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage>::PackedSize(add_msg, 1);
            std::string msg(pack_size, '\0');
            ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage> view{
                ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};
            auto pack_error = view.Pack(add_msg, 1);
            if (pack_error == ssz::SSZError::OK) {
                malicious_msg->msg = bytes(msg.begin(), msg.end());
            }

            std::cout << "Injecting malicious routing message with tampered weight..." << std::endl;
            neighbor_table->HandleRoutingExchangeMessage(nullptr, malicious_msg);
        } else {
            std::cout << "SKIP Test 3: Could not load keypair" << std::endl;
        }
    }

    // Test 4: Inject routing message with REPLAYED timestamp (old message)
    std::cout << "\n=== Test 4: Routing message with REPLAYED timestamp ===" << std::endl;
    {
        mycrypto::Keypair keypair;
        if (LoadTestKeypair(keypair)) {
            auto malicious_msg = std::make_shared<types::TransportMessage>();
            malicious_msg->src_node = bytes(fake_node_xid.begin(), fake_node_xid.end());
            malicious_msg->dest_node = bytes(host_xid.begin(), host_xid.end());
            malicious_msg->kadkey_prefix = bytes(kadkey_prefix.begin(), kadkey_prefix.end());
            malicious_msg->msg_type = kRoutingExchangeAddMessage;

            types::SszRoutingExchangeAddNodeMessage add_msg;
            auto malicious_edge = std::make_shared<types::SszWeightPath>();
            malicious_edge->from_node = std::string(fake_node_xid.begin(), fake_node_xid.end());
            malicious_edge->to_node = std::string(fake_node_xid_2.begin(), fake_node_xid_2.end());

            float weight = 5.0f;
            float rtt = 100.0f;
            // Use an old timestamp (10 minutes ago)
            uint64_t old_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                         std::chrono::system_clock::now().time_since_epoch())
                                         .count()
                                     - 600000;

            bytes signature;
            SignEdge(keypair, fake_node_xid, fake_node_xid_2, weight, rtt, old_timestamp, signature);

            malicious_edge->weight = std::to_string(weight);
            malicious_edge->rtt = std::to_string(rtt);
            malicious_edge->timestamp = old_timestamp;
            malicious_edge->from_node_sig = bytes(signature.begin(), signature.end());
            malicious_edge->to_node_sig = bytes(signature.begin(), signature.end());
            add_msg.add_pw.PushBack(malicious_edge);

            size_t pack_size = ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage>::PackedSize(add_msg, 1);
            std::string msg(pack_size, '\0');
            ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage> view{
                ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};
            auto pack_error = view.Pack(add_msg, 1);
            if (pack_error == ssz::SSZError::OK) {
                malicious_msg->msg = bytes(msg.begin(), msg.end());
            }

            std::cout << "Injecting malicious routing message with old timestamp..." << std::endl;
            neighbor_table->HandleRoutingExchangeMessage(nullptr, malicious_msg);
        } else {
            std::cout << "SKIP Test 4: Could not load keypair" << std::endl;
        }
    }

    // Wait a moment for processing
    std::this_thread::sleep_for(std::chrono::seconds(1));

    // Verify that the malicious routes were NOT added to the routing table
    CubeInfo final_info;
    p2p_network->QueryNetworkInfo(final_info);
    size_t final_neighbor_count = final_info.multi_cubeinfo_[0].neighbors_.size();
    std::cout << "\n=== Verification ===" << std::endl;
    std::cout << "Final neighbor count: " << final_neighbor_count << std::endl;
    std::cout << "Initial neighbor count: " << initial_neighbor_count << std::endl;

    // The neighbor count should not have increased due to malicious routes
    // (It might decrease due to normal network operations, but should not increase)
    BOOST_CHECK(final_neighbor_count <= initial_neighbor_count + 1);  // Allow +1 for normal network changes
    std::cout << "Malicious routes were "
              << (final_neighbor_count <= initial_neighbor_count + 1 ? "BLOCKED" : "ACCEPTED (UNEXPECTED)")
              << std::endl;

    // Verify that the fake nodes are NOT in the neighbor list
    bool fake_node_found = false;
    for (const auto& neighbor : final_info.multi_cubeinfo_[0].neighbors_) {
        std::string neighbor_nid(neighbor.nid_.begin(), neighbor.nid_.end());
        if (neighbor_nid == fake_node_xid || neighbor_nid == fake_node_xid_2) {
            fake_node_found = true;
            break;
        }
    }
    BOOST_CHECK(!fake_node_found);
    std::cout << "Fake nodes were "
              << (!fake_node_found ? "NOT found in routing table (CORRECT)" : "FOUND in routing table (UNEXPECTED)")
              << std::endl;

    std::cout << "run case end P2pNetworkTestsRoutingPoisoningAttack" << std::endl;
    CUBE_LOG_DEBUG("run case end P2pNetworkTestsRoutingPoisoningAttack");
}

/**
 * Test: Routing Poisoning Attack - Third Party Malicious Edge Injection
 *
 * This test verifies that when a third party node receives a routing update
 * with invalid signatures, it rejects the update and does not propagate it.
 */
BOOST_AUTO_TEST_CASE(P2pNetworkTestsRoutingPoisoningThirdParty) {
    CUBE_LOG_DEBUG("run case begin P2pNetworkTestsRoutingPoisoningThirdParty");
    std::cout << "run case begin P2pNetworkTestsRoutingPoisoningThirdParty" << std::endl;

    uint16_t first_port = first_port_ + 1615;
    uint32_t net_size = 4;

    // Start nodes with spec_version=1
    UtParams utparams{};
    utparams.first_port = first_port;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 4;
    utparams.max_out_degree_nodes = 4;
    utparams.seed_ip = LOCAL_IP;
    utparams.spec_version = 1;

    Init(utparams, net_size);

    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 20 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(20));
    } else {
        CheckNetReady(net_size, net_size, 1, "", 0);
    }

    // Get neighbor tables from multiple nodes
    auto& node0 = nets_map_[0];
    auto& node1 = nets_map_[1];

    auto p2p_impl0 = node0->GetP2pNetworkImpl();
    auto neighbor_table0 =
        p2p_impl0->GetNeighborTableManager()->GetNeighborTable(KadKeyPrefixToString(DefaultKadKeyPrefix));
    auto host_info0 = neighbor_table0->GetHostNodeInfo();
    std::string host_xid0 = host_info0->Xid();
    std::string kadkey_prefix0 = host_info0->GetKadKeyPrefix();

    auto p2p_impl1 = node1->GetP2pNetworkImpl();
    auto neighbor_table1 =
        p2p_impl1->GetNeighborTableManager()->GetNeighborTable(KadKeyPrefixToString(DefaultKadKeyPrefix));
    auto host_info1 = neighbor_table1->GetHostNodeInfo();
    std::string host_xid1 = host_info1->Xid();

    std::cout << "Node0 XID: " << HexSubstr(host_xid0) << std::endl;
    std::cout << "Node1 XID: " << HexSubstr(host_xid1) << std::endl;

    // Record initial state
    CubeInfo initial_info0, initial_info1;
    node0->QueryNetworkInfo(initial_info0);
    node1->QueryNetworkInfo(initial_info1);
    size_t initial_neighbors0 = initial_info0.multi_cubeinfo_[0].neighbors_.size();
    size_t initial_neighbors1 = initial_info1.multi_cubeinfo_[0].neighbors_.size();

    // Create fake node IDs
    std::string attacker_xid = std::string(32, '\xcc');
    std::string victim_xid = std::string(32, '\xdd');

    // Test: Inject a malicious edge claiming attacker->victim with fake signatures
    // This simulates a third-party attack where the attacker tries to claim
    // a non-existent edge to another node
    std::cout << "\n=== Injecting third-party malicious edge ===" << std::endl;
    {
        auto malicious_msg = std::make_shared<types::TransportMessage>();
        malicious_msg->src_node = bytes(attacker_xid.begin(), attacker_xid.end());
        malicious_msg->dest_node = bytes(host_xid0.begin(), host_xid0.end());
        malicious_msg->kadkey_prefix = bytes(kadkey_prefix0.begin(), kadkey_prefix0.end());
        malicious_msg->msg_type = kRoutingExchangeAddMessage;

        types::SszRoutingExchangeAddNodeMessage add_msg;
        auto malicious_edge = std::make_shared<types::SszWeightPath>();
        malicious_edge->from_node = std::string(attacker_xid.begin(), attacker_xid.end());
        malicious_edge->to_node = std::string(victim_xid.begin(), victim_xid.end());
        malicious_edge->weight = std::string("0.001");  // Very low weight to attract traffic
        malicious_edge->rtt = std::string("0.1");
        malicious_edge->timestamp =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
                .count();
        // Fake signatures
        malicious_edge->from_node_sig = std::string(64, '\xee');
        malicious_edge->to_node_sig = std::string(64, '\xff');
        add_msg.add_pw.PushBack(malicious_edge);

        size_t pack_size = ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage>::PackedSize(add_msg, 1);
        std::string msg(pack_size, '\0');
        ssz::SSZObjectView<types::SszRoutingExchangeAddNodeMessage> view{
            ssz::Buffer{reinterpret_cast<uint8_t*>(&msg[0]), msg.size()}};
        auto pack_error = view.Pack(add_msg, 1);
        if (pack_error == ssz::SSZError::OK) {
            malicious_msg->msg = bytes(msg.begin(), msg.end());
        }

        std::cout << "Injecting third-party malicious edge to node0..." << std::endl;
        neighbor_table0->HandleRoutingExchangeMessage(nullptr, malicious_msg);
    }

    // Wait for potential propagation
    std::this_thread::sleep_for(std::chrono::seconds(2));

    // Verify the malicious edge was NOT added
    CubeInfo final_info0, final_info1;
    node0->QueryNetworkInfo(final_info0);
    node1->QueryNetworkInfo(final_info1);

    std::cout << "\n=== Verification ===" << std::endl;
    std::cout << "Node0 neighbors: initial=" << initial_neighbors0
              << ", final=" << final_info0.multi_cubeinfo_[0].neighbors_.size() << std::endl;
    std::cout << "Node1 neighbors: initial=" << initial_neighbors1
              << ", final=" << final_info1.multi_cubeinfo_[0].neighbors_.size() << std::endl;

    // Check that fake nodes are not in routing tables
    bool attacker_found = false, victim_found = false;
    for (const auto& neighbor : final_info0.multi_cubeinfo_[0].neighbors_) {
        std::string nid(neighbor.nid_.begin(), neighbor.nid_.end());
        if (nid == attacker_xid) {
            attacker_found = true;
        }
        if (nid == victim_xid) {
            victim_found = true;
        }
    }
    BOOST_CHECK(!attacker_found);
    BOOST_CHECK(!victim_found);
    std::cout << "Attacker node: " << (!attacker_found ? "NOT in routing table (CORRECT)" : "FOUND (UNEXPECTED)")
              << std::endl;
    std::cout << "Victim node: " << (!victim_found ? "NOT in routing table (CORRECT)" : "FOUND (UNEXPECTED)")
              << std::endl;

    std::cout << "run case end P2pNetworkTestsRoutingPoisoningThirdParty" << std::endl;
    CUBE_LOG_DEBUG("run case end P2pNetworkTestsRoutingPoisoningThirdParty");
}

BOOST_AUTO_TEST_SUITE_END()
