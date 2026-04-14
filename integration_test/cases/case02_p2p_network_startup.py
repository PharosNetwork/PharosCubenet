# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_startup(self, src_node):
        _, response = self.fs.p2p_network_startup(src_node)
        return self.fs.assert_response_equal(response, "status", "ok")

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        for node in all_nodes:
            self.logger.debug(f"src node[{node}] start up")
            status = self.test_startup(node)
            self.logger.debug(f"src node[{node}] start up end")
            if not status:
                return False
        for node in all_nodes:
            if not self.check_network_start_is_success(node, len(all_nodes)-1):
                return False
        for node in all_nodes:
            if not self.check_djk_map_is_success(node, len(all_nodes)-1):
                return False
        return True
