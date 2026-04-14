# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import random
import os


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

    
    def test_initialize_with_content_with_auto_add_network(self, all_nodes, consensus_num, start_node):
        """Create p2p network using config path's corresponding content"""
        print("default init")
        consensus_nodes = [f'node{i}' for i in range(consensus_num)]
        genesis_consensus_str = json.dumps(self.generate_nodes(all_nodes, consensus_nodes))
        host = self.fs.get_node_host("node0")
        print(host)
        monitor_conf = self.fs.get_monitor_conf()
        for node in all_nodes:
            if start_node != "all":
                if node != start_node:
                    print(f"{node} skip, start_node:{start_node}")
                    continue
            root_config = generate_cubenet_conf(
                self.fs.framework_conf,
                node, self.conf_path,
                cetina_enable=monitor_conf.get("cetina_enable"),
                cetina_job_name=monitor_conf.get("cetina_job_name"),
                cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                cetina_remote_port=monitor_conf.get("cetina_remote_port"),
                max_in_degree_nodes=800 if node in consensus_nodes else 800,
                max_out_degree_nodes=800 if node in consensus_nodes else 800,
                worker_thread_cnt=16 if node in consensus_nodes else 8,
                handler_thread_cnt=8 if node in consensus_nodes else 4,
                max_hop_num=200
            )
            host = self.fs.get_node_host(node)
            print(host)

            _, response = self.fs.p2p_network_initialize_with_content_like_chain(node, p2p_network="default",
                                                                                  node_str=genesis_consensus_str,
                                                                                  config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("default start")
        for node in all_nodes:
            if start_node != "all":
                if node != start_node:
                    continue
            print(f"{node} start")
            is_consensus = 0 if node in consensus_nodes else 1
            _, response = self.fs.p2p_network_startup_like_chain(node, p2p_network="default",
                                                                  is_consensus=is_consensus)
            self.fs.assert_response_equal(response, "status", "ok")
            if node == "node0":
                time.sleep(10)

    def run(self, *args, **kwargs):
        print("args:", args)
        print("kwargs:", kwargs)
        if len(args) == 0:
            self.logger.warn(f"args is empty! ")
            return False
        if len(args) == 2:
            start_node = args[1]
        else:
            start_node = "all"
        consensus_num = int(args[0])
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.logger.debug(f"all nodes size:{len(all_nodes)}")

        self.test_initialize_with_content_with_auto_add_network(all_nodes, consensus_num, start_node)
        return True
