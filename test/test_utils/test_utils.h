// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>

#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

using namespace cubenet;

const std::string log_config = "../conf/log.conf";

const std::string node_config_template = R"(
{
    "cubenet": {
        "p2p": {
            "host": [
                {
                    "protocol": "ssl",
                    "ip": "0.0.0.0",
                    "port": "18230",
                    "public_address": [
                        {
                          "ip": "test.localhost"
                        },
                        {
                          "ip": "test.localhost.invalid1"
                        },
                        {
                          "ip": "test.localhost.invalid2"
                        }
                    ]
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
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": "18233",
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
            "verify_node_cert": "false",
            "loadcache_nodes": "false",
            "enable_compress": "false",
            "connect_timeout": 30000,
            "compress_type": "snappy",
            "compress_size_limit": "200",
            "max_message_size": "16777216",
            "acceptor_thread_cnt": 1,
            "handler_thread_cnt": "8",
            "worker_thread_cnt": "4",
            "inner_worker_thread_cnt": 4,
            "memory_options": {
                "max_mem_limit": 0,
                "min_one_channel_mem_limit":  0,
                "min_one_channel_mem_limit_step_percentage":  90,
                "read_mem_limit_percentage": 10
            },
            "routing_options": {
                "mesh": "partial",
                "bootstrap_interval": "2000",
                "findnode_interval": "3000",
                "find_node_policy": 1,
                "findnode_limit_size": 30,
                "pingnode_interval": "2000",
                "pingnode_begin_wait": "10",
                "pingnode_wait_max_cnt": "15",
                "routing_exchange_interval": "2000",
                "routing_calculate_interval": "2000",
                "max_in_degree_nodes": "10",
                "max_out_degree_nodes": "8",
                "find_nodes_step_size": "64",
                "update_endpoint_node_size": 16,
                "boot_max_nodes": "8",
                "max_hop_num": 50
            },
            "broadcast_options": {
                "strategy": "spt",
                "simple": {
                    "next_relay_num": 8,
                    "bloom_filter_element_num": 100,
                    "bloom_filter_false_positive_rate": 0.01
                },
                "spt": {},
                "multicast": {
                  "relay_repeat_count": 1
                }
            },
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303030",
            "connection_options": {
                "heartbeat_interval": 3000,
                "heartbeat_lost_count": 3,
                "connection_check_interval": 1000,
                "max_connect_retry_count": 300,
                "check_srtt_interval": 3000,
                "srtt_policy": 0,
                "max_priority": 3,
                "prefer_keep_connect_seeds": false,
                "max_find_node_ip_cnt": 3,
                "ignore_seeds": 0,
                "blacklists": [
                ],
                "network_access_verify": false,
                "zombiesession_options": {
                    "zombie_action": 0,
                    "max_session_idle_time": 300000,
                    "all_stat_session_check_interval": 360000
                },
                "version" : {
                    "app_version": "2.6.19",
                    "spec_version": 0
                }
            },
            "extra": {
                "pubkey_nid_verify": false
            }
        },
        "lightnet": {
          "host": [
            {
              "protocol": "http",
              "ip": "0.0.0.0",
              "port": 48080,
              "npflag": 2
            },
            {
              "protocol": "ws",
              "ip": "0.0.0.0",
              "port": 48081,
              "npflag": 2
            }
          ],
          "acceptor_thread_cnt": 1,
          "handler_thread_cnt": 2,
          "worker_thread_cnt": 2,
          "idle_timeout": 360000,
          "max_session_count": 0,
          "client_max_size": 16777216,
          "max_buffer_capacity": 16384,
          "keepalive_timeout": 75000,
          "send_timeout": 60000,
          "request_timeout": 60000
        },
        "admin": {
            "permit_remote_debug": true,
            "permit_remote_query": true,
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
            ],
            "cube_data_server": {
                "status": "false",
                "ip":"127.0.0.1",
                "port":"8864"
            }
        },
        "metrics": {
            "cetina_enable": "false",
            "cetina_job_name": "cubenet_test",
            "cetina_remote_host": ""
        }
    }
}
)";

