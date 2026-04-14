// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <string>

#include "include/cubenet/utils/utils.h"

#include "example/log/cubenet_log.h"
#include "example/log/logging.h"
#include "include/cubenet/application/application.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/utils/cube_setproctitle.h"
#include "include/cubenet/utils/utils.h"
#include "generated/version.h"

namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

using namespace cubenet;

const std::string log_config = "../conf/log.conf";

const std::string node_config_template = R"(
{
    "cubenet": {
        "logging": {
            "log_conf": "../conf/log_client.conf"
        },
        "p2p": {
            "host": [
                {
                    "protocol": "ssl",
                    "ip": "0.0.0.0",
                    "port": "18230"
                }
            ],
            "heartbeat_interval": "3000",
            "connection_check_interval": "5000",
            "key_passwd": "123abc",
            "secret": {
                "ca_cert_file": "..\/certs\/tt\/ca.crt",
                "cert_file": "..\/certs\/tt\/ca.crt",
                "key_file": "..\/certs\/tt\/ca.key"
            },
            "private_key_file": "..\/certs\/tt\/ca.key",
            "noise_cipher_suite": {
                "dh": "X25519",
                "hash": "SHA256",
                "aead": "ChaCha20Poly1305"
            },

            "verify_node_cert": "false",
            "loadcache_nodes": "false",
            "enable_compress": "false",
            "compress_type": "snappy",
            "compress_size_limit": "1024",
            "max_message_size": "16777216",
            "handler_thread_cnt": "2",
            "worker_thread_cnt": "2",
            "inner_worker_thread_cnt": 2,
            "nid": "6163636f756e746163636f756e746163636f756e746163636f756e7430303030",
            "connection_options": {
                "heartbeat_interval": 3000,
                "connection_check_interval": 5000,
                "srtt_policy": 0
            }
        }
    }
}
)";

// 28bytes prefix + 4 bytes index
const std::string NID_PREFIX = "accountaccountaccountaccount";
const std::string LOCAL_IP = "127.0.0.1";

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

bp::ptree UpdateConfig(uint32_t index, const std::string& ip, uint16_t port,
                                   const std::string& protocol, uint32_t worker_num = 1,
                                   const std::string& nid_prefix = NID_PREFIX) {
    bp::ptree new_p2p_root;
    std::string new_node_config;
    try {
        bp::ptree config_root;
        std::stringstream ss1(node_config_template);
        bp::read_json<boost::property_tree::ptree>(ss1, config_root);

        auto op_cube_config_root = config_root.get_child_optional("cubenet");
        if (!op_cube_config_root) {
            std::cout << "update config failed for index:" << index << std::endl;
            return new_p2p_root;
        }
        // attention: auto& is important, or will not change even modify
        auto& cube_config_root = op_cube_config_root.get();
        auto& p2p_root = cube_config_root.get_child("p2p");
        p2p_root.erase("nid");
        auto nid = CreateHexNid(index, nid_prefix);
        p2p_root.add("nid", nid);

        auto& host_root = p2p_root.get_child("host");
        for (auto& item : host_root) {
            /*
            {
              "protocol": "ssl",
              "ip": "0.0.0.0",
              "port": 18230
            }
            */
            item.second.erase("protocol");
            item.second.add("protocol", protocol);
            item.second.erase("port");
            item.second.add("port", port);
            item.second.erase("ip");
            item.second.add("ip", ip);
            break;
        }
        p2p_root.erase("worker_thread_cnt");
        p2p_root.add("worker_thread_cnt", worker_num);

        // update log file
        auto& logging_root = cube_config_root.get_child("logging");
        std::string log_conf = logging_root.get<std::string>("log_conf");
        demo::CUBENET_INIT_LOG(log_conf);
        //
        // p2p_root.erase("private_key_file");
        // p2p_root.add("private_key_file", "../certs/server.key");

        new_p2p_root = p2p_root;

        // write to json file
        std::stringstream ss;
        bp::write_json<bp::ptree>(ss, config_root);
        new_node_config = ss.str();
        std::cout << "update config ok for index:" << index << " config:" << new_node_config << std::endl;
    } catch (...) {
        std::cout << "update config failed for index:" << index << std::endl;
    }

    // return new_node_config;
    return new_p2p_root;
}
