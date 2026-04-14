# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_add_network(self, all_nodes):
        src_node = all_nodes[0]
        xnetwork_id = 1
        seeds = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in all_nodes[:2]
        ]

        # Confirm whether current xnetwork_id has been created in advance
        self.logger.debug(f"src node[{src_node}] query network begin")
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        self.logger.debug(f"src node[{src_node}] query network end: query_res:{query_res}")
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                self.logger.warn(f"xnetwork_id[{xnetwork_id}] exists, don't add it.")
                return False

        # Create network
        self.logger.debug(f"src node[{src_node}] add network begin: xnetwork_id:{xnetwork_id}, seeds:{seeds}")
        _, response = self.fs.p2p_network_add_network(src_node, seeds, xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{xnetwork_id}")
        self.fs.assert_response_equal(response, "status", "ok")

        # Verify if addition is successful
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                return True
        self.logger.warn(
            f"query network error: xnetwork_id[{xnetwork_id}] not found")
        return False

    def test_add_network_with_options(self, all_nodes):
        src_node = all_nodes[0]
        xnetwork_id = 2
        seeds = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in all_nodes
        ]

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
        _, response = self.fs.p2p_network_add_network_with_option(src_node, seeds, subnet_work_routing_options,
                                                                   xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{xnetwork_id}")
        self.fs.assert_response_equal(response, "status", "ok")

        time.sleep(10)

        # Verify if addition is successful, and whether the number of neighbor nodes in full mesh is total count - 1
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            self.logger.debug(
                f'xnetwork_id[{item.get("kad_key").get("xnetwork_id")}] neighbors size: {len(item.get("neighbors"))}')
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)) and len(item.get("neighbors")) == len(seeds) - 1:
                return True
        return False

    def test_remove_network(self, all_nodes):
        src_node = all_nodes[0]
        xnetwork_id = 2
        seeds = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in all_nodes
        ]

        # Verify whether current network can be deleted
        self.logger.debug(f"src node[{src_node}] query network begin")
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        is_xnetwork_id_exist = False
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                is_xnetwork_id_exist = True
                break
        if not is_xnetwork_id_exist:
            self.logger.warn(f"xnetwork_id[{xnetwork_id}]  not exist, please add it before remove.")
            return False

        # Delete specified network
        self.logger.debug(f"src node[{src_node}] remove network begin: xnetwork_id:{xnetwork_id}, seeds:{seeds}")
        status, response = self.fs.p2p_network_remove_network(src_node, seeds, xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add remove end: xnetwork_id:{xnetwork_id}")
        self.fs.assert_response_equal(response, "status", "ok")

        # Verify whether network deletion is successful
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                self.logger.warn(f"xnetwork_id[{xnetwork_id}] remove failed!")
                return False
        return True

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.fs.assert_is_true(self.test_add_network(all_nodes))
        self.fs.assert_is_true(self.test_add_network_with_options(all_nodes))
        self.fs.assert_is_true(self.test_remove_network(all_nodes))
        self.fs.assert_is_true(self.test_add_network_with_options(all_nodes))
        return True
