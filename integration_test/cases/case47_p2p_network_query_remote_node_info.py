# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import json
import time
import random
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def generate_nodes(self, all_nodes, consensus_nodes):
        add_nodes = [
            {"protocol": "noise_tcp",
             "ip": self.fs.framework_conf.get(add_node).get('ip'),
             "nid": self.fs.framework_conf.get(add_node).get('nid'),
             "port": self.fs.framework_conf.get(add_node).get('port')
             } for add_node in all_nodes if add_node in consensus_nodes
        ]
        for node in all_nodes:
            if node in consensus_nodes:
                self.fs.framework_conf[node]["is_consensus"] = "yes"
            else:
                self.fs.framework_conf[node]["is_consensus"] = "no"

        with open("deploy/conf/genesis.json", 'r', encoding='utf-8') as f:
            data = json.load(f)

        data["state_info"]["current_state"]["consensus_nodes"] = add_nodes
        data["state_info"]["history_state"]["0"]["consensus_nodes"] = add_nodes

        return data

    def test_initialize(self, network_id = 0):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        consensus_nodes = all_nodes[:-2]
        for node in all_nodes:
            nid = self.fs.get_node_nid(node)
            tcp_port = self.fs.get_framework_node_val(node, "port")
            private_key_file = '../certs/server.key'
            all_nodes_str = json.dumps(self.generate_nodes(all_nodes, consensus_nodes))
            cubenet_config = {"cubenet": {
                "admin": {
                    "http_server": [
                            {
                                "status": True, "server_ip": "0.0.0.0",
                                "server_port": self.fs.get_framework_node_val(node, "admin_port")
                             }
                    ]
                },
                "p2p": {
                    "extra": {
                        "pubkey_nid_verify": False
                    }
                }
            }
            }
            self.logger.debug(f"src node[{node}] start initialize")
            _, response = self.fs.p2p_network_initialize_with_content(
                node, "default", json.dumps(cubenet_config), all_nodes_str, network_id, nid, tcp_port,
                private_key_file, "")
            status = self.fs.assert_response_equal(response, "status", "ok")
            self.logger.debug(f"src node[{node}] end initialize")
            if not status:
                return False
        time.sleep(5)
        print("default start")
        for node in all_nodes:
            _, response = self.fs.p2p_network_startup(node, p2p_network="default")
            self.fs.assert_response_equal(response, "status", "ok")
        return True

    def query_network_info(self):
        _, res_0 = self.fs.p2p_network_get_network_info("node3", 0)
        self.fs.assert_response_equal(res_0, "status", "ok")
        _, res_1 = self.fs.p2p_network_get_network_info("node3", 1)
        self.fs.assert_response_equal(res_1, "status", "ok")

    def query_remote_network_info(self):
        _, res_0 = self.fs.p2p_network_send_node_network_info("node3", self.fs.framework_conf.get("node1").get('nid'), 0)
        self.fs.assert_response_equal(res_0, "status", "ok")
        time.sleep(2)
        self.fs.p2p_network_query_node_network_info("node3", self.fs.framework_conf.get("node1").get('nid'))

        _, res_0 = self.fs.p2p_network_send_node_network_info("node3", self.fs.framework_conf.get("node2").get('nid'), 1)
        self.fs.assert_response_equal(res_0, "status", "ok")
        time.sleep(2)
        self.fs.p2p_network_query_node_network_info("node3", self.fs.framework_conf.get("node2").get('nid'))

        _, res_0 = self.fs.p2p_network_send_node_network_info("node3", self.fs.framework_conf.get("node2").get('nid'), 2)
        self.fs.assert_response_equal(res_0, "status", "ok")
        time.sleep(2)
        self.fs.p2p_network_query_node_network_info("node3", self.fs.framework_conf.get("node2").get('nid'))


    def generate_random_u64(self):
        # The range of uint64_t is 0 to 2^64 - 1
        min_val = 0
        max_val = 2**64 - 1
        # Generate a random 64-bit unsigned integer
        u64 = random.randint(min_val, max_val)
        return u64

    def run(self, *args, **kwargs):
        status = self.test_initialize(network_id = self.generate_random_u64())
        if status:
            print("run case test_initialize with network_id = random_u64 ok")
            time.sleep(20)
        else:
            print("run case test_initialize with network_id = random_u64 failed")
        self.query_network_info()
        self.query_remote_network_info()
        return status
