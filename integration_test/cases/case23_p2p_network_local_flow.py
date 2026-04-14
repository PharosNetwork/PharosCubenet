# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import random
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_initialize(self, network_id = 0):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True


        for node in all_nodes:
            self.logger.debug(f"src node[{node}] start initialize")
            _, response = self.fs.p2p_network_initialize(node, "default", "../conf/p2p.conf", network_id)
            status = self.fs.assert_response_equal(response, "status", "ok")
            self.logger.debug(f"src node[{node}] end initialize")
            if not status:
                return False
        return True

    def generate_random_u64(self):
        # The range of uint64_t is 0 to 2^64 - 1
        min_val = 0
        max_val = 2**64 - 1
        # Generate a random 64-bit unsigned integer
        u64 = random.randint(min_val, max_val)
        return u64

    def test_startup(self):
        all_nodes = self.fs.get_all_node_names()
        for node in all_nodes:
            self.logger.debug(f"src node[{node}] start up")
            _, status = self.fs.p2p_network_startup(node)
            self.logger.debug(f"src node[{node}] start up end")
            if not status:
                return False
        return True


    def test_add_network(self, src_node, xnetwork_id, seeds):
        self.logger.debug(f"src node[{src_node}] query network begin")
        _, query_res = self.fs.p2p_network_query_network_info(src_node)

        self.logger.debug(f"src node[{src_node}] query network end: query_res:{query_res}")
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                self.logger.warn(f"xnetwork_id[{xnetwork_id}] exists, don't add it.")
                return False
        subnet_work_routing_options = {
            "p2p_mesh_type": "full",
            "max_in_degree_nodes": 100,
            "max_out_degree_nodes": 100
        }
        self.logger.debug(f"src node[{src_node}] add network begin: xnetwork_id:{xnetwork_id}, seeds:{seeds}")
        _, response = self.fs.p2p_network_add_network_with_option(
            src_node, seeds, subnet_work_routing_options, xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{xnetwork_id}")
        return self.fs.assert_response_equal(response, "status", "ok")


    def create_consensus(self):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        nodes = all_nodes[:4]
        xnetwork_id = 1
        seeds = [
            {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in all_nodes[:2]
        ]
        for node in nodes:
            if not self.test_add_network(node, xnetwork_id, seeds):
                return False
        return True

    def run(self, *args, **kwargs):
        status = self.test_initialize(network_id = self.generate_random_u64())
        if status:
            print("run case test_initialize with network_id = random_u64 ok")
        else:
            print("run case test_initialize with network_id = random_u64 failed")
        time.sleep(20)
        status = self.test_startup()
        if status:
            print("run case test_startup ok")
        else:
            print("run case test_startup failed")
        time.sleep(20)
        return self.create_consensus()


