# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time

from cases.base_case import BaseCase


class P2PTestCase(BaseCase):

    def __init__(self):
        super().__init__(__name__)

    def test_unicast(self, msg_id, src_node, dest_node):
        
        _, response = self.fs.p2p_network_send_unicast(msg_id, dest_node, src_node, xnetwork_id=1)
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_query_msgid(self, msg_id, src_node, dest_node):
        _, response = self.fs.p2p_network_query_msg(msg_id, dest_node, src_node, xnetwork_id=1)
        return self.fs.assert_response_equal(response, "msg_id_result", "1")

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        src_node = all_nodes[0]
        dest_node = all_nodes[1]
        msg_id = self.fs.get_msg_id_from_node(src_node)
        self.logger.debug(f"src node[{src_node}] send unicast begin: msg_id:{msg_id}, dest_node:{dest_node}")
        self.test_unicast(msg_id, src_node, dest_node)
        self.logger.debug(f"src node[{src_node}] send unicast end: msg_id:{msg_id}, dest_node:{dest_node}")
        time.sleep(2)
        self.logger.debug(f"src dest_node[{dest_node}] query: msg_id:{msg_id}")
        return self.test_query_msgid(msg_id, src_node, dest_node)
