# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time

from cases.base_case import BaseCase
from framework.utils import multiprocessing_pool
from framework.core import APISet


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)
        self.consensus_xnetwork_id = 11
        self.root_xnetwork_id = 12
        self.processes = 4

    def test_create_networks(self, all_nodes):
        # Create consensus network full mesh
        src_node = all_nodes[0]
        seeds = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in all_nodes[:2]
        ]

        self.logger.debug(f"src node[{src_node}] query network begin")
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        self.logger.debug(f"src node[{src_node}] query network end: query_res:{query_res}")
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(self.consensus_xnetwork_id)):
                self.logger.warn(f"xnetwork_id[{self.consensus_xnetwork_id}] exists, don't add it.")
                return False
        subnet_work_routing_options = {
            "p2p_mesh_type": "full",
            "max_in_degree_nodes": 100,
            "max_out_degree_nodes": 100
        }
        self.logger.debug(
            f"src node[{src_node}] add network begin: xnetwork_id:{self.consensus_xnetwork_id}, seeds:{seeds}")
        _, response = self.fs.p2p_network_add_network_with_option(src_node, seeds, subnet_work_routing_options,
                                                                   self.consensus_xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{self.consensus_xnetwork_id}")
        self.fs.assert_response_equal(response, "status", "ok")

        # Create root network, partial
        seeds = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in all_nodes
        ]

        # Confirm whether current xnetwork_id is created in advance
        self.logger.debug(f"src node[{src_node}] query network begin")
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        self.logger.debug(f"src node[{src_node}] query network end: query_res:{query_res}")
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(self.root_xnetwork_id)):
                self.logger.warn(f"xnetwork_id[{self.root_xnetwork_id}] exists, don't add it.")
                return False

        # Create network
        self.logger.debug(f"src node[{src_node}] add network begin: xnetwork_id:{self.root_xnetwork_id}, seeds:{seeds}")
        _, response = self.fs.p2p_network_add_network(src_node, seeds, self.root_xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{self.root_xnetwork_id}")
        self.fs.assert_response_equal(response, "status", "ok")

        # Verify whether addition is successful and whether neighbor node count is total-1 under full mesh
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            self.logger.debug(
                f'xnetwork_id[{item.get("kad_key").get("xnetwork_id")}] neighbors size: {len(item.get("neighbors"))}')
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(self.consensus_xnetwork_id)) and len(item.get("neighbors")) == len(seeds) - 1:
                return True
        self.logger.warn(
            f"query network error: xnetwork_id[{self.consensus_xnetwork_id}] not found or nodes size error: except {len(seeds) - 1}")
        return False

    def test_query_nid_exist(self, src_node, target_node, xnetwork_id):
        # Query whether nid exists under specified network
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                exist_nid_list = [i.get(nid) for i in item.get("neighbors")]
                return self.get_node_nid(target_node) in exist_nid_list
        self.logger.warn(f"current xnetwork_id[{xnetwork_id}] not found!")
        return False

    def test_send_unicast(self, all_nodes):
        # Send unicast message under consensus network
        dest_node = all_nodes[1]
        src_node = all_nodes[0]
        msg_id = self.fs.get_msg_id_from_node(src_node)
        self.fs.assert_is_true(self.test_query_nid_exist(src_node, dest_node, self.consensus_xnetwork_id))
        _, response = self.fs.p2p_network_send_unicast(msg_id, dest_node, src_node, package_size=130 * 1024,
                                                       xnetwork_id=self.consensus_xnetwork_id)
        self.fs.assert_response_equal(response, "status", "ok")
        # Query whether message arrives
        _, response = self.fs.p2p_network_query_msg(msg_id, dest_node, src_node)
        self.fs.assert_response_equal(response, "msg_id_result", "1")

        # Send unicast message under root network
        msg_id = self.fs.get_msg_id_from_node(src_node)
        _, response = self.fs.p2p_network_send_unicast(msg_id, dest_node, src_node, package_size=25 * 1024 * 1024,
                                                       xnetwork_id=self.root_xnetwork_id)
        self.fs.assert_response_equal(response, "status", "ok")
        # Query whether message arrives
        _, response = self.fs.p2p_network_query_msg(msg_id, dest_node, src_node)
        self.fs.assert_response_equal(response, "msg_id_result", "1")

    @staticmethod
    def test_query_msgid(msg_id, src_node, dest_node):
        fs = APISet()
        status, response = fs.p2p_network_query_msg(msg_id, dest_node, src_node)
        return status, response, msg_id, dest_node

    def test_send_broadcast(self, all_nodes):
        src_node = all_nodes[0]
        msg_id = self.fs.get_msg_id_from_node(src_node)
        # Send broadcast message under consensus network
        _, response = self.fs.p2p_network_send_broadcast(src_node, msg_id, send_times=send_times,
                                                         xnetwork_id=self.consensus_xnetwork_id)
        self.fs.assert_response_equal(response, "status", "ok")
        # Verify whether broadcast message arrives
        node_list = self.fs.get_all_node_names()
        func_params = []
        for _ in range(send_times):
            msg_id += 1
            func_params.extend([(msg_id, src_node, i) for i in node_list if i != src_node])
        for _, response, msg_id, dest_node_name in multiprocessing_pool(self.test_query_msgid, func_params,
                                                                        self.processes):
            self.logger.info(f"dest_node:{dest_node_name}, msg_id:{msg_id}")
            self.fs.assert_response_equal(response, "msg_id_result", "1")

        # Send broadcast message under root network
        msg_id = self.fs.get_msg_id_from_node(src_node)
        _, response = self.fs.p2p_network_send_broadcast(src_node, msg_id, send_times=send_times,
                                                         xnetwork_id=self.root_xnetwork_id)
        self.fs.assert_response_equal(response, "status", "ok")
        # Verify whether broadcast message arrives
        node_list = self.fs.get_all_node_names()
        func_params = []
        for _ in range(send_times):
            msg_id += 1
            func_params.extend([(msg_id, src_node, i) for i in node_list if i != src_node])
        for _, response, msg_id, dest_node_name in multiprocessing_pool(self.test_query_msgid, func_params,
                                                                        self.processes):
            self.logger.info(
                f"dest_node:{dest_node_name}, msg_id:{msg_id}")
            self.fs.assert_response_equal(response, "msg_id_result", "1")

    def test_node_change(self):
        pass

    def check_node_reachable(self, all_nodes):
        target_node = all_nodes[1]
        src_node = all_nodes[0]
        _, query_res = self.fs.p2p_network_check_node_exist_and_reachable(src_node, target_node)
        self.fs.assert_response_equal(query_res, "status", "ok")
        return True

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.fs.assert_is_true(self.test_create_networks(test_create_networks))
        self.test_send_unicast(all_nodes)
        self.test_send_broadcast(all_nodes)
        self.test_node_change()
        self.check_node_reachable(all_nodes)
        return True
