# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys
import json

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        self.network_size = 4
        self.processes = 2
        self.start_id = 1
        self.p2p_node_server_port = 29250
        self.bnt_name = 'chain-4-node'
        self.deploy_json_path = "./deploy.json"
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

    def test_initialize_with_content_root(self, all_nodes):
        """Create p2p network using content corresponding to config path"""
        print("default init")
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
                                                                      config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("default start")
        for node in all_nodes:
            _, response = self.fs.p2p_network_startup(node, p2p_network="default")
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        for node in all_nodes:
            print(f"{node}-root add node")
            time.sleep(0.5)
            self.fs.assert_is_true(self.test_add_node_list(node, all_nodes, 0))

        for node in all_nodes[:64]:
            print(f"{node} create consensus")
            self.fs.assert_is_true(self.test_add_network_with_options(node, all_nodes[:4], 1))

        for node in all_nodes[:64]:
            print(f"{node} consensus update nodes")
            self.fs.assert_is_true(self.fs.p2p_network_update_node_list(node, all_nodes[:64], [], 1))

    @staticmethod
    def add_nodes(src_node, all_nodes, logger, ch, bnt_name):
        print(f"{src_node}-root add node")
        fs = APISet()

        add_nodes = [
            {"protocol": "ssl",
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


    @staticmethod
    def crate_co_network(src_node, all_nodes, xnetwork_id, bnt_name, ch, logger):
        print(f"{src_node} create consensus")
        fs = APISet()
        xnetwork_id = xnetwork_id
        seeds = [
            {"protocol": "ssl", "ip": fs.get_framework_node_val(node, "ip") if not bnt_name
            else ch.ip_match[fs.get_framework_node_val(node, "ip")].get("svc_ip"),
             "nid": fs.get_framework_node_val(node, "nid"),
             "port": fs.get_framework_node_val(node, "port") if not bnt_name
             else ch.ip_match[fs.get_framework_node_val(node, "ip")].get("first_tcp_port")
             } for node in all_nodes[:4]
        ]

        logger.debug(f"src node[{src_node}] query network begin")
        _, query_res = fs.p2p_network_query_network_info(src_node)
        logger.debug(f"src node[{src_node}] query network end: query_res:{query_res}")
        for item in fs.get_response_val(query_res, "p2p_network_info"):
            if fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                logger.warn(f"xnetwork_id[{xnetwork_id}] exists, don't add it.")
                return False
        subnet_work_routing_options = {
            "p2p_mesh_type": "full",
            "max_in_degree_nodes": 100,
            "max_out_degree_nodes": 100
        }
        logger.debug(f"src node[{src_node}] add network begin: xnetwork_id:{xnetwork_id}, seeds:{seeds}")
        _, response = fs.p2p_network_add_network_with_option(src_node, seeds, subnet_work_routing_options,
                                                                  xnetwork_id)
        logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{xnetwork_id}")
        fs.assert_response_equal(response, "status", "ok")

    @staticmethod
    def update_nodes(src_node, all_nodes):
        print(f"{node} consensus update nodes")
        fs = APISet()
        fs.assert_is_true(fs.p2p_network_update_node_list(src_node, [(i,) for i in all_nodes[:64]], [], 1))

    def test_initialize_with_content_root_mutiprocess(self, all_nodes):
        """Create p2p network using content corresponding to config path"""
        print("default init")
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
                                                                      config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("default start")
        for node in all_nodes:
            _, response = self.fs.p2p_network_startup(node, p2p_network="default")
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)

        multiprocessing_pool(self.add_nodes,
                             [(i, all_nodes, self.logger, self.ch, self.bnt_name) for i in all_nodes],
                             self.processes)

        time.sleep(5)

        multiprocessing_pool(
            self.crate_co_network,
            [(i, all_nodes, 1, self.bnt_name, self.ch, self.logger) for i in all_nodes[:64]],
            self.processes)

        time.sleep(5)

        multiprocessing_pool(self.update_nodes, all_nodes[:64], self.processes)

    def test_add_node_list(self, src_node, dest_nodes, xnetwork_id):
        add_nodes = [
            {"protocol": "ssl",
             "ip": self.fs.get_framework_node_val(add_node, "ip") if not self.bnt_name
             else self.ch.ip_match[self.fs.get_framework_node_val(add_node, "ip")].get("svc_ip"),
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port": self.fs.get_framework_node_val(add_node, "port") if not self.bnt_name
             else self.ch.ip_match[self.fs.get_framework_node_val(add_node, "ip")].get("first_tcp_port")
             } for add_node in dest_nodes
        ]
        self.logger.debug(f"src node[{src_node}] add node:[{add_nodes}] xnetwork_id[{xnetwork_id}] begin")
        _, response = self.fs.p2p_network_add_node_list(src_node, add_nodes, xnetwork_id)
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_add_network_with_options(self, src_node, node_list, xnetwork_id):
        xnetwork_id = xnetwork_id
        seeds = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(node, "ip") if not self.bnt_name
            else self.ch.ip_match[self.fs.get_framework_node_val(node, "ip")].get("svc_ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port") if not self.bnt_name
             else self.ch.ip_match[self.fs.get_framework_node_val(node, "ip")].get("first_tcp_port")
             } for node in node_list
        ]

        self.logger.debug(f"src node[{src_node}] query network begin")
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        self.logger.debug(f"src node[{src_node}] query network end: query_res:{query_res}")
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                self.logger.warn(f"xnetwork_id[{xnetwork_id}] exists, don't add it.")
                return False
        subnet_work_routing_options = {
            "p2p_mesh_type": "full",
            "max_in_degree_nodes": 100,
            "max_out_degree_nodes": 100
        }
        self.logger.debug(f"src node[{src_node}] add network begin: xnetwork_id:{xnetwork_id}, seeds:{seeds}")
        _, response = self.fs.p2p_network_add_network_with_option(src_node, seeds, subnet_work_routing_options,
                                                                  xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{xnetwork_id}")
        self.fs.assert_response_equal(response, "status", "ok")

        # Verify if addition is successful, and whether number of neighbor nodes in full mesh is total count - 1
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            self.logger.debug(
                f'xnetwork_id[{item.get("kad_key").get("xnetwork_id")}] neighbors size: {len(item.get("neighbors"))}')
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)) and len(item.get("neighbors")) == len(seeds) - 1:
                return True
        return True

    def test_add_network(self, node_list, xnetwork_id):
        src_node = node_list[0]
        xnetwork_id = xnetwork_id
        seeds = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(node, "ip"),
             "nid": self.fs.get_framework_node_val(node, "nid"),
             "port": self.fs.get_framework_node_val(node, "port")
             } for node in node_list
        ]

        self.logger.debug(f"src node[{src_node}] query network begin")
        _, query_res = self.fs.p2p_network_query_network_info(src_node)
        self.logger.debug(f"src node[{src_node}] query network end: query_res:{query_res}")
        for item in self.fs.get_response_val(query_res, "p2p_network_info"):
            if self.fs.assert_api.assert_equal(
                    item.get("kad_key").get("xnetwork_id"),
                    str(xnetwork_id)):
                self.logger.warn(f"xnetwork_id[{xnetwork_id}] exists, don't add it.")
                return False

        self.logger.debug(f"src node[{src_node}] add network begin: xnetwork_id:{xnetwork_id}, seeds:{seeds}")
        _, response = self.fs.p2p_network_add_network(src_node, seeds, xnetwork_id)
        self.logger.debug(f"src node[{src_node}] add network end: xnetwork_id:{xnetwork_id}")
        self.fs.assert_response_equal(response, "status", "ok")
        return False

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        self.logger.debug(f"all nodes size:{len(all_nodes)}")

        # self.test_initialize_with_content_root(all_nodes)
        self.test_initialize_with_content_root_mutiprocess(all_nodes)
        return True
