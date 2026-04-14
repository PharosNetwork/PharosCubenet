# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time

from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def remove_nodes(self, nodes):
        for random_node in nodes:
            print(f"random_node: {random_node}")
            _, response = self.fs.p2p_network_initialize_get_is_init(src_node=random_node, p2p_network='default')
            print(f"random_node: {random_node}, is init: ", self.fs.get_response_val(response, "info"))
            if self.fs.get_response_val(response, "info") == "0":
                time.sleep(5)
                continue
            self.fs.p2p_network_shutdown(random_node)
            break

    def run(self, *args, **kwargs):
        print("args:", args)
        print("kwargs:", kwargs)
        if len(args) == 0:
            print("please input start nodes")
            return False
        start_nodes = args[0].split(',')
        self.logger.debug(f"start_nodes size:{len(start_nodes)}")

        self.remove_nodes(start_nodes)
        return True
