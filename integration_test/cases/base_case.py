# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import logging
import time

from abc import ABC, abstractmethod

from framework.logger import Logger
from framework.core import APISet


class BaseCase(ABC):
    def __init__(self, case_file_name):
        self.logger = Logger().get_logger(case_file_name)
        self.fs = APISet()

    @abstractmethod
    def run(self, *args, **kwargs):
        pass

    def check_network_start_is_success(self, src_node, dst_root_neighbor):
        index = 0
        while True:
            is_req_ok, result = self.fs.p2p_network_query_network_info(src_node)
            if not is_req_ok:
                print(f"check network start is failed, is_req_ok: {is_req_ok}")
                time.sleep(5)
                index += 1
                continue
            if f"{len(result.get('response').get('p2p_network_info')[0].get('neighbors'))}" == f"{dst_root_neighbor}":
                print(f"check network start is success, dst_root_neighbor: {dst_root_neighbor}, neighbors:{len(result.get('response').get('p2p_network_info')[0].get('neighbors'))}, result: {result}")
                return True
            else:
                print(f"check network start is fail, result: {result}")
            if index > 3:
                return False
            index += 1
            time.sleep(5)

    def check_djk_map_is_success(self, src_node, dst_root_neighbor):
        index = 0
        while True:
            is_req_ok, result = self.fs.p2p_network_get_route_map(src_node, 1, "")
            if not is_req_ok:
                print(f"check djk map is failed, is_req_ok: {is_req_ok}")
                time.sleep(5)
                index += 1
                continue
            print(result)

            if not result.get('response').get('info'):
                print(f"response info is null")
                time.sleep(5)
                index += 1
                continue

            for key, node_info in result.get('response').get('info').get("000000")[0].items():
                if len(node_info) == dst_root_neighbor:
                    print(f"check djk map is success, dst_root_neighbor: {dst_root_neighbor}, neighbors:{len(node_info)}, result: {result}")
                    return True
                else:
                    print(f"check djk map is fail, result: {result}")

            if index > 3:
                return False
            index += 1
            time.sleep(5)
