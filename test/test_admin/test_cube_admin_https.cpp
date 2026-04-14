// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <unistd.h>

#include <boost/test/unit_test.hpp>
#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/http_proxy/cube_http_utils.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_p2p_network_impl/ut_p2p_network_impl.h"
#include "test/test_utils/test_utils.h"

using namespace cubenet;

struct test_cube_admin_https_fixture {
public:
    test_cube_admin_https_fixture() : nets_map_(), nodes_map_(), msg_map_() {
        std::cout << "call test_cube_admin_https_fixture() ..." << std::endl;
    }

    ~test_cube_admin_https_fixture() {
        std::cout << "call ~test_cube_admin_https_fixture() ..." << std::endl;
        // shutdown all p2p network
        for (uint32_t j = 0; j < net_size_ && !nets_map_.empty(); ++j) {
            auto& p2p_network = nets_map_[j];
            p2p_network->Shutdown();
            p2p_network = nullptr;
        }
    }

public:
    std::mutex mutex_;
    std::map<uint32_t, std::shared_ptr<UnitTestP2pNetworkImpl>> nets_map_;
    std::map<uint32_t, std::string> nodes_map_;
    std::map<std::string, MessageStat> msg_map_;
    uint32_t net_size_ = 4;
    uint32_t first_port_ = FIRST_PORT_ADMIN_HTTPS;

public:
    bool Init(uint16_t first_port, uint32_t http_status = 0) {
        for (uint32_t j = 0; j < net_size_; ++j) {
            StartNode(j, first_port, http_status);
        }
        std::cout << "build " << nets_map_.size() << " p2p networks, please wait..." << std::endl;
        return true;
    }

    bool StartNode(uint32_t index, uint16_t first_port, uint32_t http_status = 0) {
        // attention: set http status true
        UtParams utparams;
        utparams.index = index;
        utparams.first_port = first_port;
        utparams.http_status = http_status;
        std::string node_config = UpdateConfig(utparams);
        auto p2p_network = std::make_shared<UnitTestP2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        BOOST_CHECK(p2p_network->InitializeWithContent(node_config));

        auto handle_message_callback = [index, p2p_network, this](
                                           const cubenet::KadKeyPrefix& kadkey_prefix,
                                           const cubenet::bytes& src_nid,
                                           std::shared_ptr<cubenet::bytes> raw_data) {
            CUBE_LOG_DEBUG("recv msg from %s",
                           HexSubstr(std::string(src_nid.begin(), src_nid.end())).c_str());
            std::cout << "node" << index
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
            nets_map_.emplace(std::make_pair(index, p2p_network));
            auto hex_nid = CreateHexNid(index);
            nodes_map_[index] = hex_nid;
        }

        return true;
    };

    uint32_t GetNetSize() { return net_size_; }

    bool CheckNetReady(uint32_t net_size, uint32_t target_ready_nodes, uint32_t eachnode_atleast_neighbor = 1,
                       const std::string& kadkey_prefix = "", uint32_t net_index = 0) {
      auto begin = std::chrono::system_clock::now();

      while (1) {
        uint32_t total_ready_nodes = 0;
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
        if (total_ready_nodes == target_ready_nodes) {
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



};

BOOST_FIXTURE_TEST_SUITE(CubeAdminHttpsTests, test_cube_admin_https_fixture)

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsQuery) {
    std::cout << "run case begin CubeAdminHttpsTestsQuery" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsQuery");
    uint16_t first_port = first_port_ + 0;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }
    // why? because recalculate route path of name:spt is not ready yet when net ready
    std::this_thread::sleep_for(std::chrono::seconds(15));

    // handle http request

    // Synchronous request examples
    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);
    try {
        std::cout << "GET request to http://" << node0_admin_https_host  << "/api/get" << std::endl;
        auto r1 = client.request("GET", "/api/get");
        std::cout << "Response status_code:" << r1->status_code
                  << " content: " << r1->content.rdbuf() << std::endl
                  << std::endl;  // Alternatively, use the convenience function r1->content.string()
        BOOST_CHECK(r1->status_code == "200 OK");

        // Client examples
        std::string json_string = "{\"firstName\": \"John\",\"lastName\": \"Smith\",\"age\": 25}";
        std::cout << "POST request to http://" << node0_admin_https_host  << "/api/post" << std::endl;
        auto r2 = client.request("POST", "/api/post", json_string);
        std::cout << "Response status_code:" << r2->status_code
                  << " content: " << r2->content.rdbuf() << std::endl
                  << std::endl;
        BOOST_CHECK(r2->status_code == "200 OK");
    } catch (const SimpleWeb::system_error& e) {
        std::cerr << "Client request error: " << e.what() << std::endl;
    }