const std::string cache_nodes_template = R"(
{
    "givenodes": [
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303030",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": "19530"
                }
            ]
        },
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303030",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": "19530"
                }
            ]
        },
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303031",
            "endpoints": [
                {
                    "protocol": "noise_tcp",
                    "ip": "127.0.0.1",
                    "port": "19531"
                }
            ]
        },
        {
            "nid": "00116163636f756e746163636f756e746163636f756e746163636f756e7430303032",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": "19532"
                }
            ]
        },
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": "19533"
                }
            ],
            "pubkey": "6163636f756e746163636f756e746163636f756e746163636f756e7430303031"
        }
    ],
    "findnodes": [
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303031",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": "19531"
                }
            ]
        },
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303032",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": "19532"
                }
            ]
        },
        {
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303033",
            "endpoints": [
                {
                    "protocol": "ssl",
                    "ip": "127.0.0.1",
                    "port": "19533"
                }
            ]
        }
    ]
}
)";

// 28bytes prefix + 4 cubenet::bytes index
const std::string NID_PREFIX = "accountaccountaccountaccount";
const std::string LOCAL_IP = "127.0.0.1";
const uint16_t FIRST_PORT = 2000;
const uint16_t FIRST_PORT_P2P_NET = 2500;
const uint16_t FIRST_PORT_P2P_NET_IMPL = 7000;
const uint16_t FIRST_PORT_CUBE_TABLE = 9100;
const uint16_t FIRST_PORT_ADMIN_HTTP = 12100;
const uint16_t FIRST_PORT_ADMIN_HTTPS = 18000;
const uint64_t DEFAULT_NETWORK_ID = 0;

static std::string CreateHexNid(uint32_t index, const std::string& nid_prefix = NID_PREFIX) {
    auto index_str = std::to_string(index);
    if (index_str.size() < 4) {
        auto zero_size = 4 - index_str.size();
        index_str = std::string(zero_size, '0') + index_str;
    }
    std::string nid = nid_prefix + index_str;
    nid = cubenet::HexEncode(nid);
    return nid;
}

static std::string CreateNid(uint32_t index, const std::string& nid_prefix = NID_PREFIX) {
    auto index_str = std::to_string(index);
    if (index_str.size() < 4) {
        auto zero_size = 4 - index_str.size();
        index_str = std::string(zero_size, '0') + index_str;
    }
    std::string nid = nid_prefix + index_str;
    return nid;
}

struct UtParams {
    uint32_t index;
    uint16_t first_port = FIRST_PORT;
    std::string nid_prefix = NID_PREFIX;
    std::string seed_ip = LOCAL_IP;
    uint32_t http_status = 0;
    std::string protocol = "ssl";
    std::string broadcast_strategy = "spt";
    uint32_t max_in_degree_nodes = 10;
    uint32_t max_out_degree_nodes = 8;
    bool verify_node_cert = false;
    bool cube_data_server = false;
    uint32_t spec_version = 0;
    uint32_t find_node_policy = 1;
    uint32_t findnode_limit_size = 5;
    uint32_t seed_size = 4;
    bool prefer_keep_connect_seeds = false;
    uint32_t multilayer_multicast_invalid_seeds = 0;
    uint32_t multilayer_multicast_relay_repeat_count = 1;
    bool memory_limit = false;
    bool network_access_verify = false;
    bool blacklists = false;
    bool enable_compress = false;
    std::string compress_type = "snappy";
    uint64_t max_message_size = 0;  // 0 means use default
    bool pubkey_nid_verify = false;
    uint32_t zombie_session_max_session_idle_time = 0;
    uint32_t zombie_session_all_stat_session_check_interval = 0;

    // hexnid from params, not auto-generate from index and nid_prefix. index0, index1, index2 -> vec[0], vec[1], vec[2]
    std::vector<std::string> given_hexnid_vec;
};

