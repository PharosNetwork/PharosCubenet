# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys

from cases.base_case import BaseCase
from framework.utils import multiprocessing_pool
from framework.core import APISet


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)
        self.processes = 4

    def test_broadcast(self, msg_id, src_node, send_times):
        _, response = self.fs.p2p_network_send_broadcast(src_node, msg_id, send_times=send_times)
        return self.fs.assert_response_equal(response, "status", "ok")


    @staticmethod
    def test_query_msgid(msg_id, src_node, dest_node):
        fs = APISet()
        status, response = fs.p2p_network_query_msg(msg_id, dest_node, src_node)
        return status, response, msg_id, dest_node

    def query_broadcast_msg_id(self, msg_id, src_node, send_times):
        node_list = self.fs.get_all_node_names()
        func_params = []
        for _ in range(send_times):
            msg_id += 1
            func_params.extend([(msg_id, src_node, i) for i in node_list if i != src_node])
        for _, response, msg_id, dest_node_name in multiprocessing_pool(self.test_query_msgid, func_params,
                                                                        self.processes):
            status = self.fs.assert_response_equal(response, "msg_id_result", "1")
            self.logger.info(
                f"dest_node:{dest_node_name}, msg_id:{msg_id}, send_result:{'ok' if status else 'fail'}")
        return True

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        src_node = all_nodes[0]
        send_times = 10
        msg_id = self.fs.get_msg_id_from_node(src_node, send_times=send_times)
        self.logger.debug(f"src node[{src_node}] send broadcast begin: msg_id:{msg_id}")
        self.test_broadcast(msg_id, src_node, send_times)
        self.logger.debug(f"src node[{src_node}] send broadcast end: msg_id:{msg_id}")
        time.sleep(10)
        self.logger.debug(f"src dest_node[{src_node}] query: msg_id:{msg_id}")
        return self.query_broadcast_msg_id(msg_id, src_node, send_times)
