# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import os

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase
from framework.core import APISet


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
        all_nodes_str = json.dumps({"add_nodes": self.generate_nodes(all_nodes)})
        monitor_conf = self.fs.get_monitor_conf()
        for node in all_nodes:
            root_config = self.ch.generate_cubenet_conf(
                node, self.conf_path,
                cetina_enable=monitor_conf.get("cetina_enable"),
                cetina_job_name=monitor_conf.get("cetina_job_name"),
                cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                cetina_remote_port=monitor_conf.get("cetina_remote_port"),
                max_in_degree_nodes=60,
                max_out_degree_nodes=50,
                worker_thread_cnt=16,
                handler_thread_cnt=8
            )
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



    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.logger.debug(f"all nodes size:{len(all_nodes)}")

        self.test_initialize_with_content_with_auto_add_network(all_nodes)
        return True