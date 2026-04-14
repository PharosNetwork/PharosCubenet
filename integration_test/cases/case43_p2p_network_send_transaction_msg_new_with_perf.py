# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

from cases.base_case import BaseCase
import json
import random
import string



# # transaction json
# ## change_consensus transaction
# {
#   "type": "change_consensus",
#   "data": {
#     "xnetwork_id": 1,
#     "add_nodes":  [
#       {
#         "protocol": "noise_tcp",
#         "ip": "1.1.1.1",
#         "port": 1000,
#         "nid": "hexnid1"
#       }
#     ],
#     "remove_nodes": [
#       {
#         "protocol": "noise_tcp",
#         "ip": "1.1.1.1",
#         "port": 1000,
#         "nid": "hexnid2"
#       }
#     ]
#   }
# }
# 
# 
# # normal transaction
# {
#   "type": "normal",
#   "data": {
#     "content": "something"
#   }
# }




class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_send_msg(self, all_nodes):
        p2p_network="default"
        random_string = ''.join(random.choices(string.ascii_letters + string.digits, k=500))
        normal_transaction = {
            "type": "normal",
            "data": {
                "content": random_string
            }
        }
        transactionmsg = json.dumps(normal_transaction)
        for node in all_nodes:
            if node in [f"node{i}" for i in range(5)]:
                _, response = self.fs.p2p_network_initialize_send_transaction_msg_new_with_perf(src_node=node, p2p_network=p2p_network, transactionmsg=transactionmsg)

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        self.test_send_msg(all_nodes)
        return True

