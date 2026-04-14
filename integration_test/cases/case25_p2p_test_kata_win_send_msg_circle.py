# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import json
import time
import random
import datetime
from cases.base_case import BaseCase
from framework.utils import generate_cubenet_conf
class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def send_msg_circle(self, all_nodes):
        for src_node in all_nodes:
            for dst_node in all_nodes:
                self.logger.debug(f"src node[{src_node}] send msg to [{dst_node}]")
                self.fs.p2p_network_send_msg_circle(msg_id=1, dest_node=dst_node, src_node=src_node)
        return True

    def send_msg_single(self, all_nodes):
        for i in range(1):
            self.logger.debug(f"{datetime.datetime.now()}: src node2 send msg to node1")
            self.fs.p2p_network_send_msg_circle(msg_id=1, dest_node="node1", src_node="node2")


    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        self.send_msg_single(all_nodes)
        return True