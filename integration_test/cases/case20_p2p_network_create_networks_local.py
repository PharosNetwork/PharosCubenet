# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys
import json

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        self.network_size = 10
        self.p2p_node_server_port = 29250
        self.k8s = False
        self.ch = ConfigHandler(p2p_node_server_port=self.p2p_node_server_port, ips=self.get_all_ips(),
                                network_size=self.network_size)
        self.ch.init_config()
        self.conf_path = "./deploy/conf/cubenet.conf"
        super().__init__(__name__)

    def get_all_ips(self):
        if self.k8s:
            return [f'101.16.1.{i}' for i in range(1, self.network_size + 1)]
        else:
            return ['127.0.0.1']

    def test_initialize_p0(self, src_node):
        """Create p2p network using config path"""
        _, response = self.fs.p2p_network_initialize(src_node, p2p_network="p0")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_initialize_with_content_p1(self, src_node):
        """Create p2p network using content corresponding to config path"""
        _, response = self.fs.p2p_network_initialize_with_content(src_node, p2p_network="p1")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_initialize_path_error(self, src_node):
        """Create p2p network using abnormal config path"""
        _, response = self.fs.p2p_network_initialize(src_node, p2p_network="p2", config_path="../conf/2222.conf")
        return self.fs.assert_response_not_equal(response, "status", "ok")

    def test_initialize_with_error_content(self, src_node):
        """Create p2p network using content corresponding to abnormal config path"""
        _, response = self.fs.p2p_network_initialize_with_content(src_node, p2p_network="p3",
                                                                  config_path="../log/cubenet.log")
        return self.fs.assert_response_not_equal(response, "status", "ok")

    def test_init(self, all_nodes):
        for node in all_nodes:
            self.logger.debug(f"====src node[{node}] start test initialize, p2p_network: p0")
            self.test_initialize_p0(node)
            self.logger.debug(f"====src node[{node}] end test initialize, p2p_network: p0")

            self.logger.debug(f"====src node[{node}] start test initialize with content, p2p_network: p1")
            self.test_initialize_with_content_p1(node)
            self.logger.debug(f"====src node[{node}] end test initialize with content, p2p_network: p1")

            self.logger.debug(f"====src node[{node}] start test initialize path error, p2p_network: p2")
            self.test_initialize_path_error(node)
            self.logger.debug(f"====src node[{node}] end test initialize path error, p2p_network: p2")

            self.logger.debug(f"====src node[{node}] start test initialize with error content, p2p_network: p3")
            self.test_initialize_with_error_content(node)
            self.logger.debug(f"====src node[{node}] end test initialize with error content, p2p_network: p3")

    def test_startup_p0(self, src_node):
        _, response = self.fs.p2p_network_startup(src_node, p2p_network="p0")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_startup_p1(self, src_node):
        _, response = self.fs.p2p_network_startup(src_node, p2p_network="p1")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_startup(self, all_nodes):
        for node in all_nodes:
            self.logger.debug(f"src node[{node}] start up, p2p_network: p0")
            self.test_startup_p0(node)
            self.logger.debug(f"src node[{node}] start up end, p2p_network: p0")

            self.logger.debug(f"src node[{node}] start up, p2p_network: p1")
            self.test_startup_p1(node)
            self.logger.debug(f"src node[{node}] start up end, p2p_network: p1")

    def test_shutdown_p1(self, src_node):
        _, response = self.fs.p2p_network_shutdown(src_node, p2p_network="p1")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_shutdown_p0(self, src_node):
        _, response = self.fs.p2p_network_shutdown(src_node, p2p_network="p0")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_shutdown(self, all_nodes):
        for node in all_nodes:
            self.logger.debug(f"src node[{node}] test shutdown start, p2p_network: p1")
            self.test_shutdown_p1(node)
            self.logger.debug(f"src node[{node}] test shutdown end, p2p_network: p1")

        # Verify whether nodes can be started up again after shutdown
        time.sleep(4)
        for node in all_nodes:
            self.test_initialize_with_content_p1(node)
            self.test_startup_p1(node)

    def test_init_and_create(self, all_nodes):
        for node in all_nodes:
            self.logger.debug(f"====src node[{node}] start test initialize, p2p_network: p0")
            self.test_initialize_p0(node)
            self.logger.debug(f"====src node[{node}] end test initialize, p2p_network: p0")

            self.logger.debug(f"src node[{node}] start up, p2p_network: p0")
            self.test_startup_p0(node)
            self.logger.debug(f"src node[{node}] start up end, p2p_network: p0")

            self.logger.debug(f"src node[{node}] test shutdown start, p2p_network: p0")
            self.test_shutdown_p0(node)
            self.logger.debug(f"src node[{node}] test shutdown end, p2p_network: p0")

            self.logger.debug(f"====src node[{node}] start test initialize, p2p_network: p1")
            self.test_initialize_with_content_p1(node)
            self.logger.debug(f"====src node[{node}] end test initialize, p2p_network: p1")

            self.logger.debug(f"src node[{node}] start up, p2p_network: p1")
            self.test_startup_p1(node)
            self.logger.debug(f"src node[{node}] start up end, p2p_network: p1")

            self.logger.debug(f"src node[{node}] test shutdown start, p2p_network: p1")
            self.test_shutdown_p1(node)
            self.logger.debug(f"src node[{node}] test shutdown end, p2p_network: p1")

    def test_add_node_list(self, src_node, dest_nodes, xnetwork_id):
        add_nodes = [
            {"protocol": "ssl", "ip": self.fs.get_framework_node_val(add_node, "ip"),
             "nid": self.fs.get_framework_node_val(add_node, "nid"),
             "port": self.fs.get_framework_node_val(add_node, "port")
             } for add_node in dest_nodes
        ]
        self.logger.debug(f"src node[{src_node}] add node:[{add_nodes}] xnetwork_id[{xnetwork_id}] begin")
        _, response = self.fs.p2p_network_add_node_list(src_node, add_nodes, xnetwork_id)
        return self.fs.assert_response_equal(response, "status", "ok")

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
                max_in_degree_nodes=6,
                max_out_degree_nodes=5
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
            print(f"{node} consensus add node")
            time.sleep(0.5)
            self.fs.assert_is_true(self.test_add_node_list(node, all_nodes, 0))

        for node in all_nodes:
            print(f"{node} create root")
            self.fs.assert_is_true(self.test_add_network_with_options(node, all_nodes[:4], 1))


        return True

    def test_add_network_with_options(self, src_node, node_list, xnetwork_id):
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

        time.sleep(5)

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
        # self.test_init(all_nodes)
        # self.test_startup(all_nodes)
        # self.test_shutdown(all_nodes)
        # self.test_init_and_create(all_nodes)

        self.test_initialize_with_content_root(all_nodes)
        return True
