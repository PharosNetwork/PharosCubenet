# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_query_node_list(self, src_node, dest_nodes):
        target_dest_nodes = []
        for dest_node in dest_nodes:
            _, query_res = self.fs.p2p_network_check_node_exist_and_reachable(src_node, dest_node)
            if self.fs.assert_response_equal(query_res, "status", "ok"):
                target_dest_nodes.append(dest_node)

        if not self.fs.assert_api.assert_equal(len(target_dest_nodes), len(dest_nodes)):
            self.logger.warn(f"src_node[{src_node}]], query dest_node[{dest_nodes}], target_dest_nodes[{target_dest_nodes}]")
            return False
        return True

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        src_node = all_nodes[0]
        dest_nodes = all_nodes[1:2]
        return self.test_query_node_list(src_node, dest_nodes)
