# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import random
import os

from framework.utils import multiprocessing_pool, generate_cubenet_conf
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        self.bnt_name = 'kata-p2p-node-64-node'
        self.cetina_job_name = {"kata": "kata_p2p_node", "aliyun": "aliyun_p2p_node"}.get(os.environ.get("P2PNODE_ENV_TYPE"), "local_p2p_node")
        self.conf_path = "./deploy/conf/cubenet.conf"
        super().__init__(__name__)

    def generate_nodes(self, all_nodes, consensus_nodes):
        add_nodes = [
            {"protocol": "noise_tcp",
             "ip": self.fs.framework_conf.get(add_node).get('ip'),
             "nid": self.fs.framework_conf.get(add_node).get('nid'),
             "port": self.fs.framework_conf.get(add_node).get('port')
             } for add_node in all_nodes if add_node in consensus_nodes
        ]
        with open("deploy/conf/genesis.json", 'r', encoding='utf-8') as f:
            data = json.load(f)

        data["state_info"]["current_state"]["consensus_nodes"] = add_nodes
        data["state_info"]["history_state"]["0"]["consensus_nodes"] = add_nodes
        return data

    def test_initialize_with_content_with_auto_add_network(self, all_nodes, start_nodes):
        """Create p2p network using config path's corresponding content"""
        print("default init")
        consensus_nodes = ['node0', 'node2', 'node3', 'node1']
        all_nodes_str = json.dumps(self.generate_nodes(all_nodes, consensus_nodes))
        monitor_conf = self.fs.get_monitor_conf()
        for node in start_nodes:
            root_config = generate_cubenet_conf(
                self.fs.framework_conf,
                node, self.conf_path,
                cetina_enable=monitor_conf.get("cetina_enable"),
                cetina_job_name=monitor_conf.get("cetina_job_name"),
                cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                cetina_remote_port=monitor_conf.get("cetina_remote_port"),
                max_in_degree_nodes=80 if node in consensus_nodes else 50,
                max_out_degree_nodes=80 if node in consensus_nodes else 50,
                worker_thread_cnt=16 if node in consensus_nodes else 8,
                handler_thread_cnt=8 if node in consensus_nodes else 4
            )
            host = self.fs.get_node_host(node)
            print(host)
            _, response = self.fs.p2p_network_initialize_with_content_like_chain(node, p2p_network="default",
                                                                                  node_str=all_nodes_str,
                                                                                  config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("default start")
        for node in start_nodes:
            print(f"{node} start")
            is_consensus = 0 if node in consensus_nodes else 1
            _, response = self.fs.p2p_network_startup_like_chain(node, p2p_network="default",
                                                                  is_consensus=is_consensus)
            self.fs.assert_response_equal(response, "status", "ok")

    def while_run(self, nodes):
        while True:
            random_node = random.choice([f"node{i}" for i in range(50, 59)])
            print(f"random_node: {random_node}")
            _, response = self.fs.p2p_network_initialize_get_is_init(src_node=random_node, p2p_network='default')
            print(f"random_node: {random_node}, is init: ", self.fs.get_response_val(response, "info"))
            if self.fs.get_response_val(response, "info") == "1":
                time.sleep(20)
                continue

            print(f"random_node: {random_node}, start init: ")
            self.test_initialize_with_content_with_auto_add_network(nodes, [random_node])
            break

    def run(self, *args, **kwargs):
        print("args:", args)
        print("kwargs:", kwargs)
        if len(args) == 0:
            print("please input start nodes")
            return False
        start_nodes = args[0].split(',')
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return False
        self.logger.debug(f"all nodes size:{len(start_nodes)}")

        # self.while_run(all_nodes)
        self.test_initialize_with_content_with_auto_add_network(all_nodes, start_nodes)
        return True
