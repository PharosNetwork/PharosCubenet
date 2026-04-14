# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import json
import time
import random
import os
from cases.base_case import BaseCase
from framework.utils import generate_cubenet_conf
class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)
        self.conf_path = "./deploy/conf/cubenet.conf"
        self.deploy_path = "./deploy/conf/framework.conf"
        self.cetina_job_name = {"kata": "kata_p2p_node", "aliyun": "aliyun_p2p_node"}.get(os.environ.get("P2PNODE_ENV_TYPE"), "local_p2p_node")
        print(self.fs.framework_conf)
    def generate_nodes(self, all_nodes):
        add_nodes = [
            {"protocol": "noise_tcp",
             "ip": "127.0.0.1",
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port":  self.fs.get_framework_node_val(add_node, "port")
             } for add_node in all_nodes
        ]
        return add_nodes
    def test_initialize_with_content_with_auto_add_network(self):
        """Create p2p network using content corresponding to config path"""
        print("default init")
        all_nodes = self.fs.get_all_node_names()
        all_nodes_str = json.dumps({"add_nodes": self.generate_nodes(all_nodes)})
        print("all_nodes_str:", all_nodes_str)
        monitor_conf = self.fs.get_monitor_conf()
        for node in all_nodes:
            print(node)
            root_config = generate_cubenet_conf(
                node, self.conf_path, self.fs.framework_conf, [],
                cetina_enable=monitor_conf.get("cetina_enable"),
                cetina_job_name=monitor_conf.get("cetina_job_name"),
                cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                cetina_remote_port=monitor_conf.get("cetina_remote_port"),
                max_in_degree_nodes=80,
                max_out_degree_nodes=80,
                worker_thread_cnt=16,
                handler_thread_cnt=8
            )
            print(root_config)
            _, response = self.fs.p2p_network_initialize_with_content(node, p2p_network="default",
                                                                      node_str=all_nodes_str,
                                                                      config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("default start")
        for node in all_nodes:
            print(f"{node} start")
            _, response = self.fs.p2p_network_startup(node, p2p_network="default")
            self.fs.assert_response_equal(response, "status", "ok")
        return True
    def send_msg_circle(self):
        all_nodes = self.fs.get_all_node_names()
        for src_node in all_nodes:
            for dst_node in all_nodes:
                self.logger.debug(f"src node[{src_node}] send msg to [{dst_node}]")
                self.fs.p2p_network_send_msg_circle(msg_id=1, dest_node=dst_node, src_node=src_node)
        return True
    def test_initialize(self, network_id = 0):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        for node in all_nodes:
            self.logger.debug(f"src node[{node}] start initialize")
            _, response = self.fs.p2p_network_initialize(node, "default", "../conf/p2p.conf", network_id)
            status = self.fs.assert_response_equal(response, "status", "ok")
            self.logger.debug(f"src node[{node}] end initialize")
            if not status:
                return False
        return True
    def test_startup(self):
        for node in self.fs.get_all_node_names():
            self.logger.debug(f"src node[{node}] start up")
            _, status = self.fs.p2p_network_startup(node)
            if not status:
                self.logger.debug(f"src node[{node}] start up failed")
                return False
            self.logger.debug(f"src node[{node}] start up end")
        return True
    def generate_random_u64(self):
        # The range of uint64_t is 0 to 2^64 - 1
        min_val = 0
        max_val = 2**64 - 1
        # Generate a random 64-bit unsigned integer
        u64 = random.randint(min_val, max_val)
        return u64
    def run(self, *args, **kwargs):
        status4 = self.test_initialize(network_id = self.generate_random_u64())
        if status4:
            print("run case test_initialize with network_id = random_u64 ok")
        else:
            print("run case test_initialize with network_id = random_u64 failed")
        time.sleep(20)
        self.test_startup()
        time.sleep(20)
        self.send_msg_circle()
        return True