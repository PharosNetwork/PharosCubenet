# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import time
import random
import sys
import pdb

from framework.utils import multiprocessing_pool
from cases.base_case import BaseCase


class P2PTestCase(BaseCase):
    def __init__(self):
        super().__init__(__name__)

    def test_initialize_with_diffnetworkid(self):
        all_nodes = self.fs.get_all_node_names()
        if not all_nodes:
            self.logger.warn(f"all_nodes is empty! ")
            return True
        
        net_size = len(all_nodes)
        half_size = int(net_size / 2)

        for i in range(net_size):
            node = all_nodes[i]
            self.logger.debug(f"src node[{node}] start initialize")
            network_id = 0
            # using different network_id
            if i < half_size :
                network_id = 392809382
            else:
                network_id = 809809909

            _, response = self.fs.p2p_network_initialize(node, "default", "../conf/p2p.conf", network_id)
            status = self.fs.assert_response_equal(response, "status", "ok")            
            self.logger.debug(f"src node[{node}] end initialize")
            if not status:
                return False

        time.sleep(10)
        print("default start with different network_id\n")
        for node in all_nodes:
            print(f"{node} start")
            _, response = self.fs.p2p_network_startup(node, p2p_network="default")
            self.fs.assert_response_equal(response, "status", "ok")
        print("wait 10seconds to query network info\n")
        time.sleep(10)

        for i in range(net_size):
            node = all_nodes[i]
            _, query_res = self.fs.p2p_network_query_network_info(node)
            print(query_res)
            for item in self.fs.get_response_val(query_res, "p2p_network_info"):
                print("net_size:{} index:{} neighbors:{}\n".format(net_size, i, len(item.get("neighbors"))))
                if i < half_size:
                    if not self.fs.assert_api.assert_equal(len(item.get("neighbors")), half_size - 1):
                        self.logger.warn(f"neighbors size {len(item.get('neighbors'))}")
                        return False
                else:
                    if not self.fs.assert_api.assert_not_equal(len(item.get("neighbors")), net_size - 1):
                        self.logger.warn(f"neighbors size {len(item.get('neighbors'))}")
                        return False
        print("shutdown all nodes\n")
        for node in all_nodes:
            _, shut_res = self.fs.p2p_network_shutdown(node)
            print(shut_res)

        return True
    
    
    def test_initialize_with_shutdown(self, network_id = 0):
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

        time.sleep(10)
        print("default start\n")
        for node in all_nodes:
            print(f"{node} start")
            _, response = self.fs.p2p_network_startup(node, p2p_network="default")
            self.fs.assert_response_equal(response, "status", "ok")
        print("wait 20seconds to query network info\n")
        time.sleep(20)

        for node in all_nodes:
            _, query_res = self.fs.p2p_network_query_network_info(node)
            print(query_res)
            for item in self.fs.get_response_val(query_res, "p2p_network_info"):
                print("neighbors:", len(item.get("neighbors")))
                if self.fs.assert_api.assert_equal(len(item.get("neighbors")), 0):
                    self.logger.warn(f"neighbors size {len(item.get('neighbors'))}")
                    return False

        print("shutdown all nodes\n")
        for node in all_nodes:
            _, shut_res = self.fs.p2p_network_shutdown(node)
            print(shut_res)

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
    
    def generate_random_u64(self):
        # The range of uint64_t is 0 to 2^64 - 1
        min_val = 0
        max_val = 2**64 - 1
        # Generate a random 64-bit unsigned integer
        u64 = random.randint(min_val, max_val)
        return u64 


    def run(self, *args, **kwargs):
        status1 = self.test_initialize_with_diffnetworkid()
        if status1:
            print("run case test_initialize_with_diffnetworkid ok\n")
        else:
            print("run case test_initialize_with_diffnetworkid failed\n")
        status2 = self.test_initialize_with_shutdown(network_id = 0)
        if status2:
            print("run case test_initialize_with_shutdown with network_id = 0 ok")
        else:
            print("run case test_initialize_with_shutdown with network_id = 0 failed")
        status3 = self.test_initialize_with_shutdown(network_id = self.generate_random_u64())
        if status3:
            print("run case test_initialize_with_shutdown with network_id = random_u64 ok")
        else:
            print("run case test_initialize_with_shutdown with network_id = random_u64 failed")

        status4 = self.test_initialize(network_id = self.generate_random_u64())
        if status4:
            print("run case test_initialize with network_id = random_u64 ok")
        else:
            print("run case test_initialize with network_id = random_u64 failed")

        return status1 and status2 and status3 and status4
