# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_remove_network(self, src_node, seeds):
        xnetwork_id = 1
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
        self.logger.debug(f"src node[{src_node}] remove network begin: xnetwork_id:{xnetwork_id}, seeds:{seeds}")
        status, response = self.fs.p2p_network_remove_network(src_node, seeds, xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add remove end: xnetwork_id:{xnetwork_id}")
        return self.fs.assert_response_equal(response, "status", "ok")

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        node = all_nodes[0]
        seeds = [
            {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in all_nodes[:2]
        ]
        return self.test_remove_network(node, seeds)
