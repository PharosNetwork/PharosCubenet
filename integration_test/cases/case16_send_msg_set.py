# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time

from cases.base_case import BaseCase
from framework.utils import multiprocessing_pool
from framework.core import APISet


class P2PTestCase(BaseCase):

    def __init__(self):
        super().__init__(__name__)
        self.processes = 4

    def test_unicast_full_mesh(self, msg_id, src_node, dest_node):
        # Send unicast message in full mesh mode
        _, response = self.fs.p2p_network_send_unicast(msg_id, dest_node, src_node, xnetwork_id=2, msg="ssssssssssss")
        self.fs.assert_response_equal(response, "status", "ok")
        # Query whether message was delivered
        _, response = self.fs.p2p_network_query_msg(msg_id, dest_node, src_node)
        return self.fs.assert_response_equal(response, "msg_id_result", "1")

    @staticmethod
    def test_query_msgid(msg_id, src_node, dest_node):
        fs = APISet()
        status, response = fs.p2p_network_query_msg(msg_id, dest_node, src_node)
        return status, response, msg_id, dest_node

    def test_broadcast_full_mesh(self, msg_id, src_node, send_times):
        # Send broadcast message in full mesh mode
        _, response = self.fs.p2p_network_send_broadcast(src_node, msg_id, send_times=send_times, xnetwork_id=2, msg="ssssssssssss")
        self.fs.assert_response_equal(response, "status", "ok")
        # Verify whether broadcast message was delivered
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

    def test_unicast_partial(self, msg_id, src_node, dest_node):
        # Send unicast message in partial mode
        _, response = self.fs.p2p_network_send_unicast(msg_id, dest_node, src_node, xnetwork_id=1, msg="ssssssssssss")
        self.fs.assert_response_equal(response, "status", "ok")
        # Query whether message was delivered
        _, response = self.fs.p2p_network_query_msg(msg_id, dest_node, src_node)
        return self.fs.assert_response_equal(response, "msg_id_result", "1")

    def test_broadcast_partial(self, msg_id, src_node, send_times):
        # Send broadcast message in partial mode
        _, response = self.fs.p2p_network_send_broadcast(src_node, msg_id, send_times=send_times, xnetwork_id=1, msg="ssssssssssss")
        self.fs.assert_response_equal(response, "status", "ok")
        # Verify whether broadcast message was delivered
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
        send_times = 10
        dest_node = all_nodes[1]
        src_node = all_nodes[0]
        msg_id = self.fs.get_msg_id_from_node(src_node)
        self.logger.debug(f"full mesh: src node[{src_node}] send unicast begin: msg_id:{msg_id}, dest_node:{dest_node}")
        self.test_unicast_full_mesh(msg_id, src_node, dest_node)
        self.logger.debug(f"full mesh: src node[{src_node}] send unicast end: msg_id:{msg_id}, dest_node:{dest_node}")
        time.sleep(2)
        
        msg_id = self.fs.get_msg_id_from_node(src_node)
        self.logger.debug(f"partial: src node[{src_node}] send unicast begin: msg_id:{msg_id}, dest_node:{dest_node}")
        self.test_unicast_partial(msg_id, src_node, dest_node)
        self.logger.debug(f"partial: src node[{src_node}] send unicast end: msg_id:{msg_id}, dest_node:{dest_node}")
        time.sleep(2)

        msg_id = self.fs.get_msg_id_from_node(src_node, send_times=send_times)
        self.logger.debug(f"full mesh: src node[{src_node}] send broadcast begin: msg_id:{msg_id}")
        self.test_broadcast_full_mesh(msg_id, src_node, send_times)
        self.logger.debug(f"full mesh: src node[{src_node}] send broadcast end: msg_id:{msg_id}")
        time.sleep(2)

        msg_id = self.fs.get_msg_id_from_node(src_node, send_times=send_times)
        self.logger.debug(f"partial: src node[{src_node}] send broadcast begin: msg_id:{msg_id}")
        self.test_broadcast_partial(msg_id, src_node, send_times)
        self.logger.debug(f"partial: src node[{src_node}] send broadcast end: msg_id:{msg_id}")
        return True
