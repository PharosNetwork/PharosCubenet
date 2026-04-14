# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import random

from multiprocessing import Pool

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase
from framework.core import APISet


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_stop_send_msg(self, all_nodes):
        for node in all_nodes:
            _, response = self.fs.p2p_network_initialize_stop_send_transaction_msg_new(src_node=node, p2p_network='default')


    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        self.test_stop_send_msg(all_nodes)
        return True

