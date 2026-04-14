# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import random
import os
import os

from multiprocessing import Pool

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase
from framework.core import APISet


def send_msg(fs, random_two):
    src_node, dest_node = random_two[0], random_two[1]
    msg_id = fs.get_msg_id_from_node(src_node)
    fs.test_unicast(msg_id, src_node, dest_node, "default")
    fs.test_broadcast(msg_id, src_node, 1)


class P2PTestCase(BaseCase):
    def __init__(self):
        self.network_size = 50
        self.processes = 2
        self.start_id = 1
        self.p2p_node_server_port = 29250
        self.bnt_name = 'kata-p2p-node-64-node'
        self.deploy_json_path = "./deploy.json"
        self.cetina_job_name = {"kata": "kata_p2p_node", "aliyun": "aliyun_p2p_node"}.get(os.environ.get("P2PNODE_ENV_TYPE"), "local_p2p_node")
        self.enable_deploy_json = True
        print(os.getcwd())

        self.ch = ConfigHandler(p2p_node_server_port=self.p2p_node_server_port, ips=self.get_all_ips(),
                                network_size=self.network_size, bnt_name=self.bnt_name)
        self.ch.init_config()
        self.ch.generate_framework_config()
        self.conf_path = "./deploy/conf/cubenet.conf"
        self.consensus_nodes = ['node0', 'node2', 'node3', 'node1']
        super().__init__(__name__)

    def get_all_ips(self):
        if self.enable_deploy_json:
            with open(self.deploy_json_path, 'r') as f:
                data = json.load(f)
            return data.get("servers").get("ips")
        return [f'101.16.1.{i}' for i in range(self.start_id, self.start_id + self.network_size + 1)]

    def generate_nodes(self, all_nodes, consensus_nodes):
        add_nodes = [
            {"protocol": "noise_tcp",
             "ip": self.fs.get_framework_node_val(add_node, "ip") if not self.bnt_name
             else self.ch.ip_match[self.fs.get_framework_node_val(add_node, "ip")].get("svc_ip"),
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port": self.ch.get_p2p_port(add_node) if not self.bnt_name
             else self.ch.ip_match[self.fs.get_framework_node_val(add_node, "ip")].get("first_tcp_port")
             } for add_node in all_nodes if add_node in consensus_nodes
        ]
        with open("./deploy/conf/genesis.json", 'r', encoding='utf-8') as f:
            data = json.load(f)

        data["state_info"]["current_state"]["consensus_nodes"] = add_nodes
        data["state_info"]["history_state"]["0"]["consensus_nodes"] = add_nodes
        return data

    def test_initialize_with_content_with_auto_add_network(self, all_nodes):
        """Create p2p network using content corresponding to config path"""
        print("default init")
        all_nodes_str = json.dumps(self.generate_nodes(all_nodes, self.consensus_nodes))
        print(all_nodes_str)
        monitor_conf = self.fs.get_monitor_conf()
        for node in all_nodes:
            root_config = self.ch.generate_cubenet_conf(
                node, self.conf_path,
                cetina_enable=monitor_conf.get("cetina_enable"),
                cetina_job_name=monitor_conf.get("cetina_job_name"),
                cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                cetina_remote_port=monitor_conf.get("cetina_remote_port"),
                max_in_degree_nodes=80 if node in self.consensus_nodes else 50,
                max_out_degree_nodes=80 if node in self.consensus_nodes else 50,
                worker_thread_cnt=16 if node in self.consensus_nodes else 8,
                handler_thread_cnt=8 if node in self.consensus_nodes else 4
            )
            host = self.fs.get_node_host(node)
            print(host)
            _, response = self.fs.p2p_network_initialize_with_content_like_chain(node, p2p_network="default",
                                                                                  node_str=all_nodes_str,
                                                                                  config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("default start")
        for node in all_nodes:
            print(f"{node} start")
            is_consensus = 0 if node in self.consensus_nodes else 1
            _, response = self.fs.p2p_network_startup_like_chain(node, p2p_network="default",
                                                                  is_consensus=is_consensus)
            self.fs.assert_response_equal(response, "status", "ok")

    def run(self, *args, **kwargs):
        print("args:", args)
        print("kwargs:", kwargs)
        if not args:
            self.logger.debug(f"input input start node index and end index")
            return False
        if len(args) != 2:
            self.logger.debug(f"only input  start node index and end index")
            return False
        start_index, end_index = int(args[0]), int(args[1])
        self.logger.debug(f"start_index[{start_index}], end_index[{end_index}]")

        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.logger.debug(f"all nodes size:{len(all_nodes)}")

        self.test_initialize_with_content_with_auto_add_network(all_nodes[start_index:end_index+1])
        return True
