# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import json
import random
import os

from multiprocessing import Pool

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase
from framework.core import APISet


class P2PTestCase(BaseCase):
    def __init__(self):
        self.network_size = 50
        self.network_id = 0
        self.node_start_index = 40
        self.base_consensus_nodes_nums = 7
        self.consensus_nodes_nums = 5
        self.non_consensus_nodes_nums = 5
        self.p2p_node_server_port = 29250
        self.bnt_name = 'kata-p2p-node-50-node'
        self.deploy_json_path = "./deploy.json"
        self.cetina_job_name = {"kata": "kata_p2p_node", "aliyun": "aliyun_p2p_node"}.get(os.environ.get("P2PNODE_ENV_TYPE"), "local_p2p_node")
        self.conf_path = "./deploy/conf/cubenet.conf"
        self.ch = ConfigHandler(p2p_node_server_port=self.p2p_node_server_port, ips=self.get_all_ips(),
                                network_size=self.network_size, bnt_name=self.bnt_name)
        self.ch.init_config()
        self.ch.generate_framework_config()
        super().__init__(__name__)

    def get_all_ips(self):
        with open(self.deploy_json_path, 'r') as f:
            data = json.load(f)
        return data.get("servers").get("ips")

    def create_non_consensus_nodes(self, all_nodes):
        for node in all_nodes[self.node_start_index: self.node_start_index + self.non_consensus_nodes_nums]:
            self.logger.debug(f"src node[{node}] start initialize")
            _, response = self.fs.p2p_network_initialize(node, "default", "../conf/p2p.conf", self.network_id)
            status = self.fs.assert_response_equal(response, "status", "ok")
            self.logger.debug(f"src node[{node}] end initialize")
            if not status:
                return False
        for node in all_nodes[self.node_start_index: self.node_start_index + self.non_consensus_nodes_nums]:
            self.logger.debug(f"src node[{node}] startup")
            _, response = self.fs.p2p_network_startup(node)
            status = self.fs.assert_response_equal(response, "status", "ok")
            self.logger.debug(f"src node[{node}] end startup")
            if not status:
                return False
        root_xnetwork_id = 0
        for node in all_nodes[self.node_start_index: self.node_start_index + self.non_consensus_nodes_nums]:
            add_nodes = [
                {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(add_node, "ip"),
                 "nid": self.fs.get_framework_node_val(add_node, "nid"),
                 "port": self.fs.get_framework_node_val(add_node, "port")
                 } for add_node in [f'node{i}' for i in random(1, self.base_consensus_nodes_nums + 1)]
            ]
            self.logger.debug(f"src node[{node}] add node:[{add_nodes}] xnetwork_id[{root_xnetwork_id}] begin")
            _, response = self.fs.p2p_network_add_node_list(node, add_nodes, root_xnetwork_id)
            status = self.fs.assert_response_equal(response, "status", "ok")
            if not status:
                return False

    def create_consensus_nodes(self, all_nodes):
        for node in all_nodes[self.node_start_index + self.non_consensus_nodes_nums: self.node_start_index + self.non_consensus_nodes_nums + self.consensus_nodes_nums]:
            self.logger.debug(f"src node[{node}] start initialize")
            _, response = self.fs.p2p_network_initialize(node, "default", "../conf/p2p.conf", self.network_id)
            status = self.fs.assert_response_equal(response, "status", "ok")
            self.logger.debug(f"src node[{node}] end initialize")
            if not status:
                return False
        for node in all_nodes[self.node_start_index + self.non_consensus_nodes_nums: self.node_start_index + self.non_consensus_nodes_nums + self.consensus_nodes_nums]:
            self.logger.debug(f"src node[{node}] startup")
            _, response = self.fs.p2p_network_startup(node)
            status = self.fs.assert_response_equal(response, "status", "ok")
            self.logger.debug(f"src node[{node}] end startup")
            if not status:
                return False
        root_xnetwork_id = 0
        for node in all_nodes[self.node_start_index + self.non_consensus_nodes_nums: self.node_start_index + self.non_consensus_nodes_nums + self.consensus_nodes_nums]:
            add_nodes = [
                {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(add_node, "ip"),
                 "nid": self.fs.get_framework_node_val(add_node, "nid"),
                 "port": self.fs.get_framework_node_val(add_node, "port")
                 } for add_node in [f'node{i}' for i in random(1, self.base_consensus_nodes_nums + 1)]
            ]
            self.logger.debug(f"src node[{node}] add node:[{add_nodes}] xnetwork_id[{root_xnetwork_id}] begin")
            _, response = self.fs.p2p_network_add_node_list(node, add_nodes, root_xnetwork_id)
            status = self.fs.assert_response_equal(response, "status", "ok")
            if not status:
                return False

        consensus_xnetwork_id = 1
        seeds = [
            {"protocol": "noise_tcp", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in [f'node{i}' for i in random(1, self.base_consensus_nodes_nums + 1)]
        ]
        for node in all_nodes[self.node_start_index + self.non_consensus_nodes_nums: self.node_start_index + self.non_consensus_nodes_nums + self.consensus_nodes_nums]:
            subnet_work_routing_options = {
                "p2p_mesh_type": "partial",
                "max_in_degree_nodes": 80,
                "max_out_degree_nodes": 80
            }
            self.logger.debug(f"src node[{node}] add network begin: xnetwork_id:{consensus_xnetwork_id}, seeds:{seeds}")
            _, response = self.fs.p2p_network_add_network_with_option(
                node, seeds, subnet_work_routing_options, consensus_xnetwork_id)
            self.logger.debug(f"src node[{node}] add network end: xnetwork_id:{consensus_xnetwork_id}")
            status = self.fs.assert_response_equal(response, "status", "ok")
            if not status:
                return False


def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.logger.debug(f"all nodes size:{len(all_nodes)}")

        self.create_non_consensus_nodes(all_nodes)
        self.create_consensus_nodes(all_nodes)
        return True
