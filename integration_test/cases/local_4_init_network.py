# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys
import json
import os

from framework.utils import multiprocessing_pool, ConfigHandler, generate_cubenet_conf
from cases.base_case import BaseCase
from framework.core import APISet


class P2PTestCase(BaseCase):
    def __init__(self):
        self.network_size = 4
        self.processes = 2
        self.start_id = 1
        self.p2p_node_server_port = 29250
        self.deploy_json_path = "./deploy.json"
        self.cetina_job_name = {"kata": "kata_p2p_node", "aliyun": "aliyun_p2p_node"}.get(os.environ.get("P2PNODE_ENV_TYPE"), "local_p2p_node")
        self.enable_deploy_json = True
        self.domain_name = "localhost.localdomain"
        self.conf_path = "./deploy/conf/cubenet.conf"
        self.ip_match_host = {
            "127.0.0.1": self.domain_name,
        }
        self.conf_path = "./deploy/conf/cubenet.conf"
        super().__init__(__name__)

    def append_host(self):
        with open("/etc/hosts", 'r') as f:
            data = f.read()
        if self.domain_name not in data:
            with open("/etc/hosts", "a") as f:
                f.write("127.0.0.1  localhost.localdomain")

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

        return data

    def test_initialize_with_content_with_auto_add_network(self, all_nodes):
        """Create p2p network using config path's corresponding content"""
        print("default init")
        print(all_nodes)
        consensus_nodes = all_nodes
        all_nodes_str = json.dumps(self.generate_nodes(all_nodes, consensus_nodes))
        print(all_nodes_str)
        monitor_conf = self.fs.get_monitor_conf()
        for node in all_nodes:
            root_config = generate_cubenet_conf(
                self.fs.framework_conf, node, self.conf_path,
                cetina_enable=monitor_conf.get("cetina_enable"),
                cetina_job_name=monitor_conf.get("cetina_job_name"),
                cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                cetina_remote_port=monitor_conf.get("cetina_remote_port"),
                max_in_degree_nodes=60, max_out_degree_nodes=50,
                worker_thread_cnt=16, handler_thread_cnt=8)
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
        time.sleep(20)
        for node in all_nodes:
            _, query_res = self.fs.p2p_network_query_network_info(node)
            print(query_res)
            for item in self.fs.get_response_val(query_res, "p2p_network_info"):
                print("neighbors:", len(item.get("neighbors")))
                if self.fs.assert_api.assert_equal(len(item.get("neighbors")), 0):
                    self.logger.warn(f"neighbors size {len(item.get('neighbors'))}")
                    return False

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.logger.debug(f"all nodes size:{len(all_nodes)}")

        self.test_initialize_with_content_with_auto_add_network(all_nodes)
        return True
