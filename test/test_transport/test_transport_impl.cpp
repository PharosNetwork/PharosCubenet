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

#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/transport/transport_impl.h"
#include "include/cubenet/utils/config_parser.h"
#include "test/test_utils/test_utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace cubenet;

class TestTransportImplFixture {
  public:
    TestTransportImplFixture() {}

  public:
};

BOOST_FIXTURE_TEST_SUITE(TransportImplTests, TestTransportImplFixture)

BOOST_AUTO_TEST_CASE(TransportImplTestsInitialize) {
    CUBE_LOG_DEBUG("run case begin TransportImplTestsInitialize");

    std::cout << "run case begin TransportImplTestsInitialize" << std::endl;
    auto global_host = std::make_shared<GlobalHost>();
    auto message_handler = std::make_shared<MessageHandlerManager>();
    auto cube_admin = std::make_shared<CubeAdminImpl>();

    const std::string node_config = R"(
    {
        "cubenet": {
            "p2p": {
                "host": [
                    {
                        "protocol": "ssl",
                        "ip": "0.0.0.0",
                        "port": "2000"
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "02:42:64:53:fd:ed",
                        "port": "2001"
                    },
                    {
                        "protocol": "kcp",
                        "ip": "127.0.0.1",
                        "port": "2002"
                    },
                    {
                        "protocol": "invalid_protocol",
                        "ip": "127.0.0.1",
                        "port": "2003"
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
                "enable_cert_filter": "true",
                "cert_filter_type": "subject_regex",
                "cert_cn_regex": "test.*",
                "cert_ou_regex": "test.*",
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

    std::istringstream ss(node_config);
    bp::ptree config_root;
    bp::read_json<boost::property_tree::ptree>(ss, config_root);

    ConfigParserGivenFields given_fields;
    CubenetOptions cubenet_options;
    BOOST_CHECK(ConfigParser::ParseCubeNetP2pOptions(config_root, cubenet_options, given_fields));

    auto transport_impl11 = std::make_shared<TransportImpl>(message_handler, global_host, cube_admin);
    BOOST_CHECK(transport_impl11->Initialize(cubenet_options));

    std::cout << "run case end TransportImplTestsInitialize" << std::endl;

    CUBE_LOG_DEBUG("run case end TransportImplTestsInitialize");
}

BOOST_AUTO_TEST_SUITE_END()