# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_add_node_list(self, all_nodes):
        src_node = all_nodes[0]
        dest_nodes = all_nodes[2:4]
        xnetwork_id = 1
        add_nodes = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(add_node, "ip"),
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port": self.fs.get_framework_node_val(add_node, "port")
             } for add_node in dest_nodes
        ]

        self.logger.debug(f"src node[{src_node}] add node:[{add_nodes}] xnetwork_id[{xnetwork_id}] begin")
        _, response = self.fs.p2p_network_add_node_list(src_node, add_nodes, xnetwork_id)
        self.fs.assert_response_equal(response, "status", "ok")
        # Verify if node exists
        nid_list = [i.get("nid") for i in add_nodes]
        print(str(xnetwork_id), nid_list)
        time.sleep(5)
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        print(query_res)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            print(item.get("kad_key").get("xnetwork_id"), [i.get("nid") for i in item.get("neighbors")])
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                exist_nid_list = [i.get("nid") for i in item.get("neighbors")]
                return self.fs.assert_is_true(set(nid_list).issubset(exist_nid_list))
        return False

    def test_remove_node_list(self, all_nodes):
        src_node = all_nodes[0]
        dest_nodes = all_nodes[2:3]
        xnetwork_id = 1
        remove_nodes = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(remove_node, "ip"),
             "nid": self.fs.get_framework_node_val(remove_node, "nid"),
             "port": self.fs.get_framework_node_val(remove_node, "port")
             } for remove_node in dest_nodes
        ]
        self.logger.debug(f"src node[{src_node}] remove node:[{remove_nodes}] xnetwork_id[{xnetwork_id}] begin")
        _, response = self.fs.p2p_network_remove_node_list(src_node, remove_nodes, xnetwork_id)
        self.fs.assert_response_equal(response, "status", "ok")
        # Verify if node exists
        nid_list = [self.fs.get_node_nid(i) for i in remove_nodes]
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_is_true(item.get("kad_key").get("xnetwork_id") == str(xnetwork_id)):
                exist_nid_list = [i.get(nid) for i in item.get("neighbors")]
                return self.fs.assert_is_false(set(nid_list).issubset(exist_nid_list))
        return True

    def test_update_node_list(self, all_nodes):
        src_node = all_nodes[0]
        add_dest_nodes = all_nodes[2:3]
        remove_dest_nodes = all_nodes[3:4]
        xnetwork_id = 1
        add_nodes = [
            {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(add_node, "ip"),
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port": self.fs.get_framework_node_val(add_node, "port")
             } for add_node in add_dest_nodes
        ]
        remove_nodes = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(remove_node, "ip"),
             "nid": self.fs.get_framework_node_val(remove_node, "nid"),
             "port": self.fs.get_framework_node_val(remove_node, "port")
             } for remove_node in remove_dest_nodes
        ]
        self.logger.debug(
            f"src node[{src_node}] update add_nodes:[{add_nodes}], remove_nodes:[{remove_nodes}],  xnetwork_id[{xnetwork_id}] begin")
        _, response = self.fs.p2p_network_update_node_list(src_node, add_nodes, remove_nodes, xnetwork_id)
        self.fs.assert_response_equal(response, "status", "ok")

        # Verify whether modified nodes take effect
        remove_nid_list = [self.fs.get_node_nid(i) for i in remove_nodes]
        add_nid_list = [self.fs.get_node_nid(i) for i in add_nodes]
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_is_true(item.get("kad_key").get("xnetwork_id") == str(xnetwork_id)):
                exist_nid_list = [i.get(nid) for i in item.get("neighbors")]
                return (self.fs.assert_is_false(set(remove_nid_list).issubset(exist_nid_list)) and
                        self.fs.assert_is_true(set(add_nid_list).issubset(exist_nid_list)))
        return True

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.fs.assert_is_true(self.test_add_node_list(all_nodes))
        # self.fs.assert_is_true(self.test_remove_node_list(all_nodes))
        # self.fs.assert_is_true(self.test_update_node_list(all_nodes))
        return True