    /*
        """
        payload = {
          "request": {
            "command": "TestUnicastBandwithSync",
            "args": {
              "arga": "xxx",
              "argb": "xxx"
            }
          }
        }
        response = {
            'response': {
                'status': 'ok/error',
                'info': None
            }
        }
        """
    */

    try {
        // test /api/ping
        {
            std::string json_string = R"({
            "request": {
                "command": "Ping",
                "args": {
                }
            }
        })";
            std::string api_route = "/api/ping";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
        }

        // test /api/query
        {
            std::string json_string = R"({
            "request": {
                "command": "GetBootstrapSeeds",
                "args": {
                }
            }
        })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "GetAlarm",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "GetHostNodeInfo",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
            auto info_root = r_root.get_child("response").get_child("info");
            for (const auto& item : info_root) {
                auto xid = item.second.get<std::string>("xid");
                // BOOST_CHECK(xid ==
                // "00000000000000006163636f756e746163636f756e746163636f756e746163636f756e7430303030");
                BOOST_CHECK(!xid.empty());
            }
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "GetAllNetNodeInfo",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
        }



        {
            std::string json_string = R"({
        "request": {
            "command": "GetAllSessionsInfo",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
        }


        {
            std::string json_string = R"({
        "request": {
            "command": "GetReachRate",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
            auto info_root = r_root.get_child("response").get_child("info");
            for (const auto& item : info_root) {
                auto xid = item.second.get<std::string>("xid");
                auto reach_rate = item.second.get<uint32_t>("reach_rate");
                auto total_node_size = item.second.get<uint32_t>("total_node_size");
                BOOST_CHECK(reach_rate == 100);
                // should equal net_size_
                BOOST_CHECK(total_node_size == 4);
            }
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "GetReachInfo",
            "args": {
                "hex_dest_node":"6163636f756e746163636f756e746163636f756e746163636f756e7430303055"
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            // attention: status is error, because dest node not exist
            BOOST_CHECK(status == "error");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
            auto info_root = r_root.get_child("response").get_child("info");
            auto total_weight = info_root.get<std::string>("total_weight");
            // dest node not exist, so can not reach
            BOOST_CHECK(total_weight == "999999");
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "GetAllReachInfo",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
        }

        {
            std::string json_string = R"({
        "request_invalid": {
            "command": "GetAllReachInfo",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "400 Bad Request");
        }

        {
            std::string json_string = R"({
        "request": {
            "command_invalid": "GetAllReachInfo",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "400 Bad Request");
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "GetAllReachInfo",
            "args_invalid": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "400 Bad Request");
        }

        // getalivecheckinfo
        {
            std::string json_string = R"({
            "request": {
                "command": "GetAliveCheckInfo",
                "args": {
                }
            }
        })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
        }



    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsQuery catch exception:" << error.what() << std::endl;
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsUnicastSync) {
    std::cout << "run case begin CubeAdminHttpsTestsUnicastSync" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsUnicastSync");
    uint16_t first_port = first_port_ + 210;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);

    try {
        {
            std::string json_string = R"({
        "request": {
            "command": "TestUnicastBandwithSync",
            "args": {
                "xnetwork_id": 0,
                "data_size":300,
                "hex_dest_node":"6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
                "run_seconds": 30
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        std::cout << "will sleep 30 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(30));
        {
            std::string json_string = R"({
        "request": {
            "command": "AsyncQuery",
            "args": {
                "command": "TestUnicastBandwithSync"
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsUnicastSync catch exception:" << error.what() << std::endl;
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsUnicastAsync) {
    std::cout << "run case begin CubeAdminHttpsTestsUnicastAsync" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsUnicastAsync");
    uint16_t first_port = first_port_ + 500;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);

    try {
        {
            std::string json_string = R"({
        "request": {
            "command": "TestUnicastBandwithAsync",
            "args": {
                "xnetwork_id": 0,
                "data_size":300,
                "hex_dest_node":"6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
                "run_seconds": 30,
                "send_sleep_ms": 10,
                "thread_num": 2
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(30));
        {
            std::string json_string = R"({
        "request": {
            "command": "AsyncQuery",
            "args": {
                "command": "TestUnicastBandwithAsync"
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsUnicastAsync catch exception:" << error.what() << std::endl;
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsBroadcastBandwithAsync) {
    std::cout << "run case begin CubeAdminHttpsTestsBroadcastBandwithAsync" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsBroadcastBandwithAsync");
    uint16_t first_port = first_port_ + 700;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);

    try {
        {
            std::string json_string = R"({
        "request": {
            "command": "TestBroadcastBandwithAsync",
            "args": {
                "xnetwork_id": 0,
                "data_size":300,
                "run_seconds": 30,
                "send_sleep_ms": 10,
                "thread_num": 2
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        std::cout << "will sleep 30 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(30));
        {
            std::string json_string = R"({
        "request": {
            "command": "AsyncQuery",
            "args": {
                "command": "TestBroadcastBandwithAsync"
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsBroadcastBandwithAsync catch exception:" << error.what()
                  << std::endl;
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsUnicastCoverageAndLatency) {
    std::cout << "run case begin CubeAdminHttpsTestsUnicastCoverageAndLatency" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsUnicastCoverageAndLatency");
    uint16_t first_port = first_port_ + 900;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);

    try {
        {
            std::string json_string = R"({
        "request": {
            "command": "TestUnicastCoverageAndLatency",
            "args": {
                "xnetwork_id": 0,
                "hex_dest_node":"6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
                "data_size":300,
                "run_seconds": 30
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        std::cout << "will sleep 30 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(30));
        {
            std::string json_string = R"({
        "request": {
            "command": "AsyncQuery",
            "args": {
                "command": "TestUnicastCoverageAndLatency"
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsUnicastCoverageAndLatency catch exception:" << error.what()
                  << std::endl;
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsBroadcastCoverageAndLatency) {
    std::cout << "run case begin CubeAdminHttpsTestsBroadcastCoverageAndLatency" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsBroadcastCoverageAndLatency");
    uint16_t first_port = first_port_ + 1100;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);

    try {
        {
            std::string json_string = R"({
        "request": {
            "command": "TestBroadcastCoverageAndLatency",
            "args": {
                "xnetwork_id": 0,
                "total_nodes": 4,
                "data_size":300,
                "run_seconds": 30
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        std::cout << "will sleep 30 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(30));
        {
            std::string json_string = R"({
        "request": {
            "command": "AsyncQuery",
            "args": {
                "command": "TestBroadcastCoverageAndLatency"
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsBroadcastCoverageAndLatency catch exception:" << error.what()
                  << std::endl;
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsAddRemoveNetwork) {
    std::cout << "run case begin CubeAdminHttpsTestsAddRemoveNetwork" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsAddRemoveNetwork");
    uint16_t first_port = first_port_ + 1300;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);

    try {
        {
            std::string json_string = R"({
        "request": {
            "command":"TestAddNetwork",
            "args":{
                "xnetwork_id": 1,
                "seeds": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303032",
                        "port": 19232
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
                        "port": 19233
                    }
                ],
                "subnetworkroutingoptions": {
                    "p2p_mesh_type": "full",
                    "max_in_degree_nodes": 100,
                    "max_out_degree_nodes": 100
                }
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "GetHostNodeInfo",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
            auto info_root = r_root.get_child("response").get_child("info");
            bool xnetwork_id1_exist = false;
            for (const auto& item : info_root) {
                auto xid = item.second.get<std::string>("xid");
                std::cout << "GetHostNodeInfo xid:" << xid << std::endl;
                // BOOST_CHECK(xid ==
                // "00000000000000006163636f756e746163636f756e746163636f756e746163636f756e7430303030");
                BOOST_CHECK(!xid.empty());                if (xid ==
                    "01000000000000006163636f756e746163636f756e746163636f756e746163636f756e7430303030") {
                    xnetwork_id1_exist = true;
                    break;
                }
            }
            BOOST_CHECK(xnetwork_id1_exist);
        }

        {
            std::string json_string = R"({
        "request": {
            "command":"TestRemoveNetwork",
            "args":{
                "xnetwork_id": 1,
                "seeds": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303032",
                        "port": 19232
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
                        "port": 19233
                    }
                ]
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "GetHostNodeInfo",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
            auto info_root = r_root.get_child("response").get_child("info");
            bool xnetwork_id1_exist = false;
            for (const auto& item : info_root) {
                auto xid = item.second.get<std::string>("xid");
                // BOOST_CHECK(xid ==
                // "00000000000000006163636f756e746163636f756e746163636f756e746163636f756e7430303030");
                BOOST_CHECK(!xid.empty());
                if (xid ==
                    "01000000000000006163636f756e746163636f756e746163636f756e746163636f756e74303030"
                    "30") {
                    xnetwork_id1_exist = true;
                    break;
                }
            }
            BOOST_CHECK(!xnetwork_id1_exist);
        }


        {
            std::string json_string = R"({
        "request_invalid": {
            "command": "testunicastbandwithsync",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "400 Bad Request");
        }

        {
            std::string json_string = R"({
        "request": {
            "command_invalid": "testunicastbandwithsync",
            "args": {
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "400 Bad Request");
        }

        {
            std::string json_string = R"({
        "request": {
            "command": "testunicastbandwithsync",
            "args_invalid": {
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "400 Bad Request");
        }


    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsAddRemoveNetwork catch exception:" << error.what() << std::endl;
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsApiAdmin) {
    std::cout << "run case begin CubeAdminHttpsTestsApiAdmin" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsApiAdmin");
    uint16_t first_port = first_port_ + 1500;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);

    try {
        // test /api/admin  only for coverage
        {
            std::string json_string = R"({
                "request": {
                    "command": "someadmin_api",
                    "args": {
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsApiAdmin catch exception:" << error.what() << std::endl;
    }
    CUBE_LOG_DEBUG("run case end CubeAdminHttpsTestsApiAdmin");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsApiGraph) {
    std::cout << "run case begin CubeAdminHttpsTestsApiGraph" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsApiGraph");
    uint16_t first_port = first_port_ + 1700;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpsClient client(node0_admin_https_host, false);

    try {
        // test /api/graph only for coverage
        {
            std::string json_string = R"({
                "request": {
                    "command": "some_api_graph_args",
                    "args": {
                    }
                }
            })";
            std::string api_route = "/api/graph/fields";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("GET", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        {
            std::string json_string = R"({
                "request": {
                    "command": "some_api_graph_args",
                    "args": {
                    }
                }
            })";
            std::string api_route = "/api/graph/data?type=1";
            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("GET", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsApiGraph catch exception:" << error.what() << std::endl;
    }
    std::cout << "run case end CubeAdminHttpsTestsApiGraph" << std::endl;
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpsTestsApiAdminResetConnections) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpsTestsApiAdminResetConnections");
    std::cout << "run case begin CubeAdminHttpsTestsApiAdminResetConnections" << std::endl;

    uint16_t first_port = first_port_ + 1900;
    uint32_t http_status = net_size_;
    Init(first_port, http_status);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    {
        CubeInfo cube_info0;
        BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_.size(), 1);
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_[0].neighbors_.size(), 3);

        CubeInfo cube_info1;
        BOOST_CHECK(nets_map_[1]->QueryNeighborsInfo(cube_info1));
        BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_.size(), 1);
        BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_[0].neighbors_.size(), 3);
    }


    std::string node0_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 0 + 55);
    std::string node0_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 0 + 155);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

    std::string node1_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 1 + 55);
    std::string node1_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 1 + 155);
    // "0.0.0.0:30230"
    HttpClient client1(node1_admin_http_host);

    std::string node2_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 2 + 55);
    std::string node2_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 2 + 155);
    // "0.0.0.0:30230"
    HttpClient client2(node2_admin_http_host);

    std::string node3_admin_http_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 3 + 55);
    std::string node3_admin_https_host =
        std::string("0.0.0.0:") + std::to_string(first_port + 3 + 155);
    // "0.0.0.0:30230"
    HttpClient client3(node3_admin_http_host);


    try {
        // test /api/admin   resetconnections
        {
            std::string json_string = R"({
                    "request": {
                        "command": "ResetConnections",
                        "argsobj": {
                            "node": [
                                "6163636f756e746163636f756e746163636f756e746163636f756e7430303031"
                            ]
                        }
                    }
            })";
            std::string api_route = "/api/admin";

            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");


        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsApiAdminResetConnections catch exception:" << error.what() << std::endl;
    }

    {
        CubeInfo cube_info0;
        BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_.size(), 1);
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_[0].neighbors_.size(), 2);
    }

    std::cout << "will sleep 10 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(10));

    {
        CubeInfo cube_info0;
        BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_.size(), 1);
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_[0].neighbors_.size(), 3);
    }


    // reset all nids
    try {
        // test /api/admin   resetconnections
        {
            std::string json_string = R"({
                    "request": {
                        "command": "ResetConnections",
                        "argsobj": {
                            "node": []
                        }
                    }
            })";
            std::string api_route = "/api/admin";

            std::cout << "POST request to http://" << node0_admin_https_host  << api_route
                      << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content
                      << std::endl
                      << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");


        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpsTestsApiAdminResetConnections catch exception:" << error.what() << std::endl;
    }

    {
        CubeInfo cube_info0;
        BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_.size(), 1);
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_[0].neighbors_.size(), 0);
    }

    std::cout << "will sleep 15 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(15));

    {
        CubeInfo cube_info0;
        BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_.size(), 1);
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_[0].neighbors_.size(), 3);
    }


    std::cout << "run case end CubeAdminHttpsTestsApiAdminResetConnections" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpsTestsApiAdminResetConnections");
}

BOOST_AUTO_TEST_SUITE_END()