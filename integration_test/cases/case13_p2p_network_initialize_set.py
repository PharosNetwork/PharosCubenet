# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import sys
import json

from framework.utils import multiprocessing_pool, ConfigHandler
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)
        self.ch = None
        self.conf_path = "./deploy/conf/cubenet.conf"
        
    def generate_config(self):
        da = ConfigHandler(deploy_config='deploy.json')
        da.init_config()
        print(da.generate_cubenet_conf("node2", "cubenet.conf"))

    def test_initialize_p0(self, src_node):
        """Create p2p network using config path"""
        _, response = self.fs.p2p_network_initialize(src_node, p2p_network="p0")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_initialize_with_content_p1(self, src_node):
        """Create p2p network using config path's corresponding content"""
        _, response = self.fs.p2p_network_initialize_with_content(src_node, p2p_network="p1")
        return self.fs.assert_response_equal(response, "status", "ok")

    def test_initialize_path_error(self, src_node):
        """Create p2p network using abnormal config path"""
        _, response = self.fs.p2p_network_initialize(src_node, p2p_network="p2", config_path="../conf/2222.conf")
        return self.fs.assert_response_not_equal(response, "status", "ok")

    def test_initialize_with_error_content(self, src_node):
        """Create p2p network using abnormal config path's corresponding content"""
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

        # Verify if it can be started again after shutdown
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

    def test_initialize_with_content_root(self, all_nodes):
        """Create p2p network using config path's corresponding content"""
        print("init consensus")
        monitor_conf = self.fs.get_monitor_conf()
        for node in all_nodes:
            root_config = self.ch.generate_cubenet_conf(node,
                                                        self.conf_path, mesh="full",
                                                        cetina_enable=monitor_conf.get("cetina_enable"),
                                                        cetina_job_name=monitor_conf.get("cetina_job_name"),
                                                        cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                                                        cetina_remote_port=monitor_conf.get("cetina_remote_port"))
            _, response = self.fs.p2p_network_initialize_with_content(node, p2p_network="consensus",
                                                                      config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("start consensus")
        for node in all_nodes:
            _, response = self.fs.p2p_network_startup(node, p2p_network="consensus")
            self.fs.assert_response_equal(response, "status", "ok")

        time.sleep(10)
        monitor_conf = self.fs.get_monitor_conf()
        print("init root")
        for node in all_nodes:
            root_config = self.ch.generate_cubenet_conf(
                node, self.conf_path, is_change_port=True,
                cetina_enable=monitor_conf.get("cetina_enable"),
                cetina_job_name=monitor_conf.get("cetina_job_name"),
                cetina_remote_host=monitor_conf.get("cetina_remote_host"),
                cetina_remote_port=monitor_conf.get("cetina_remote_port")
            )
            _, response = self.fs.p2p_network_initialize_with_content(node, p2p_network="root",
                                                                      config_str=json.dumps(root_config))
            self.fs.assert_response_equal(response, "status", "ok")
        time.sleep(10)
        print("start root")
        for node in all_nodes:
            _, response = self.fs.p2p_network_startup(node, p2p_network="root")
            self.fs.assert_response_equal(response, "status", "ok")

 
        
        return True

    def run(self, *args, **kwargs):
        all_nodes = self.fs.get_all_node_names()
        all_ips = self.fs.get_all_node_ips()
        self.ch = ConfigHandler(ips=all_ips, network_size=len(all_nodes))
        self.ch.init_config()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        # self.test_init(all_nodes)
        # self.test_startup(all_nodes)
        # self.test_shutdown(all_nodes)
        # self.test_init_and_create(all_nodes)
        self.test_initialize_with_content_root(all_nodes)
        return True