static std::string UpdateConfig(UtParams utparams) {
    std::string new_node_config;
    try {
        bp::ptree config_root;
        std::stringstream ss1(node_config_template);
        bp::read_json<boost::property_tree::ptree>(ss1, config_root);

        auto op_cube_config_root = config_root.get_child_optional("cubenet");
        if (!op_cube_config_root) {
            std::cout << "update config failed for index:" << utparams.index << std::endl;
            return new_node_config;
        }
        // attention: auto& is important, or will not change even modify
        auto& cube_config_root = op_cube_config_root.get();
        auto& p2p_root = cube_config_root.get_child("p2p");
        p2p_root.erase("nid");
        if ((utparams.given_hexnid_vec.size() > utparams.index) && !utparams.given_hexnid_vec[utparams.index].empty()) {
            // use hexnid from given
            auto nid = utparams.given_hexnid_vec[utparams.index];
            p2p_root.add("nid", nid);
        } else {
            auto nid = CreateHexNid(utparams.index, utparams.nid_prefix);
            p2p_root.add("nid", nid);
        }

        auto& host_root = p2p_root.get_child("host");
        for (auto& item : host_root) {
            /*
            {
              "protocol": "ssl",
              "ip": "0.0.0.0",
              "port": 18230
            }
            */
            item.second.erase("port");
            item.second.add("port", utparams.first_port + utparams.index);
            std::cout << "test use port:" << utparams.first_port + utparams.index << std::endl;
            item.second.erase("protocol");
            item.second.add("protocol", utparams.protocol);
            break;
        }

        uint32_t connect_timeout = 60000;
        char* p = getenv("CUBENET_CONF_CONNECT_TIMEOUT");
        if (p != nullptr) {
            connect_timeout = atoi(p);
            p2p_root.erase("connect_timeout");
            p2p_root.add("connect_timeout", connect_timeout);
            std::cout << "change conf: set connect_timeout to " << connect_timeout << std::endl;
        }

        auto& seeds_root = p2p_root.get_child("seeds");
        seeds_root.clear();
        if ((utparams.multilayer_multicast_invalid_seeds > 0)
            && (utparams.multilayer_multicast_invalid_seeds >= utparams.seed_size)) {
            // invalid case, invalid seeds < seed_size
            std::cerr << "update config failed for index:" << utparams.index
                      << " multilayer_multicast_invalid_seeds > seed_size " << std::endl;
            return new_node_config;
        }

        for (uint32_t i = 0; i < utparams.seed_size; ++i) {
            if (utparams.multilayer_multicast_invalid_seeds > 0) {
                auto seed_port = utparams.first_port + i;
                auto seed_nid = CreateHexNid(i, utparams.nid_prefix);

                if (i < utparams.multilayer_multicast_invalid_seeds) {
                    bp::ptree pitem;
                    pitem.put("protocol", utparams.protocol);
                    pitem.put("ip", utparams.seed_ip);
                    pitem.put("port", 1111 + i);  // invalid port , can not connect
                    pitem.put("nid", seed_nid);
                    seeds_root.push_back(std::make_pair("", pitem));
                } else {
                    bp::ptree pitem;
                    pitem.put("protocol", utparams.protocol);
                    pitem.put("ip", utparams.seed_ip);
                    pitem.put("port", seed_port);
                    pitem.put("nid", seed_nid);
                    seeds_root.push_back(std::make_pair("", pitem));
                }

            } else {
                auto seed_port = utparams.first_port + i;
                auto seed_nid = CreateHexNid(i, utparams.nid_prefix);
                if (utparams.given_hexnid_vec.size() >= utparams.seed_size) {
                    // use seed from given
                    seed_nid = utparams.given_hexnid_vec[i];
                }

                bp::ptree pitem;
                pitem.put("protocol", utparams.protocol);
                pitem.put("ip", utparams.seed_ip);
                pitem.put("port", seed_port);
                pitem.put("nid", seed_nid);

                seeds_root.push_back(std::make_pair("", pitem));
            }
        }

        auto& broadcast_options_root = p2p_root.get_child("broadcast_options");
        broadcast_options_root.erase("strategy");
        broadcast_options_root.put("strategy", utparams.broadcast_strategy);
        auto& multicast_root = broadcast_options_root.get_child("multicast");
        multicast_root.erase("relay_repeat_count");
        multicast_root.put("relay_repeat_count", utparams.multilayer_multicast_relay_repeat_count);

        if (utparams.memory_limit) {
            auto& memory_options_root = p2p_root.get_child("memory_options");
            memory_options_root.erase("max_mem_limit");
            memory_options_root.put("max_mem_limit", 10485760);  // 10MB
            memory_options_root.erase("min_one_channel_mem_limit");
            memory_options_root.put("min_one_channel_mem_limit", 1048576);  // 1MB
        }

        auto& connection_options_options_root = p2p_root.get_child("connection_options");
        connection_options_options_root.erase("prefer_keep_connect_seeds");
        connection_options_options_root.put("prefer_keep_connect_seeds", utparams.prefer_keep_connect_seeds);
        connection_options_options_root.erase("metric_network_interval");
        connection_options_options_root.put("metric_network_interval", 0);  // disable network metric in UT mode
        connection_options_options_root.erase("network_access_verify");
        connection_options_options_root.put("network_access_verify",
                                            utparams.network_access_verify);  // disable network metric in UT mode

        if (utparams.blacklists) {
            connection_options_options_root.erase("blacklists");
            bp::ptree array;
            auto seed_nid0 = CreateHexNid(0, utparams.nid_prefix);
            array.push_back(bp::ptree::value_type("", seed_nid0)); // First element
            connection_options_options_root.put_child("blacklists", array);
        }

        if (utparams.zombie_session_max_session_idle_time > 0
            && utparams.zombie_session_all_stat_session_check_interval > 0) {
            auto& zombiesession_options_root = connection_options_options_root.get_child("zombiesession_options");
            zombiesession_options_root.erase("zombie_action");
            zombiesession_options_root.put("zombie_action", 2);  // stat and clean
            zombiesession_options_root.erase("max_session_idle_time");
            zombiesession_options_root.put("max_session_idle_time", utparams.zombie_session_max_session_idle_time);
            zombiesession_options_root.erase("all_stat_session_check_interval");
            zombiesession_options_root.put("all_stat_session_check_interval",
                                           utparams.zombie_session_all_stat_session_check_interval);
        }

        auto& routing_options_root = p2p_root.get_child("routing_options");
        routing_options_root.erase("max_in_degree_nodes");
        routing_options_root.erase("max_out_degree_nodes");
        routing_options_root.put("max_in_degree_nodes", utparams.max_in_degree_nodes);
        routing_options_root.put("max_out_degree_nodes", utparams.max_out_degree_nodes);
        routing_options_root.erase("find_node_policy");
        routing_options_root.put("find_node_policy", utparams.find_node_policy);
        routing_options_root.erase("findnode_limit_size");
        routing_options_root.put("findnode_limit_size", utparams.findnode_limit_size);

        auto& extra_options_root = p2p_root.get_child("extra");
        extra_options_root.erase("pubkey_nid_verify");
        if (utparams.pubkey_nid_verify) {
            extra_options_root.put("pubkey_nid_verify", true);
        } else {
            extra_options_root.put("pubkey_nid_verify", false);
        }

        p2p_root.erase("verify_node_cert");
        if (utparams.verify_node_cert) {
            p2p_root.add("verify_node_cert", true);
        } else {
            p2p_root.add("verify_node_cert", false);
        }

        p2p_root.erase("enable_compress");
        p2p_root.add("enable_compress", utparams.enable_compress);
        p2p_root.erase("compress_type");
        p2p_root.add("compress_type", utparams.compress_type);
        if (utparams.max_message_size > 0) {
            p2p_root.erase("max_message_size");
            p2p_root.add("max_message_size", utparams.max_message_size);
            std::cout << "test use max_message_size:" << utparams.max_message_size << std::endl;
        }

        auto& connection_options_root = p2p_root.get_child("connection_options");
        auto& version_root = connection_options_root.get_child("version");
        version_root.erase("spec_version");
        version_root.put("spec_version", utparams.spec_version);
        if (utparams.enable_compress) {
            version_root.erase("app_version");
            version_root.put("app_version", "2.6.0");
        }

        uint32_t heartbeat_interval = 3000;
        p = getenv("CUBENET_CONF_HEARTBEAT_INTERVAL");
        if (p != nullptr) {
            heartbeat_interval = atoi(p);
            connection_options_root.erase("heartbeat_interval");
            connection_options_root.add("heartbeat_interval", heartbeat_interval);
            std::cout << "change conf: set heartbeat_interval to " << heartbeat_interval << std::endl;
        }

        uint32_t heartbeat_lost_count = 100;
        p = getenv("CUBENET_CONF_HEARTBEAT_LOST_COUNT");
        if (p != nullptr) {
            heartbeat_lost_count = atoi(p);
            connection_options_root.erase("heartbeat_lost_count");
            connection_options_root.add("heartbeat_lost_count", heartbeat_lost_count);
            std::cout << "change conf: set heartbeat_lost_count to " << heartbeat_lost_count << std::endl;
        }

        // update admin.http module
        auto op_admin_root = cube_config_root.get_child_optional("admin");
        if (op_admin_root) {
            auto permit_remote_debug_root = op_admin_root.get().get_child_optional("permit_remote_debug");
            if (permit_remote_debug_root) {
                op_admin_root.get().erase("permit_remote_debug");
                op_admin_root.get().add("permit_remote_debug", true);
            }

            auto permit_remote_query_root = op_admin_root.get().get_child_optional("permit_remote_query");
            if (permit_remote_query_root) {
                op_admin_root.get().erase("permit_remote_query");
                op_admin_root.get().add("permit_remote_query", true);
            }

            auto op_http_root = op_admin_root.get().get_child_optional("http_server");
            if (op_http_root) {
                auto& http_root = op_http_root.get();

                if ((utparams.http_status != 0) && (utparams.index <= utparams.http_status)) {
                    for (auto& item : http_root) {
                        auto& http_server_info = item.second;
                        http_server_info.erase("status");
                        http_server_info.add("status", true);
                        http_server_info.erase("server_port");
                        if (http_server_info.count("server_key")) {
                            http_server_info.add("server_port", utparams.first_port + utparams.index + 155);
                            std::cout << "test use port:" << utparams.first_port + utparams.index + 155 << std::endl;
                        } else {
                            http_server_info.add("server_port", utparams.first_port + utparams.index + 55);
                            std::cout << "test use port:" << utparams.first_port + utparams.index + 55 << std::endl;
                        }
                    }
                }
            }

            auto op_cube_data_server_root = op_admin_root.get().get_child_optional("cube_data_server");
            if (op_cube_data_server_root) {
                auto& cube_data_server_root = op_cube_data_server_root.get();
                cube_data_server_root.erase("status");
                if (utparams.cube_data_server) {
                    cube_data_server_root.add("status", true);
                } else {
                    cube_data_server_root.add("status", false);
                }
            }
        }

        // write to json file
        std::stringstream ss;
        bp::write_json<bp::ptree>(ss, config_root);
        new_node_config = ss.str();
        std::cout << "update config ok for index:" << utparams.index << std::endl;
        CUBE_LOG_INFO("update config ok for index:%u config:%s", utparams.index, new_node_config.c_str());
    } catch (std::exception& e) {
        std::cerr << "update config failed for index:" << utparams.index << " catch exception:" << e.what()
                  << std::endl;
    }

    return new_node_config;
}

struct MessageStat {
  public:
    MessageStat() {}

    MessageStat(const std::string& hex_sub_str, uint32_t target_size)
            : hex_sub_str_(hex_sub_str), target_size_(target_size) {}

    std::string hex_sub_str_;
    uint32_t target_size_{0};
    uint32_t real_recv_size_{0};
};
