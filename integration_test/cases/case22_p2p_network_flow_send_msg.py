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


def send_msg(fs, random_two):
    src_node, dest_node = random_two[0], random_two[1]
    msg_id = fs.get_msg_id_from_node(src_node)
    print(src_node, dest_node, msg_id)

    fs.p2p_network_send_unicast(msg_id, dest_node, src_node, p2p_network="default")
    fs.p2p_network_send_broadcast(src_node, msg_id, send_times=1)

def execute_task(worker_args):
    fs, all_nodes = worker_args
    random_two = random.sample(all_nodes, 2)
    src_node, dest_node = random_two[0], random_two[1]
    msg_id = fs.get_msg_id_from_node(src_node)
    print(f"Processing: src_node={src_node}, dest_node={dest_node}, msg_id={msg_id}")
    fs.p2p_network_send_unicast(msg_id, dest_node, src_node, p2p_network="default")
    fs.p2p_network_send_broadcast(src_node, msg_id, send_times=1)
    return f"{src_node} -> {dest_node} processed successfully"


class P2PTestCase(BaseCase):
    def __init__(self):
        self.network_size = 64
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


    def test_unicast(self, msg_id, src_node, dest_node, p2p_network):
        unit_pg_size = 1048576
        package_size_list = [1*unit_pg_size, 3*unit_pg_size, 5*unit_pg_size, 7*unit_pg_size]
        random_one = random.sample(package_size_list, 1)
        _, response = self.fs.p2p_network_send_unicast(msg_id, dest_node, src_node, p2p_network=p2p_network, package_size=random_one)
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_broadcast(self, msg_id, src_node, send_times):
        unit_pg_size = 1048576
        package_size_list = [1*unit_pg_size, 3*unit_pg_size, 5*unit_pg_size, 7*unit_pg_size]
        random_one = random.sample(package_size_list, 1)
        _, response = self.fs.p2p_network_send_broadcast(src_node, msg_id, send_times=1, package_size=random_one)
        return self.fs.assert_response_equal(response, "status", "ok")


    def test_send_msg(self, all_nodes):
        # random_two = random.sample(all_nodes, 2)
        # src_node, dest_node = random_two[0], random_two[1]
        # msg_id = self.fs.get_msg_id_from_node(src_node)
        # print(src_node, dest_node, msg_id)
        # self.test_unicast(msg_id, src_node, dest_node, "default")
        # self.test_broadcast(msg_id, src_node, 1)
        with Pool(processes=4) as pool:
            tasks = [(self.fs, random.sample(all_nodes, 2)) for _ in range(1000000)]
            results = pool.map(execute_task, tasks)
            print("Results:", results)

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        self.test_send_msg(all_nodes)
        return True

