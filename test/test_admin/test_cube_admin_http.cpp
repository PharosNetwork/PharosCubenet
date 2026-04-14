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

struct test_cube_admin_http_fixture {
  public:
    test_cube_admin_http_fixture() : nets_map_(), nodes_map_(), msg_map_() {
        std::cout << "call test_cube_admin_http_fixture() ..." << std::endl;
    }

    ~test_cube_admin_http_fixture() {
        std::cout << "call ~test_cube_admin_http_fixture() ..." << std::endl;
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
    uint32_t first_port_ = FIRST_PORT_ADMIN_HTTP;

  public:
    bool Init(uint16_t first_port, uint32_t http_status = 0, const std::string& protocol = "ssl") {
        for (uint32_t j = 0; j < net_size_; ++j) {
            StartNode(j, first_port, http_status, protocol);
        }
        std::cout << "build " << nets_map_.size() << " p2p networks, please wait..." << std::endl;
        return true;
    }

    bool StartNode(uint32_t index, uint16_t first_port, uint32_t http_status = 0, const std::string& protocol = "ssl") {
        // attention: set http status true
        UtParams utparams;
        utparams.index = index;
        utparams.first_port = first_port;
        utparams.http_status = http_status;
        utparams.protocol = protocol;
        std::string node_config = UpdateConfig(utparams);
        auto p2p_network = std::make_shared<UnitTestP2pNetworkImpl>();
        BOOST_CHECK(p2p_network);
        BOOST_CHECK(p2p_network->InitializeWithContent(node_config));
        CUBE_LOG_DEBUG("node_config: %s", node_config.c_str());
        std::cout << "node_config: " << node_config << std::endl;

        auto handle_message_callback = [index, p2p_network, this](const cubenet::KadKeyPrefix& kadkey_prefix,
                                                                  const cubenet::bytes& src_nid,
                                                                  std::shared_ptr<cubenet::bytes> raw_data) {
            CUBE_LOG_DEBUG("recv msg from %s", HexSubstr(std::string(src_nid.begin(), src_nid.end())).c_str());
            std::cout << "node" << index << " recv msg from:" << HexSubstr(std::string(src_nid.begin(), src_nid.end()))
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

    uint32_t GetNetSize() {
        return net_size_;
    }

    bool CheckNetReady(uint32_t net_size,
                       uint32_t target_ready_nodes,
                       uint32_t eachnode_atleast_neighbor = 1,
                       const std::string& kadkey_prefix = "",
                       uint32_t net_index = 0) {
        auto begin = std::chrono::system_clock::now();

        while (1) {
            uint32_t total_ready_nodes = 0;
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

                uint32_t size = cube_info.multi_cubeinfo_[uint32_t(target_net_index)].neighbors_.size();
                if (size >= eachnode_atleast_neighbor) {
                    ++total_ready_nodes;
                }
            }

            auto end = std::chrono::system_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin);
            if (total_ready_nodes == target_ready_nodes) {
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
};

BOOST_FIXTURE_TEST_SUITE(CubeAdminHttpTests, test_cube_admin_http_fixture)

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsQuery) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsQuery");
    std::cout << "run case begin CubeAdminHttpTestsQuery" << std::endl;

    uint16_t first_port = first_port_ + 0;
    Init(first_port, 1, "noise_tcp");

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
    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);
    try {
        std::cout << "GET request to http://" << node0_admin_http_host << "/api/get" << std::endl;
        auto r1 = client.request("GET", "/api/get");
        std::cout << "Response status_code:" << r1->status_code << " content: " << r1->content.rdbuf() << std::endl
                  << std::endl;  // Alternatively, use the convenience function r1->content.string()
        BOOST_CHECK(r1->status_code == "200 OK");

        // Client examples
        std::string json_string = "{\"firstName\": \"John\",\"lastName\": \"Smith\",\"age\": 25}";
        std::cout << "POST request to http://" << node0_admin_http_host << "/api/post" << std::endl;
        auto r2 = client.request("POST", "/api/post", json_string);
        std::cout << "Response status_code:" << r2->status_code << " content: " << r2->content.rdbuf() << std::endl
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
        }

        // GetNetworkInfo
        {
            std::string json_string = R"({
            "request": {
                "command": "GetNetworkInfo",
                "args": {
					"xnetwork_id": 0
                }
            }
        })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            	"command_invalid": "GetNetworkInfo",
            	"args_invalid": {
           		}
        		}
    		})";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "400 Bad Request");
        }

        // GetCubenetConfigInfo
        {
            std::string json_string = R"({
            "request": {
                "command": "GetCubenetConfigInfo",
                "args": {}
            }
        })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
        }

        // GetRoutePathInfo
        {
            std::string json_string = R"({
            "request": {
                "command": "GetRoutePathInfo",
                "args": {
					"path_type": 0,
					"target_nid": ""
                }
            }
        })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
                "command": "GetRoutePathInfo",
                "args": {
					"path_type": 1,
					"target_nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303055"
                }
            }
        })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
        std::cout << "run CubeAdminHttpTestsQuery catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsQuery" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsQuery");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsUnicastSync) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsUnicastSync");
    std::cout << "run case begin CubeAdminHttpTestsUnicastSync" << std::endl;
    uint16_t first_port = first_port_ + 200;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsUnicastSync catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsUnicastSync" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsUnicastSync");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsUnicastAsync) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsUnicastAsync");
    std::cout << "run case begin CubeAdminHttpTestsUnicastAsync" << std::endl;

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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsUnicastAsync catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsUnicastAsync" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsUnicastAsync");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsBroadcastBandwithAsync) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsBroadcastBandwithAsync");
    std::cout << "run case begin CubeAdminHttpTestsBroadcastBandwithAsync" << std::endl;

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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsBroadcastBandwithAsync catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsBroadcastBandwithAsync" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsBroadcastBandwithAsync");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsUnicastCoverageAndLatency) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsUnicastCoverageAndLatency");
    std::cout << "run case begin CubeAdminHttpTestsUnicastCoverageAndLatency" << std::endl;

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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

    try {
        {
            std::string json_string = R"({
        "request": {
            "command": "TestUnicastCoverageAndLatency",
            "args": {
                "xnetwork_id": 0,
                "hex_dest_node":"6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
                "data_size":300,
                "run_seconds": 20
            }
        }
    })";
            std::string api_route = "/api/command";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

        std::cout << "will sleep 20 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(20));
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsUnicastCoverageAndLatency catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsUnicastCoverageAndLatency" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsUnicastCoverageAndLatency");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsBroadcastCoverageAndLatency) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsBroadcastCoverageAndLatency");
    std::cout << "run case begin CubeAdminHttpTestsBroadcastCoverageAndLatency" << std::endl;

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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsBroadcastCoverageAndLatency catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsBroadcastCoverageAndLatency" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsBroadcastCoverageAndLatency");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsAddRemoveNetwork) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsAddRemoveNetwork");
    std::cout << "run case begin CubeAdminHttpTestsAddRemoveNetwork" << std::endl;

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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "400 Bad Request");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsAddRemoveNetwork catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsAddRemoveNetwork" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsAddRemoveNetwork");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsApiAdmin) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsApiAdmin");
    std::cout << "run case begin CubeAdminHttpTestsApiAdmin" << std::endl;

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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdmin catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsApiAdmin" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsApiAdmin");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsApiGraph) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsApiGraph");
    std::cout << "run case begin CubeAdminHttpTestsApiGraph" << std::endl;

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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("GET", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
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
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("GET", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiGraph catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsApiGraph" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsApiGraph");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsOnlyCoverage1) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsOnlyCoverage1");
    std::cout << "run case begin CubeAdminHttpTestsOnlyCoverage1" << std::endl;

    // set cube_data_server true
    UtParams utparams;
    utparams.index = 0;
    utparams.first_port = 1200;
    utparams.protocol = "ssl";
    utparams.broadcast_strategy = "spt";
    utparams.max_in_degree_nodes = 10;
    utparams.max_out_degree_nodes = 8;
    utparams.verify_node_cert = false;
    utparams.cube_data_server = true;

    std::string node_config = UpdateConfig(utparams);
    auto p2p_network = std::make_shared<UnitTestP2pNetworkImpl>();
    BOOST_CHECK(p2p_network);
    BOOST_CHECK(p2p_network->InitializeWithContent(node_config));
    std::cout << node_config << std::endl;
    p2p_network->Startup();

    auto cube_admin = p2p_network->GetCubeAdmin();
    BOOST_CHECK(cube_admin);
    BOOST_CHECK(cube_admin->IsInited());

    cube_admin->SetJobName("test_cetina");
    cube_admin->GetJobName();
    // cube_admin->SetCubeDataEndpoint("127.0.0.1:8864");
    // cube_admin->GetCubeDataEndpoint();

    BOOST_CHECK(cube_admin->GetCubeFirewall());
    BOOST_CHECK(cube_admin->GetCubeCommand());
    BOOST_CHECK(cube_admin->GetCubeQuery());
    BOOST_CHECK(cube_admin->GetCubeAlarmCenter());
    BOOST_CHECK(cube_admin->GetNodeGraphPtr());

    NGNode ngnode1("id1", "addr1", 10, 20);
    cube_admin->AddNGNode(NGType::NGAllConnection, ngnode1);
    NGNode ngnode2("id2", "addr2", 11, 21);
    cube_admin->AddNGNode(NGType::NGAllConnection, ngnode2);
    cube_admin->AddNGNode(NGType::NGRouteTable, ngnode2);
    cube_admin->RemoveNGNode(NGType::NGAllConnection, "id2");
    cube_admin->ClearNGNodes(NGType::NGAllConnection);

    NGEdge ngedge1("id1", "src1", "dst1", 1.0, 1.0);
    cube_admin->AddNGEdge(NGType::NGAllConnection, ngedge1);
    NGEdge ngedge2("id2", "src2", "dst2", 2.0, 1.0);
    cube_admin->AddNGEdge(NGType::NGAllConnection, ngedge2);
    cube_admin->AddNGEdge(NGType::NGRouteTable, ngedge2);
    cube_admin->RemoveNGEdge(NGType::NGAllConnection, "id2");
    cube_admin->ClearNGEdges(NGType::NGAllConnection);

    std::cout << "run case end CubeAdminHttpTestsOnlyCoverage1" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsOnlyCoverage1");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsApiAdminModifyConfig) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsApiAdminModifyConfig");
    std::cout << "run case begin CubeAdminHttpTestsApiAdminModifyConfig" << std::endl;

    uint16_t first_port = first_port_ + 1900;
    Init(first_port, 1);

    // wait build p2p
    if (getenv("CUBENET_CHECK_NETREADY_USE_SLEEP")) {
        std::cout << "will sleep 15 seconds..." << std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(15));
    } else {
        // net_size/target_ready_nodes/atleast_neighbor
        CheckNetReady(net_size_, net_size_, net_size_ - 1, "", 0);
    }

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 55 + 0);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 155 + 0);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

    try {
        // test /api/admin   modifyconfig

        std::string neighbor_check_expire_time = "7000";
        std::string neighbor_check_interval = "75000";
        std::string max_connection_factor = "2";
        std::string max_server_connection_size = "3";
        std::string max_client_connection_size = "3";
        std::string repeated_value = "5";

        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.heartbeat_interval": "4000",
                    "cubenet.p2p.connection_options.heartbeat_lost_count": "3",
                    "cubenet.p2p.connection_options.check_srtt_interval": "1000",
                    "cubenet.p2p.connection_options.connection_check_interval": "3000",
                    "cubenet.p2p.routing_options.findnode_interval": "5000",
                    "cubenet.p2p.routing_options.pingnode_interval": "2000",
                    "cubenet.p2p.routing_options.max_in_degree_nodes": "10",
                    "cubenet.p2p.routing_options.max_out_degree_nodes": "10",
                    "cubenet.p2p.routing_options.neighbor_check_expire_time": "7000",
                    "cubenet.p2p.routing_options.neighbor_check_interval": "75000",
                    "cubenet.p2p.routing_options.repeated_value": "5",
                    "cubenet.p2p.connection_options.max_connection_factor": "2",
                    "cubenet.p2p.connection_options.max_server_connection_size": "3",
                    "cubenet.p2p.connection_options.max_client_connection_size": "3",
                    "cubenet.p2p.connection_options.srtt_policy": "1",
                    "cubenet.p2p.broadcast_options.strategy": "spt",
                    "cubenet.admin.permit_remote_query": "false",
                    "cubenet.admin.permit_remote_debug": "false"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        {
            std::string json_string = R"({
            "request": {
                "command": "GetCubenetConfigInfo",
                "args": {}
            }
        })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);

            auto permit_remote_query_after =
                r_root.get_child("response").get_child("info").get<bool>("permit_remote_query");
            auto permit_remote_debug_after =
                r_root.get_child("response").get_child("info").get<bool>("permit_remote_debug");

            BOOST_CHECK(permit_remote_query_after == false);
            BOOST_CHECK(permit_remote_debug_after == false);
        }

        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.admin.permit_remote_query": "true",
                    "cubenet.admin.permit_remote_debug": "true"

                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        {
            std::string json_string = R"({
            "request": {
                "command": "GetCubenetConfigInfo",
                "args": {}
            }
        })";
            std::string api_route = "/api/query";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            std::stringstream ss;
            ss << content;
            boost::property_tree::ptree r_root;
            bp::read_json<boost::property_tree::ptree>(ss, r_root);
            std::string status = r_root.get_child("response").get<std::string>("status");
            BOOST_CHECK(r->status_code == "200 OK");
            BOOST_CHECK(status == "ok");
            BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);

            auto permit_remote_query_after =
                r_root.get_child("response").get_child("info").get<bool>("permit_remote_query");
            auto permit_remote_debug_after =
                r_root.get_child("response").get_child("info").get<bool>("permit_remote_debug");
            auto neighbor_check_interval_after = r_root.get_child("response")
                                                     .get_child("info")
                                                     .get_child("routing_options")
                                                     .get<std::string>("neighbor_check_interval");
            auto neighbor_check_expire_time_after = r_root.get_child("response")
                                                        .get_child("info")
                                                        .get_child("routing_options")
                                                        .get<std::string>("neighbor_check_expire_time");
            auto repeated_value_after = r_root.get_child("response")
                                            .get_child("info")
                                            .get_child("routing_options")
                                            .get<std::string>("repeated_value");
            auto max_connection_factor_after = r_root.get_child("response")
                                                   .get_child("info")
                                                   .get_child("connection_options")
                                                   .get<std::string>("max_connection_factor");
            auto max_client_connection_size_after = r_root.get_child("response")
                                                        .get_child("info")
                                                        .get_child("connection_options")
                                                        .get<std::string>("max_client_connection_size");
            auto max_server_connection_size_after = r_root.get_child("response")
                                                        .get_child("info")
                                                        .get_child("connection_options")
                                                        .get<std::string>("max_server_connection_size");

            BOOST_CHECK(permit_remote_query_after == true);
            BOOST_CHECK(permit_remote_debug_after == true);
            BOOST_CHECK(neighbor_check_interval_after == neighbor_check_interval);
            BOOST_CHECK(neighbor_check_expire_time_after == neighbor_check_expire_time);
            BOOST_CHECK(max_connection_factor_after == max_connection_factor);
            BOOST_CHECK(max_client_connection_size_after == max_client_connection_size);
            BOOST_CHECK(max_server_connection_size_after == max_server_connection_size);
            BOOST_CHECK(repeated_value_after == repeated_value);
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.heartbeat_interval": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.heartbeat_lost_count": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.check_srtt_interval": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.connection_check_interval": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.routing_options.findnode_interval": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.routing_options.pingnode_interval": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.routing_options.max_in_degree_nodes": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.routing_options.max_out_degree_nodes": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.srtt_policy": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.broadcast_options.strategy": "bfs1"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.broadcast_options.strategy": "bfs2"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.broadcast_options.strategy": "bfs3"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.broadcast_options.strategy": "sptbfs"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.broadcast_options.strategy": "simple"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.broadcast_options.strategy": "invalidtype"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.admin.permit_remote_debug": "true1"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.routing_options.neighbor_check_expire_time": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.routing_options.neighbor_check_interval": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.max_connection_factor": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.max_server_connection_size": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.p2p.connection_options.max_client_connection_size": "4294967296"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

        // test /api/admin   modifyconfig
        {
            std::string json_string = R"({
                "request": {
                    "command": "ModifyConfig",
                    "args": {
                    "cubenet.admin.permit_remote_query": "false1"
                    }
                }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminModifyConfig catch exception:" << error.what() << std::endl;
    }

    std::cout << "run case end CubeAdminHttpTestsApiAdminModifyConfig" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsApiAdminModifyConfig");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsApiAdminAddBlackLists) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsApiAdminAddBlackLists");
    std::cout << "run case begin CubeAdminHttpTestsApiAdminAddBlackLists" << std::endl;

    uint16_t first_port = first_port_ + 2100;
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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 55);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 155);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

    std::string node1_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 1 + 55);
    std::string node1_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 1 + 155);
    // "0.0.0.0:30230"
    HttpClient client1(node1_admin_http_host);

    std::string node2_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 2 + 55);
    std::string node2_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 2 + 155);
    // "0.0.0.0:30230"
    HttpClient client2(node2_admin_http_host);

    std::string node3_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 3 + 55);
    std::string node3_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 3 + 155);
    // "0.0.0.0:30230"
    HttpClient client3(node3_admin_http_host);

    try {
        // test /api/admin   addblacklists
        {
            std::string json_string = R"({
                    "request": {
                        "command": "AddBlackLists",
                        "argsobj": {
                            "blacklists": [
                                "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
                            ]
                        }
                    }
            })";
            std::string api_route = "/api/admin";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node1_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client1.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node2_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client2.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node3_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client3.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackLists catch exception:" << error.what() << std::endl;
    }

    std::cout << "will sleep 5 seconds..." << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(5));

    {
        CubeInfo cube_info0;
        BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_.size(), 1);
        BOOST_CHECK_EQUAL(cube_info0.multi_cubeinfo_[0].neighbors_.size(), 0);

        CubeInfo cube_info1;
        BOOST_CHECK(nets_map_[1]->QueryNeighborsInfo(cube_info1));
        BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_.size(), 1);
        BOOST_CHECK_EQUAL(cube_info1.multi_cubeinfo_[0].neighbors_.size(), 2);
    }

    std::string runtime_config_path = CUBE_RUNTIME_FILEPATH;
    bfs::path cfg_path = runtime_config_path;
    if (!cfg_path.is_absolute()) {
        runtime_config_path = GetCurrentWorkingDir() + runtime_config_path;
    }
    if (std::remove(runtime_config_path.c_str()) != 0) {
        CUBE_LOG_ERROR("deleting file:%s failed", runtime_config_path.c_str());
    }

    std::cout << "run case end CubeAdminHttpTestsApiAdminAddBlackLists" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsApiAdminAddBlackLists");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsApiAdminAddBlackListsAndRemoveBlackLists) {
    std::cout << "run case begin CubeAdminHttpTestsApiAdminAddBlackListsAndRemoveBlackLists" << std::endl;
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsApiAdminAddBlackListsAndRemoveBlackLists");
    uint16_t first_port = first_port_ + 2300;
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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 55);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 155);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

    std::string node1_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 1 + 55);
    std::string node1_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 1 + 155);
    // "0.0.0.0:30230"
    HttpClient client1(node1_admin_http_host);

    std::string node2_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 2 + 55);
    std::string node2_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 2 + 155);
    // "0.0.0.0:30230"
    HttpClient client2(node2_admin_http_host);

    std::string node3_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 3 + 55);
    std::string node3_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 3 + 155);
    // "0.0.0.0:30230"
    HttpClient client3(node3_admin_http_host);

    try {
        // test /api/admin   addblacklists
        {
            std::string json_string = R"({
                    "request": {
                        "command": "AddBlackLists",
                        "argsobj": {
                            "blacklists": [
                                "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
                            ]
                        }
                    }
            })";
            std::string api_route = "/api/admin";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node1_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client1.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node2_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client2.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node3_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client3.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackListsAndRemoveBlackLists catch exception:" << error.what()
                  << std::endl;
    }

    // remove blacklists
    try {
        // test /api/admin   addblacklists
        {
            std::string json_string = R"({
                    "request": {
                        "command": "RemoveBlackLists",
                        "argsobj": {
                            "blacklists": [
                                "6163636f756e746163636f756e746163636f756e746163636f756e7430303030"
                            ]
                        }
                    }
            })";
            std::string api_route = "/api/admin";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node1_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client1.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node2_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client2.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");

            std::cout << "POST request to http://" << node3_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            r = client3.request("POST", api_route, json_string);
            content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackListsAndRemoveBlackLists catch exception:" << error.what()
                  << std::endl;
    }

    std::string runtime_config_path = CUBE_RUNTIME_FILEPATH;
    bfs::path cfg_path = runtime_config_path;
    if (!cfg_path.is_absolute()) {
        runtime_config_path = GetCurrentWorkingDir() + runtime_config_path;
    }
    if (std::remove(runtime_config_path.c_str()) != 0) {
        CUBE_LOG_ERROR("deleting file:%s failed", runtime_config_path.c_str());
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsApiAdminResetConnections) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsApiAdminResetConnections");
    std::cout << "run case begin CubeAdminHttpTestsApiAdminResetConnections" << std::endl;

    uint16_t first_port = first_port_ + 2500;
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

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 55);
    std::string node0_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 155);
    // "0.0.0.0:30230"
    HttpClient client(node0_admin_http_host);

    std::string node1_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 1 + 55);
    std::string node1_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 1 + 155);
    // "0.0.0.0:30230"
    HttpClient client1(node1_admin_http_host);

    std::string node2_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 2 + 55);
    std::string node2_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 2 + 155);
    // "0.0.0.0:30230"
    HttpClient client2(node2_admin_http_host);

    std::string node3_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 3 + 55);
    std::string node3_admin_https_host = std::string("0.0.0.0:") + std::to_string(first_port + 3 + 155);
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

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminResetConnections catch exception:" << error.what() << std::endl;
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

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminResetConnections catch exception:" << error.what() << std::endl;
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

    std::cout << "run case end CubeAdminHttpTestsApiAdminResetConnections" << std::endl;

    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsApiAdminResetConnections");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsApiAdminRemoveDijkstraTableNid) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsApiAdminRemoveDijkstraTableNid");
    std::cout << "run case begin CubeAdminHttpTestsApiAdminRemoveDijkstraTableNid" << std::endl;
    uint16_t first_port = first_port_ + 2700;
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

    CubeInfo cube_info0;
    BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));
    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 55);
    HttpClient client(node0_admin_http_host);
    auto p2p_net = nets_map_[0];
    auto root_rt = p2p_net->GetNeighborTableManager()->GetNeighborTable(KadKeyPrefixToString(DefaultKadKeyPrefix));
    auto rs = root_rt->GetRoutingStrategy();
    auto djk_tmp = rs->CopyDijkstraTable();
    CUBE_LOG_DEBUG("before remove current dijkstra table size: %u", djk_tmp.size());
    BOOST_CHECK(djk_tmp.size() == 4);
    try {
        {
            std::string json_string = R"({
                    "request": {
                        "command": "RemoveDijkstraTableNid",
                        "argsobj": {
                            "node": ["6163636f756e746163636f756e746163636f756e746163636f756e7430303031"],
                            "xnetwork_id": 0
                        }
                    }
            })";
            std::string api_route = "/api/admin";
            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }
    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackLists catch exception:" << error.what() << std::endl;
    }
    auto djk_tmp2 = rs->CopyDijkstraTable();
    CUBE_LOG_DEBUG("before remove current dijkstra table size: %u", djk_tmp2.size());
    BOOST_CHECK(djk_tmp2.size() == 3);
    std::this_thread::sleep_for(std::chrono::seconds(10));
    auto djk_tmp3 = rs->CopyDijkstraTable();
    CUBE_LOG_DEBUG("before remove current dijkstra table size: %u", djk_tmp3.size());
    BOOST_CHECK(djk_tmp3.size() == 4);
    std::cout << "run case end CubeAdminHttpTestsApiAdminRemoveDijkstraTableNid" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsApiAdminRemoveDijkstraTableNid");
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsSendRemoteNodeNetworkInfo) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsSendRemoteNodeNetworkInfo");
    std::cout << "run case begin CubeAdminHttpTestsSendRemoteNodeNetworkInfo" << std::endl;

    uint16_t first_port = first_port_ + 2900;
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

    CubeInfo cube_info0;
    BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 55);
    HttpClient client(node0_admin_http_host);

    try {
        {
            std::string json_string =
                R"({"request": {"command": "SendRemoteNodeNetworkInfo", "args": {"xnetwork_id":0, "remote_nid":"6163636f756e746163636f756e746163636f756e746163636f756e7430303031"}}})";
            std::string api_route = "/api/command";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackLists catch exception:" << error.what() << std::endl;
    }

    std::this_thread::sleep_for(std::chrono::seconds(3));

    {
        std::string json_string =
            R"({"request": {"command": "asyncquery", "args": {"command": "QueryRemoteNodeNetworkInfo", "remote_nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303031"}}})";
        std::string api_route = "/api/command";
        std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
        std::cout << "request:" << json_string << std::endl;
        auto r = client.request("POST", api_route, json_string);
        std::string content = r->content.string();
        std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
        std::stringstream ss;
        ss << content;
        boost::property_tree::ptree r_root;
        bp::read_json<boost::property_tree::ptree>(ss, r_root);
        std::string status = r_root.get_child("response").get<std::string>("status");
        BOOST_CHECK(r->status_code == "200 OK");
        BOOST_CHECK(status == "ok");
        CUBE_LOG_DEBUG("QueryRemoteNodeNetworkInfo content: %s", content.c_str());
        BOOST_CHECK(r_root.get_child("response").get_child("info").size() == 1);
    }

    try {
        {
            std::string json_string =
                R"({"request": {"command": "SendRemoteNodeNetworkInfo", "args": {"xnetwork_id":0, "remote_nid":""}}})";

            std::string api_route = "/api/command";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackLists catch exception:" << error.what() << std::endl;
    }

    std::this_thread::sleep_for(std::chrono::seconds(3));

    {
        std::string json_string =
            R"({"request": {"command": "asyncquery", "args": {"command": "QueryRemoteNodeNetworkInfo", "remote_nid": ""}}})";
        std::string api_route = "/api/command";
        std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
        std::cout << "request:" << json_string << std::endl;
        auto r = client.request("POST", api_route, json_string);
        std::string content = r->content.string();
        std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
        std::stringstream ss;
        ss << content;
        boost::property_tree::ptree r_root;
        bp::read_json<boost::property_tree::ptree>(ss, r_root);
        std::string status = r_root.get_child("response").get<std::string>("status");
        BOOST_CHECK(r->status_code == "200 OK");
        BOOST_CHECK(status == "ok");
        CUBE_LOG_DEBUG("QueryRemoteNodeNetworkInfo content: %s", content.c_str());
        BOOST_CHECK(r_root.get_child("response").get_child("info").size() == 3);
    }
}

BOOST_AUTO_TEST_CASE(CubeAdminHttpTestsSendRemoteNodeSptInfo) {
    CUBE_LOG_DEBUG("run case begin CubeAdminHttpTestsSendRemoteNodeSptInfo");
    std::cout << "run case begin CubeAdminHttpTestsSendRemoteNodeSptInfo" << std::endl;

    uint16_t first_port = first_port_ + 3100;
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

    CubeInfo cube_info0;
    BOOST_CHECK(nets_map_[0]->QueryNeighborsInfo(cube_info0));

    std::string node0_admin_http_host = std::string("0.0.0.0:") + std::to_string(first_port + 0 + 55);
    HttpClient client(node0_admin_http_host);

    try {
        {
            std::string json_string =
                R"({"request": {"command": "SendRemoteNodeSptInfo", "args": {"xnetwork_id":0, "path_type": 0, "remote_nid":"6163636f756e746163636f756e746163636f756e746163636f756e7430303031"}}})";
            std::string api_route = "/api/command";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackLists catch exception:" << error.what() << std::endl;
    }

    std::this_thread::sleep_for(std::chrono::seconds(5));

    {
        std::string json_string =
            R"({"request": {"command": "asyncquery", "args": {"command": "queryremotenodesptinfo", "path_type": 0, "remote_nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303031"}}})";
        std::string api_route = "/api/command";
        std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
        std::cout << "request:" << json_string << std::endl;
        auto r = client.request("POST", api_route, json_string);
        std::string content = r->content.string();
        std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
        std::stringstream ss;
        ss << content;
        boost::property_tree::ptree r_root;
        bp::read_json<boost::property_tree::ptree>(ss, r_root);
        CUBE_LOG_DEBUG("QueryRemoteNodeNetworkInfo content: %s", content.c_str());
        std::string status = r_root.get_child("response").get<std::string>("status");
        BOOST_CHECK(r->status_code == "200 OK");
        BOOST_CHECK(status == "ok");
        BOOST_CHECK(r_root.get_child("response").get_child("info").size() == 1);
    }

    try {
        {
            std::string json_string =
                R"({"request": {"command": "SendRemoteNodeSptInfo", "args": {"xnetwork_id":0, "path_type": 0, "remote_nid":""}}})";

            std::string api_route = "/api/command";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackLists catch exception:" << error.what() << std::endl;
    }

    std::this_thread::sleep_for(std::chrono::seconds(3));

    {
        std::string json_string =
            R"({"request": {"command": "asyncquery", "args": {"command": "queryremotenodesptinfo", "path_type": 0, "remote_nid": ""}}})";
        std::string api_route = "/api/command";
        std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
        std::cout << "request:" << json_string << std::endl;
        auto r = client.request("POST", api_route, json_string);
        std::string content = r->content.string();
        std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
        std::stringstream ss;
        ss << content;
        boost::property_tree::ptree r_root;
        bp::read_json<boost::property_tree::ptree>(ss, r_root);
        std::string status = r_root.get_child("response").get<std::string>("status");
        BOOST_CHECK(r->status_code == "200 OK");
        BOOST_CHECK(status == "ok");
        CUBE_LOG_DEBUG("QueryRemoteNodeSptInfo content: %s", content.c_str());
        BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
    }

    try {
        {
            std::string json_string =
                R"({"request": {"command": "SendRemoteNodeSptInfo", "args": {"xnetwork_id":0, "path_type": 1, "remote_nid":"6163636f756e746163636f756e746163636f756e746163636f756e7430303031"}}})";
            std::string api_route = "/api/command";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackLists catch exception:" << error.what() << std::endl;
    }

    std::this_thread::sleep_for(std::chrono::seconds(3));

    {
        std::string json_string =
            R"({"request": {"command": "asyncquery", "args": {"command": "queryremotenodesptinfo", "path_type": 1, "remote_nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303031"}}})";
        std::string api_route = "/api/command";
        std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
        std::cout << "request:" << json_string << std::endl;
        auto r = client.request("POST", api_route, json_string);
        std::string content = r->content.string();
        std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
        std::stringstream ss;
        ss << content;
        boost::property_tree::ptree r_root;
        bp::read_json<boost::property_tree::ptree>(ss, r_root);
        std::string status = r_root.get_child("response").get<std::string>("status");
        BOOST_CHECK(r->status_code == "200 OK");
        BOOST_CHECK(status == "ok");
        CUBE_LOG_DEBUG("QueryRemoteNodeNetworkInfo content: %s", content.c_str());
        BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
    }

    try {
        {
            std::string json_string =
                R"({"request": {"command": "SendRemoteNodeSptInfo", "args": {"xnetwork_id":0, "path_type": 1, "remote_nid":""}}})";

            std::string api_route = "/api/command";

            std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
            std::cout << "request:" << json_string << std::endl;
            auto r = client.request("POST", api_route, json_string);
            std::string content = r->content.string();
            std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
            BOOST_CHECK(r->status_code == "200 OK");
        }

    } catch (std::exception& error) {
        std::cout << "run CubeAdminHttpTestsApiAdminAddBlackLists catch exception:" << error.what() << std::endl;
    }

    std::this_thread::sleep_for(std::chrono::seconds(3));

    {
        std::string json_string =
            R"({"request": {"command": "asyncquery", "args": {"command": "queryremotenodesptinfo", "path_type": 1, "remote_nid": ""}}})";
        std::string api_route = "/api/command";
        std::cout << "POST request to http://" << node0_admin_http_host << api_route << std::endl;
        std::cout << "request:" << json_string << std::endl;
        auto r = client.request("POST", api_route, json_string);
        std::string content = r->content.string();
        std::cout << "Response status_code:" << r->status_code << " content: " << content << std::endl << std::endl;
        std::stringstream ss;
        ss << content;
        boost::property_tree::ptree r_root;
        bp::read_json<boost::property_tree::ptree>(ss, r_root);
        std::string status = r_root.get_child("response").get<std::string>("status");
        BOOST_CHECK(r->status_code == "200 OK");
        BOOST_CHECK(status == "ok");
        CUBE_LOG_DEBUG("QueryRemoteNodeSptInfo content: %s", content.c_str());
        BOOST_CHECK(r_root.get_child("response").get_child("info").size() > 0);
    }

    std::cout << "run case end CubeAdminHttpTestsSendRemoteNodeSptInfo" << std::endl;
    CUBE_LOG_DEBUG("run case end CubeAdminHttpTestsSendRemoteNodeSptInfo");
}

BOOST_AUTO_TEST_SUITE_END()
