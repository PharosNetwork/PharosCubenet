# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import json
from cases.base_case import BaseCase
class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)
    def test_send_msg(self):
        for node in [f"node{i}" for i in range(100)]:
            framework_conf_copy = self.fs.framework_conf.deepcopy()
            framework_conf_copy.pop(node)
            nodes_str = framework_conf_copy
            _, response = self.fs.p2p_network_send_broadcast_msg_loop(
                src_node=node, p2p_network='default', nodes_str=json.dumps(nodes_str))
    def run(self, *args, **kwargs):
        self.test_send_msg()
        return True