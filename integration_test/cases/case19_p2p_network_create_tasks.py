# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys
import json
import uuid

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)
        self.ch = None
        self.conf_path = "./deploy/conf/cubenet.conf"

    def test_create_unicast_task(self, all_nodes):
        task_id = f't-{uuid.uuid4()}'
        src_node = all_nodes[0]
        dest_node = all_nodes[1]
        msg_num = 10
        msg_type = 1
        msg_start = 1
        msg_end = 10
        xnetwork_id = 1
        package_size = 300
        p2p_network = "default"
        status, response = self.fs.p2p_network_performance_ack_message(task_id, dest_node, src_node, msg_num, msg_type,
                                                                       msg_start, msg_end,
                                                                       xnetwork_id, package_size,
                                                                       p2p_network=p2p_network)
        self.fs.assert_response_equal(response, "status", "ok")
        status, response = self.fs.p2p_network_performance_start_task(task_id, src_node, p2p_network=p2p_network)
        self.fs.assert_response_equal(response, "status", "ok")
        return True

    def test_create_broadcast_task(self, all_nodes):
        task_id = f't-{uuid.uuid4()}'
        src_node = all_nodes[0]
        dest_node = all_nodes[1]
        msg_num = 10
        msg_type = 2
        msg_start = 1
        msg_end = 10
        xnetwork_id = 1
        package_size = 300
        p2p_network = "default"
        status, response = self.fs.p2p_network_performance_ack_message(task_id, dest_node, src_node, msg_num, msg_type,
                                                                       msg_start, msg_end,
                                                                       xnetwork_id, package_size,
                                                                       p2p_network=p2p_network)
        self.fs.assert_response_equal(response, "status", "ok")
        status, response = self.fs.p2p_network_performance_start_task(task_id, src_node, p2p_network=p2p_network)
        self.fs.assert_response_equal(response, "status", "ok")
        return True

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        all_ips = self.fs.get_all_node_ips()
        self.ch = ConfigHandler(ips=all_ips, network_size=len(all_nodes))
        self.ch.init_config()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.test_create_unicast_task(all_nodes)
        time.sleep(2)
        self.test_create_broadcast_task(all_nodes)
        return True
