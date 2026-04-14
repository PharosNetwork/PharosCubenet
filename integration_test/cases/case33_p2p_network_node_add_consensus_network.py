# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import random

from multiprocessing import Pool

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase
from framework.core import APISet


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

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
            "max_in_degree_nodes": 80,
            "max_out_degree_nodes": 80
        }
        self.logger.debug(f"src node[{src_node}] add network begin: xnetwork_id:{xnetwork_id}, seeds:{seeds}")
        _, response = self.fs.p2p_network_add_network_with_option(
            src_node, seeds, subnet_work_routing_options, xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{xnetwork_id}")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_update_node_list(self, src_node, add_dest_nodes, remove_dest_nodes):
        xnetwork_id = 1
        add_nodes = [
            {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(add_node, "ip"),
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port": self.fs.get_framework_node_val(add_node, "port")
             } for add_node in add_dest_nodes
        ]
        remove_nodes = [
            {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(remove_node, "ip"),
             "nid": self.fs.get_framework_node_val(remove_node, "nid"),
             "port": self.fs.get_framework_node_val(remove_node, "port")
             } for remove_node in remove_dest_nodes
        ]
        self.logger.debug(f"src node[{src_node}] update add_nodes:[{add_nodes}], remove_nodes:[{remove_nodes}],  xnetwork_id[{xnetwork_id}] begin")
        _, response = self.fs.p2p_network_update_node_list(src_node, add_nodes, remove_nodes, xnetwork_id)
        return self.fs.assert_response_equal(response, "status", "ok")

    def add_consensus_network(self, all_nodes, start_nodes):
        # random_node = random.choice(all_nodes[5:50])
        # random_node = start_nodes
        for random_node in start_nodes:
            seeds = [
                {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(node, "ip"),
                 "nid": self.fs.get_framework_node_val(node, "nid"),
                 "port": self.fs.get_framework_node_val(node, "port")
                 } for node in all_nodes if node in (f'node{i}' for i in range(4))
            ]
            _, response = self.fs.p2p_network_get_node_type(src_node=random_node, p2p_network='default')
            print(f"random_node: {random_node}, node_type: ", self.fs.get_response_val(response, "info"), seeds)
            if self.fs.get_response_val(response, "info") == "0":
                self.test_add_network(random_node, 1, seeds)
                time.sleep(10)
                for n in all_nodes:
                    if n == random_node:
                        continue

                    _, response = self.fs.p2p_network_initialize_get_is_init(src_node=n, p2p_network='default')
                    print(f"n: {n}, is init: ", self.fs.get_response_val(response, "info"))
                    if self.fs.get_response_val(response, "info") == "0":
                        continue

                    _, response = self.fs.p2p_network_get_node_type(src_node=n, p2p_network='default')
                    print(f"n: {n}, node_type: ", self.fs.get_response_val(response, "info"))
                    if self.fs.get_response_val(response, "info") == "1":
                        add_dest_nodes = [random_node]
                        remove_dest_nodes = []
                        self.test_update_node_list(n, add_dest_nodes, remove_dest_nodes)
                return
            time.sleep(3)

    def run(self, *args, **kwargs):

        print("args:", args)
        print("kwargs:", kwargs)
        if len(args) == 0:
            print("please input start nodes")
            return False
        start_nodes = args[0].split(',')
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return False
        self.logger.debug(f"all nodes size:{len(start_nodes)}")

        self.add_consensus_network(all_nodes, start_nodes)
        return True

