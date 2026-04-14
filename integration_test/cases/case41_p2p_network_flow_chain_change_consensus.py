# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import os
import random


from framework.utils import multiprocessing_pool, generate_cubenet_conf
from cases.base_case import BaseCase


def send_msg(fs, random_two):
    src_node, dest_node = random_two[0], random_two[1]
    msg_id = fs.get_msg_id_from_node(src_node)
    fs.test_unicast(msg_id, src_node, dest_node, "default")
    fs.test_broadcast(msg_id, src_node, 1)


class P2PTestCase(BaseCase):
    def __init__(self):
        self.processes = 2
        self.bnt_name = 'kata-p2p-node-64-node'
        self.cetina_job_name = {"kata": "kata_p2p_node", "aliyun": "aliyun_p2p_node"}.get(os.environ.get("P2PNODE_ENV_TYPE"), "local_p2p_node")
        self.conf_path = "./deploy/conf/cubenet.conf"
        super().__init__(__name__)

    # generate consensus nodes and genesis.json
    def generate_nodes(self, all_nodes, consensus_nodes):
        add_nodes = [
            {"protocol": "noise_tcp",
             "ip": self.fs.framework_conf.get(add_node).get('ip'),
             "nid": self.fs.framework_conf.get(add_node).get('nid'),
             "port": self.fs.framework_conf.get(add_node).get('port')
             } for add_node in all_nodes if add_node in consensus_nodes
        ]
        for node in all_nodes:
            if node in consensus_nodes:
                self.fs.framework_conf[node]["is_consensus"] = "yes"
            else:
                self.fs.framework_conf[node]["is_consensus"] = "no"

        with open("deploy/conf/genesis.json", 'r', encoding='utf-8') as f:
            data = json.load(f)

        data["state_info"]["current_state"]["consensus_nodes"] = add_nodes
        data["state_info"]["history_state"]["0"]["consensus_nodes"] = add_nodes

        self.update_genesis_file(data)
        self.fs.update_framework_config()
        return data
    
    def update_genesis_file(self, data):
        with open("deploy/conf/genesis.json", 'w', encoding='utf-8') as fout:
            fout.write(json.dumps(data, indent=4))
        return

    def test_change_consensus_nodes(self):
        consensus_nodes_obj = {}
        non_consensus_nodes_obj = {}
        for node_name, node_info in self.fs.framework_conf.items():
            if node_info.get("is_consensus") and node_info.get("is_consensus") == "yes":
                consensus_nodes_obj[node_name] = node_info
            else:
                non_consensus_nodes_obj[node_name] = node_info

        consensus_num = len(consensus_nodes_obj)
        change_num = int(consensus_num / 10)


        # Randomly select a node as transaction submission node
        host_consensus_node_name = random.choice(list(consensus_nodes_obj.keys()))

        change_consensus_nodes_obj = {} 
        remove_dest_nodes = []
        for i in range(change_num):
            # Randomly select a key
            random_node_name = random.choice(list(consensus_nodes_obj.keys()))
            # Get the value of the key and delete the key-value pair
            random_node_info = consensus_nodes_obj.pop(random_node_name)
            # reset yes to no
            random_node_info["is_consensus"] = "no"
            change_consensus_nodes_obj[random_node_name] = random_node_info
            remove_dest_nodes.append(random_node_name)
            self.logger.debug(f"change node_name:{random_node_name} from consensus to non_consensus")

        change_non_consensus_nodes_obj = {}
        add_dest_nodes = []
        for i in range(change_num):
            # Randomly select a key
            random_node_name = random.choice(list(non_consensus_nodes_obj.keys()))
            # Get the value of the key and delete the key-value pair
            random_node_info = non_consensus_nodes_obj.pop(random_node_name)
            # reset no to yes
            random_node_info["is_consensus"] = "yes"
            change_non_consensus_nodes_obj[random_node_name] = random_node_info
            add_dest_nodes.append(random_node_name)
            self.logger.debug(f"change node_name:{random_node_name} from non_consensus to consensus")

        consensus_nodes_obj.update(change_non_consensus_nodes_obj)
        non_consensus_nodes_obj.update(change_consensus_nodes_obj)

        consensus_nodes = list(consensus_nodes_obj.keys())

        xnetwork_id = 1
        add_nodes = [
            {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(add_node, "ip"),
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port": self.fs.get_framework_node_val(add_node, "port")
             } for add_node in add_dest_nodes
        ]
        remove_nodes = [
            {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(remove_node, "ip"),
             "nid": self.fs.get_framework_node_val(remove_node, "nid"),
             "port": self.fs.get_framework_node_val(remove_node, "port")
             } for remove_node in remove_dest_nodes
        ]
        change_consensus_transaction = {
            "type": "change_consensus",
            "data": {
                "xnetwork_id": xnetwork_id,
                "add_nodes": add_nodes,
                "remove_nodes": remove_nodes
            }
        }

        self.logger.debug(f"test_change_consensus_nodes host:{host_consensus_node_name}")

        transactionmsg = json.dumps(change_consensus_transaction)
        p2p_network="default"
        _, response = self.fs.p2p_network_initialize_send_transaction_msg_new(src_node=host_consensus_node_name, p2p_network=p2p_network, transactionmsg=transactionmsg)

        all_nodes = self.fs.get_all_node_names()
        self.generate_nodes(all_nodes, consensus_nodes)

        return

    
    def run(self, *args, **kwargs):
        print("args:", args)
        print("kwargs:", kwargs)
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.logger.debug(f"all nodes size:{len(all_nodes)}")

        self.test_change_consensus_nodes()
        return True
