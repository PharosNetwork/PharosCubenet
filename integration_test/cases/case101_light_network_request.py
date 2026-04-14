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

    def test_light_network_initialize(self):
        """Test multiple LightNetworks using different ports"""
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True

        net_size = len(all_nodes)

        #for i in range(net_size):
        #    node = all_nodes[i]
        #    self.logger.debug(f"node[{node}] start initialize light network")

        #    # Use different http_port and ws_port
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
        #time.sleep(5)

        for i in range(net_size):
            node = all_nodes[i]
            self.logger.debug(f"node[{node}] start initialize light network")

            # Use different http_port and ws_port
            http_port = 18080 + i * 10
            ws_port = 28080 + i * 10

            # Send HTTP request to /hello
            method = "GET"
            path = "/hello"
            self.logger.debug(f"Sending GET request to /hello")
            status, response = self.fs.light_http_request(
                node,
                http_port,
                method,
                path
            )
            self.logger.debug(f"Response: {response}")

        for i in range(net_size):
            node = all_nodes[i]
            self.logger.debug(f"node[{node}] start initialize light network")

            # Use different http_port and ws_port
            http_port = 18080 + i * 10
            ws_port = 28080 + i * 10

            # Send HTTP request to /
            method = "GET"
            path = "/"
            self.logger.debug(f"Sending GET request to /")
            status, response = self.fs.light_http_request(
                node,
                http_port,
                method,
                path
            )
            self.logger.debug(f"Response: {response}")

        for i in range(net_size):
            node = all_nodes[i]
            self.logger.debug(f"node[{node}] start initialize light network")

            # Use different http_port and ws_port
            http_port = 18080 + i * 10
            ws_port = 28080 + i * 10

            # Send HTTP request to /
            method = "POST"
            path = "/echo"
            self.logger.debug(f"Sending POST request to /echo")
            status, response = self.fs.light_http_request(
                node,
                http_port,
                method,
                path
            )
            self.logger.debug(f"Response: {response}")

        print("test light network initialize with different ports ok\n")

        return True

    def run(self, *args, **kwargs):
        status1 = self.test_light_network_initialize()
        if status1:
            print("run case test_light_network_initialize ok\n")
        else:
            print("run case test_light_network_initialize failed\n")

        return status1