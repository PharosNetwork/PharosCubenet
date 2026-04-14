# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import os
import random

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
        self.network_size = 1000
        self.processes = 2
        self.restart_node_list = []
        self.start_id = 1
        self.p2p_node_server_port = 29250
        self.bnt_name = 'kata-p2p-node-64-node'
        self.deploy_json_path = "./deploy.json"
        self.cetina_job_name = {"kata": "kata_p2p_node", "aliyun": "aliyun_p2p_node"}.get(os.environ.get("P2PNODE_ENV_TYPE"), "local_p2p_node")
        self.enable_deploy_json = True
        self.ch = ConfigHandler(p2p_node_server_port=self.p2p_node_server_port, ips=self.get_all_ips(),
                                network_size=self.network_size, bnt_name=self.bnt_name)
        self.ch.init_config()
        self.ch.generate_framework_config()
        self.conf_path = "./deploy/conf/cubenet.conf"
        super().__init__(__name__)

    def get_all_ips(self):
        if self.enable_deploy_json:
            with open(self.deploy_json_path, 'r') as f:
                data = json.load(f)
            return data.get("servers").get("ips")
        return [f'101.16.1.{i}' for i in range(self.start_id, self.start_id + self.network_size + 1)]


    def generate_nodes(self, all_nodes):
        add_nodes = [
            {"protocol": "noise_tcp",
             "ip": self.fs.get_framework_node_val(add_node, "ip") if not self.bnt_name
             else self.ch.ip_match[self.fs.get_framework_node_val(add_node, "ip")].get("svc_ip"),
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port": self.ch.get_p2p_port(add_node) if not self.bnt_name
             else self.ch.ip_match[self.fs.get_framework_node_val(add_node, "ip")].get("first_tcp_port")
             } for add_node in all_nodes
        ]
        return add_nodes

    def test_initialize_with_content_with_auto_add_network(self, all_nodes):
        """Create p2p network using content corresponding to config path"""
        print("default init")
        consensus_nodes = ['node0', 'node2', 'node3', 'node1']
        non_consensus_nodes = [f'node{i}' for i in range(4, 1001)]
        random_nodes = random.sample(non_consensus_nodes, 2)
        all_nodes_str = json.dumps({"add_nodes": self.generate_nodes(all_nodes)})

        if self.restart_node_list:
            target_list = self.restart_node_list
        else:
            target_list = all_nodes
        monitor_conf = self.fs.get_monitor_conf()
        for node in target_list:

            root_config = self.ch.generate_cubenet_conf(
                node, self.conf_path,
                cetina_enable=True if (node in random_nodes or node in ["node0", "node1"]) else False,
                cetina_job_name=monitor_conf.get("cetina_job_name"),
                cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                cetina_remote_port=monitor_conf.get("cetina_remote_port"),
                max_in_degree_nodes=1250 if node in consensus_nodes else 20,
                max_out_degree_nodes=10 if node in consensus_nodes else 20,
                worker_thread_cnt=16,
                inner_worker_thread_cnt=64 if node in consensus_nodes else 8,
                handler_thread_cnt=8,
                find_node_policy= 0 if node in consensus_nodes else 2,
                public_address=True
            )
            _, response = self.fs.p2p_network_initialize_with_content(node, p2p_network="default",
                                                                      node_str=all_nodes_str,
                                                                      config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("default start")
        for node in target_list:
            print(f"{node} start")
            is_consensus = 0 if node in consensus_nodes else 1
            _, response = self.fs.p2p_network_startup(node, p2p_network="default", is_consensus=is_consensus)
            self.fs.assert_response_equal(response, "status", "ok")

    @staticmethod
    def add_nodes(src_node, all_nodes, logger, ch, bnt_name):
        print(f"{src_node}-root add node")
        fs = APISet()

        add_nodes = [
            {"protocol": "noise_tcp",
             "ip": fs.get_framework_node_val(add_node, "ip") if not bnt_name
             else ch.ip_match[fs.get_framework_node_val(add_node, "ip")].get("svc_ip"),
             "nid": fs.get_framework_node_val(add_node, "nid"),
             "port": fs.get_framework_node_val(add_node, "port") if not bnt_name
             else ch.ip_match[fs.get_framework_node_val(add_node, "ip")].get("first_tcp_port")
             } for add_node in all_nodes
        ]
        logger.debug(f"src node[{src_node}] add node:[{add_nodes}] xnetwork_id[{xnetwork_id}] begin")
        _, response = fs.p2p_network_add_node_list(src_node, add_nodes, 0)
        fs.assert_response_equal(response, "status", "ok")


    def test_unicast(self, msg_id, src_node, dest_node, p2p_network):
        _, response = self.fs.p2p_network_send_unicast(msg_id, dest_node, src_node, p2p_network=p2p_network)
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_broadcast(self, msg_id, src_node, send_times):
        _, response = self.fs.p2p_network_send_broadcast(src_node, msg_id, send_times=send_times)
        return self.fs.assert_response_equal(response, "status", "ok")


    def test_send_msg(self, all_nodes):
        with Pool(processes=4) as pool:
            results = [pool.apply_async(send_msg, args=(self, random.sample(all_nodes, 2))) for _ in range(100000)]
            outputs = [result.get() for result in results]
            print("Results:", outputs)


    def send_msg_circle(self, all_nodes):
        for src_node in all_nodes:
            for dst_node in all_nodes:
                self.logger.debug(f"src node[{src_node}] send msg to [{dst_node}]")
                self.fs.p2p_network_send_msg_circle(msg_id=1, dest_node=dst_node, src_node=src_node)
        return True

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.logger.debug(f"all nodes size:{len(all_nodes)}")

        self.test_initialize_with_content_with_auto_add_network(all_nodes)
        # time.sleep(60)
        # self.test_send_msg(all_nodes)
        return True

