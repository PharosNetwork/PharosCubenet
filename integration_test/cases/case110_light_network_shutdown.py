# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import random
import sys
import pdb

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_light_network_shutdown(self):
        """Test LightNetwork shutdown"""
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True

        net_size = len(all_nodes)

        ## Initialize first
        #for i in range(net_size):
        #    node = all_nodes[i]
        #    self.logger.debug(f"node[{node}] start initialize light network")

        #    http_port = 18080 + i * 10
        #    ws_port = 28080 + i * 10

        #    _, response = self.fs.light_network_initialize(
        #        node,
        #        lightnet_network="default",
        #        config_path="../conf/p2p.conf",
        #        http_port=http_port,
        #        ws_port=ws_port
        #    )
        #    status = self.fs.assert_response_equal(response, "status", "ok")
        #    if not status:
        #        self.logger.warn(f"node[{node}] light network initialize failed")
        #        return False

        #    self.logger.debug(f"node[{node}] end initialize light network")

        #time.sleep(3)
        #print("light network initialized, start shutdown\n")

        # Execute shutdown
        for i in range(net_size):
            node = all_nodes[i]
            self.logger.debug(f"node[{node}] start shutdown light network")

            _, response = self.fs.light_network_shutdown(
                node,
                lightnet_network="default"
            )
            status = self.fs.assert_response_equal(response, "status", "ok")
            if not status:
                self.logger.warn(f"node[{node}] light network shutdown failed")
                return False

            self.logger.debug(f"node[{node}] end shutdown light network")

        print("test light network shutdown ok\n")
        return True

    def run(self, *args, **kwargs):
        status2 = self.test_light_network_shutdown()
        if status2:
            print("run case test_light_network_shutdown ok")
        else:
            print("run case test_light_network_shutdown failed")

        return status2