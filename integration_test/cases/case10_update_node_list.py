# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_update_node_list(self, src_node, add_dest_nodes, remove_dest_nodes):
        # for dest_node in add_dest_nodes:
        #     status, query_res = self.fs.p2p_network_check_node_exist_and_reachable(src_node, dest_node)
        #     if not status:
        #         self.logger.error(f"src_node[{src_node}]  query dest_node[{dest_node}] info error")
        #         return False
        #     is_node_exist = self.fs.get_response_val(query_res, "status") == 'ok'
        #     if is_node_exist:
        #         self.logger.warn(
        #             f"src_node[{src_node}]  query dest_node[{dest_node}] is exist, must remove it first before add.")
        #         return False
        #     
        # for dest_node in remove_dest_nodes:
        #     status, query_res = self.fs.p2p_network_check_node_exist_and_reachable(src_node, dest_node)
        #     if not status:
        #         self.logger.error(f"src_node[{src_node}]  query dest_node[{dest_node}] info error")
        #         return False
        #     is_node_exist = self.fs.get_response_val(query_res, "status") != 'ok'
        #     if is_node_exist:
        #         self.logger.warn(
        #             f"src_node[{src_node}]  query dest_node[{dest_node}] is not exist, must add it first before remove.")
        #         return False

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

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        src_node = all_nodes[0]
        add_dest_nodes = all_nodes[2:3]
        remove_dest_nodes = all_nodes[3:]
        return self.test_update_node_list(src_node, add_dest_nodes, remove_dest_nodes)
