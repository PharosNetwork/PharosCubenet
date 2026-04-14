# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_shutdown(self, src_node):
        _, response = self.fs.p2p_network_shutdown(src_node)
        return self.fs.assert_response_equal(response, "status", "ok")

    def run(self, *args, **kwargs):
        for node in self.fs.get_all_node_names():
            self.logger.debug(f"node[{node}] shutdown")
            self.test_shutdown(node)
            self.logger.debug(f"node[{node}] shutdown")
        return True
