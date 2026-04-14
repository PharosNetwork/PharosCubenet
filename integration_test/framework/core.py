# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import os

import requests
import json
import re
import pdb
import time

from framework.logger import Logger
from framework.assert_api import AssertApi
from framework.const_val import *
from framework.exceptions import *

CUBE_HTTP_QUERY_ROUTE = "/api/query"
CUBE_HTTP_COMMAND_ROUTE = "/api/command"
CUBE_HTTP_PERFORMANCE_ROUTE = "/api/performance"
CUBE_HTTP_DEFAULT_ROUTE = CUBE_HTTP_COMMAND_ROUTE

HTTP_API_ROUTE_MAP = {
    "TestSendBroadcast": CUBE_HTTP_COMMAND_ROUTE,
    "TestSendUnicast": CUBE_HTTP_COMMAND_ROUTE,
    "TestMsgidResult": CUBE_HTTP_COMMAND_ROUTE,
    "TestSendDirectMessage": CUBE_HTTP_COMMAND_ROUTE,
    "TestInitialize": CUBE_HTTP_COMMAND_ROUTE,
    "TestStartUp": CUBE_HTTP_COMMAND_ROUTE,
    "TestShutdown": CUBE_HTTP_COMMAND_ROUTE,
    "TestAddNetwork": CUBE_HTTP_COMMAND_ROUTE,
    "TestRemoveNetwork": CUBE_HTTP_COMMAND_ROUTE,
    "TestAddNodeList": CUBE_HTTP_COMMAND_ROUTE,
    "TestRemoveNodeList": CUBE_HTTP_COMMAND_ROUTE,
    "TestQueryNetworkInfoResult": CUBE_HTTP_COMMAND_ROUTE,
    "TestUpdateNodeList": CUBE_HTTP_COMMAND_ROUTE,
    "TestLightNetworkInitialize": CUBE_HTTP_COMMAND_ROUTE,
    "StartTask": CUBE_HTTP_PERFORMANCE_ROUTE,
    "AckMessage": CUBE_HTTP_PERFORMANCE_ROUTE,
    "GetHostNodeInfo": CUBE_HTTP_QUERY_ROUTE,
    "GetRoutePathInfo": CUBE_HTTP_QUERY_ROUTE,
    "GetNetworkInfo": CUBE_HTTP_QUERY_ROUTE,
    "SendRemoteNodeNetworkInfo": CUBE_HTTP_COMMAND_ROUTE,
    "QueryRemoteNodeNetworkInfo": CUBE_HTTP_COMMAND_ROUTE
}

logger_ = Logger().get_logger(__name__)


class APISet(object):
    _instance = None

    def __new__(cls, *args, **kwargs):
        if cls._instance is None:
            cls._instance = super().__new__(cls, *args, **kwargs)
        return cls._instance

    def __init__(self, framework_config='deploy/conf/framework.json', cluster_name="default"):
        self.headers = {'Content-Type': 'application/json'}
        self.framework_config = framework_config
        self.cluster_name = cluster_name
        self.json_dump_fmt_ = True
        self.framework_conf = {}
        self.all_framework_conf = {}
        self.init_framework_config()
        self.assert_api = AssertApi()

    def init_framework_config(self):
        if not os.path.isfile(self.framework_config):
            logger_.error("please generate framework_config first!")
            raise Exception("please generate framework_config first!")
        self.reset_framework_conf()
        logger_.debug(f"init framework config success!")

    def reset_framework_conf(self):
        with open(self.framework_config, 'r') as f:
            try:
                all_framework_config_str = f.read()
                all_framework_config = json.loads(all_framework_config_str)
                logger_.debug(f"geneframework_config : {all_framework_config}")
            except Exception as e:
                logger_.error(f"all_framework_config: {all_framework_config}")
                raise Exception(f"all_framework_config json load error: {e}")
        self.all_framework_conf = all_framework_config
        if not self.all_framework_conf.get(self.cluster_name):
            logger_.error(f"please generate framework_config:{self.cluster_name} first!")
            raise Exception(f"please generate framework_config:{self.cluster_name} first!")
        self.framework_conf = self.all_framework_conf.get(self.cluster_name).get('nodes')
    
    def update_framework_config(self):
        self.all_framework_conf[self.cluster_name]["nodes"] = self.framework_conf

        with open(self.framework_config, 'w') as fout:
            fout.write(json.dumps(self.all_framework_conf, indent=4))
        logger_.debug(f"update_framework_config: {self.all_framework_conf}")
        return

    def get_monitor_conf(self):
        return self.all_framework_conf.get(self.cluster_name).get('monitor')

    def get_node_nid(self, node):
        """Get node nid"""
        return self.get_framework_node_val(node, "nid")

    def get_node_host(self, node):
        """Get node host"""
        return self.get_framework_node_val(node, "host")

    def get_node_admin_host(self, node):
        """Get node admin host"""
        ip = self.get_framework_node_val(node, "ip")
        admin_port = self.get_framework_node_val(node, "admin_port")
        return f"http://{ip}:{admin_port}"

    def get_all_node_ips(self):
        """Get all node IPs in cluster"""
        ips = [v.get("ip") for k, v in self.framework_conf.items()]
        return list(set(ips))

    def get_framework_node_val(self, node, key):
        """Get specified configuration of node"""
        if not self.framework_conf.get(node):
            logger_.error(f"node[{node}] is not exist")
        return self.framework_conf.get(node).get(key)

    def get_all_node_names(self):
        """
        desc: Get node list
        """
        return [i for i in self.framework_conf]

    def get_response_val(self, response, res_key):
        """Get corresponding data under response"""
        if not response.get("response"):
            self.logger.warn(f"response is empty: {response}")
        if not response.get("response").get(res_key):
            self.logger.warn(f"res_key[{res_key}] of response is empty: {response}")
        return response.get("response").get(res_key)

    @staticmethod
    def get_http_route(command):
        """Get request path"""
        return HTTP_API_ROUTE_MAP.get(command) or CUBE_HTTP_DEFAULT_ROUTE

    def post_req(self, host, payload, retry_times=100, retry_interval=3):
        """
        payload = {
          "request": {
            "command": "TestSendUnicast",
            "args": {
              "arga": "xxx",
              "argb": "xxx"
            }
          }
        }
        response = {
            'response': {
                'status': 'ok/error',
                'info': None
            }
        }
        retry_times: Number of retries, default 3
        retry_interval: Retry interval (seconds), default 1
        """
        http_route = self.get_http_route(payload.get('request').get('command'))
        url = '{0}{1}'.format(host, http_route)
        response = None
        if not payload.get('request'):
            logger_.error(
                'http post to url:{0} with body:{1} failed, invalid request format'.format(url, json.dumps(payload)))
            return False, response
        if not payload.get('request').get('command'):
            logger_.error(
                'http post to url:{0} with body:{1} failed, invalid request format'.format(url, json.dumps(payload)))
            return False, response

        # Manual retry logic
        for attempt in range(1, retry_times + 1):
            try:
                ret = requests.post(url, headers=self.headers, data=json.dumps(payload))
                # try:
                #     logger_.debug(f"ret: {ret.text}")
                # except Exception as e:
                #     logger_.error(f"e: {e}")
                if ret.status_code != 200:
                    if attempt < retry_times:
                        logger_.warning('http post to url:{0} with body:{1} failed, status_code:{2}, retry {3}/{4}'.format(
                            url, json.dumps(payload), ret.status_code, attempt, retry_times))
                        time.sleep(retry_interval)
                        continue
                    else:
                        logger_.error('http post to url:{0} with body:{1} failed, status_code:{2}'.format(
                            url, json.dumps(payload), ret.status_code))
                        return False, response

                response = ret.json()
                if not response.get('response'):
                    if attempt < retry_times:
                        logger_.warning('http post to url:{0} with body:{1} failed, invalid response format, retry {2}/{3}'.format(
                            url, json.dumps(payload), attempt, retry_times))
                        time.sleep(retry_interval)
                        continue
                    else:
                        logger_.error(
                            'http post to url:{0} with body:{1} failed, status_code:{2}, invalid response format:{3}'.format(
                                url, json.dumps(payload), ret.status_code, json.dumps(response)))
                        return False, response

                status = response.get('response').get('status')
                if status != 'ok':
                    if attempt < retry_times:
                        logger_.warning('http post to url:{0} with body:{1} failed, status:{2}, retry {3}/{4}'.format(
                            url, json.dumps(payload), status, attempt, retry_times))
                        time.sleep(retry_interval)
                        continue
                    else:
                        logger_.error('http post to url:{0} with body:{1} failed, status:{2}, response:{3}'.format(
                            url, json.dumps(payload), status, json.dumps(response)))
                        return False, response

                if self.json_dump_fmt_:
                    logger_.debug('http post to url:{0} with body:\n{1}\nok, status_code:{2}, response:\n{3}'.format(
                        url, json.dumps(payload, indent=4), ret.status_code, json.dumps(response, indent=4)))
                else:
                    logger_.debug('http post to url:{0} with body:{1} ok, status_code:{2}, response:{3}'.format(
                        url, json.dumps(payload), ret.status_code, json.dumps(response)))
                return True, response
            except Exception as e:
                if attempt < retry_times:
                    logger_.warning('http post to url:{0} with body:{1} catch exception:{2}, retry {3}/{4}'.format(
                        url, json.dumps(payload), e, attempt, retry_times))
                    time.sleep(retry_interval)
                else:
                    logger_.error('http post to url:{0} with body:{1} catch exception:{2}'.format(url, json.dumps(payload), e))
                    return False, response

        # All retries failed
        logger_.error('http post to url:{0} with body:{1} failed after {2} retries'.format(
            url, json.dumps(payload), retry_times))
        return False, response

    def p2p_network_send_unicast(self, msg_id, dest_node, src_node, xnetwork_id=DEFAULT_XNETWORK_ID,
                                 package_size=DEFAULT_PACKAGE_SIZE, msg="", p2p_network='default'):
        """Send unicast"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendUnicast",
                "args": {
                    "p2p_network": p2p_network,
                    "hex_dest_node": self.get_node_nid(dest_node),
                    "msg_id": msg_id,
                    "package_size": package_size,
                    "xnetwork_id": xnetwork_id,
                    "msg": msg,
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_send_direct_message(self, msg_id, dest_node, src_node, xnetwork_id=DEFAULT_XNETWORK_ID,
                                        package_size=DEFAULT_PACKAGE_SIZE, msg="", p2p_network='default'):
        """Send unicast"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendDirectMessage",
                "args": {
                    "p2p_network": p2p_network,
                    "hex_dest_node": self.get_node_nid(dest_node),
                    "msg_id": msg_id,
                    "package_size": package_size,
                    "xnetwork_id": xnetwork_id,
                    "msg": msg,
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_send_msg_circle(self, msg_id, dest_node, src_node, xnetwork_id=DEFAULT_XNETWORK_ID,
                                    package_size=DEFAULT_PACKAGE_SIZE, msg="", p2p_network='default', forward_num=10):
        """Send unicast"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendMsgCircle",
                "args": {
                    "p2p_network": p2p_network,
                    "msg_id": msg_id,
                    "forward_num": forward_num,
                    "hex_dest_node": self.get_node_nid(dest_node),
                    "package_size": package_size,
                    "xnetwork_id": xnetwork_id,
                    "msg": msg,
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_send_broadcast(self, src_node, msg_id, xnetwork_id=DEFAULT_XNETWORK_ID,
                                   package_size=DEFAULT_PACKAGE_SIZE, msg="", send_times=DEFAULT_SEND_TIMES,
                                   p2p_network='default'):
        """Send broadcast"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendBroadcast",
                "args": {
                    "p2p_network": p2p_network,
                    "msg_id": msg_id,
                    "package_size": package_size,
                    "xnetwork_id": xnetwork_id,
                    "msg": msg,
                    "send_times": send_times,
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize(self, src_node, p2p_network='default', config_path="../conf/p2p.conf", network_id = 0):
        """Network initialization"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestInitialize",
                "args": {"p2p_network": p2p_network, "config_path": config_path, "network_id": network_id}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize_with_content_like_chain(self, src_node, p2p_network, config_str,
                                                        node_str='', network_id=0, is_real_consensus=False):
        """Network initialization"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestInitializeWithContentLikeChain",
                "args": {"p2p_network": p2p_network,
                         "config_str": config_str,
                         "node_str": node_str,
                         "network_id": network_id,
                         "is_real_consensus": is_real_consensus
                         }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_send_broadcast_msg_loop(self, src_node, p2p_network, thread_num=1, nodes_str='{}'):
        """Trigger broadcast message sending loop"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendBroadcastMsgLoop",
                "args": {"p2p_network": p2p_network, "thread_num": thread_num, "nodes_str": nodes_str}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize_send_transaction_msg(self, src_node, p2p_network, transactionmsg):
        """Send transaction message"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendTransactionMsg",
                "args": {
                    "p2p_network": p2p_network,
                    "transactionmsg": transactionmsg
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize_send_transaction_msg_new(self, src_node, p2p_network, transactionmsg):
        """Send transaction message"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendTransactionMsgNew",
                "args": {
                    "p2p_network": p2p_network,
                    "transactionmsg": transactionmsg
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize_send_transaction_msg_new_with_perf(self, src_node, p2p_network, transactionmsg):
        """Send transaction message"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendTransactionMsgNewWithPerf",
                "args": {
                    "p2p_network": p2p_network,
                    "transactionmsg": transactionmsg
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize_stop_send_transaction_msg_new(self, src_node, p2p_network):
        """Stop sending transaction message"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestStopSendTransactionMsgNew",
                "args": {"p2p_network": p2p_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response


    def p2p_network_initialize_get_is_init(self, src_node, p2p_network):
        """Check if initialized"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestIsInit",
                "args": {"p2p_network": p2p_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize_stop_send_transaction_msg(self, src_node, p2p_network):
        """Stop sending transaction message"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestStopSendTransactionMsg",
                "args": {"p2p_network": p2p_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize_stop_process(self, src_node, p2p_network):
        """Stop process"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestStopProcess",
                "args": {"p2p_network": p2p_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_get_node_type(self, src_node, p2p_network):
        """Get node identity: consensus or non-consensus"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestGetNodeType",
                "args": {"p2p_network": p2p_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_initialize_with_content(self, src_node, p2p_network, config_str,
                                            node_str='', network_id=0, nid="", tcp_port=0,
                                            private_key_file="", private_key_content="",
                                            key_passwd="", verification_info=""):
        """Network initialization"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestInitializeWithContent",
                "args": {"p2p_network": p2p_network, 
                         "config_str": config_str,
                         "node_str": node_str,
                         "network_id": network_id,
                         "tcp_port": tcp_port,
                         "private_key_file": private_key_file,
                         "private_key_content": private_key_content,
                         "key_passwd": key_passwd,
                         "verification_info": verification_info,
                         "nid": nid
                         }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_startup(self, src_node, p2p_network='default', is_consensus=0):
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestStartUp",
                "args": {"p2p_network": p2p_network, "is_consensus": is_consensus}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_startup_like_chain(self, src_node, p2p_network='default', is_consensus=0):
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestStartUpLikeChain",
                "args": {"p2p_network": p2p_network, "is_consensus": is_consensus}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_create_unicast_task(self, src_node, p2p_network='default'):
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestShutdown",
                "args": {"p2p_network": p2p_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_shutdown(self, src_node, p2p_network='default'):
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestShutdown",
                "args": {"p2p_network": p2p_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_add_network_with_option(self, src_node, seeds, subnetworkroutingoptions, xnetwork_id,
                                            p2p_network='default'):
        """Add network, args description
            {
                "xnetwork_id": 1,
                "seeds": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                        "port": 19230
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                        "port": 19231
                    }
                ],
                "subnetworkroutingoptions": {
                    "p2p_mesh_type": "full",
                    "max_in_degree_nodes": 100,
                    "max_out_degree_nodes": 100
                }
            }
        """
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestAddNetworkWithOption",
                "args": {
                    "p2p_network": p2p_network,
                    "xnetwork_id": xnetwork_id,
                    "seeds": seeds,
                    "subnetworkroutingoptions": subnetworkroutingoptions
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_performance_ack_message(self, task_id, dest_node, src_node, msg_num, msg_type, msg_start, msg_end,
                                            xnetwork_id=DEFAULT_XNETWORK_ID, package_size=DEFAULT_PACKAGE_SIZE, msg="",
                                            p2p_network='default'):
        """Submit task acknowledgment"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "AckMessage",
                "args": {"p2p_network": p2p_network,
                         "task_list": [
                             {"xnetworkid": xnetwork_id, "task_id": f"{task_id}", "msg_num": msg_num,
                              "msg_type": f"{msg_type}",
                              "target_node": f"{self.get_node_nid(dest_node)}",
                              "src_node": f"{self.get_node_nid(src_node)}",
                              "target_node_ip": f"{self.get_node_host(dest_node)}",
                              "src_node_ip": f"{self.get_node_host(src_node)}",
                              "msg_start": msg_start,
                              "msg_end": msg_end,
                              "data_size": package_size}
                         ]
                         }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_performance_start_task(self, task_id, src_node, p2p_network='default'):
        """Start task"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "StartTask",
                "args": {
                    "p2p_network": p2p_network,
                    "task_list": [{"task_id": f"{task_id}"}]
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_add_network(self, src_node, seeds, xnetwork_id, p2p_network='default'):
        """Add network, args description
            {
                "xnetwork_id": 1,
                "seeds": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                        "port": 19230
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                        "port": 19231
                    }
                ]
            }
        """
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestAddNetwork",
                "args": {
                    "p2p_network": p2p_network,
                    "xnetwork_id": xnetwork_id,
                    "seeds": seeds
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_remove_network(self, src_node, seeds, xnetwork_id, p2p_network="default"):
        """Remove network, args description
            {
                "xnetwork_id": 1,
                "seeds": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                        "port": 19230
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                        "port": 19231
                    }
                ]
            }
        """
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestRemoveNetwork",
                "args": {
                    "p2p_network": p2p_network,
                    "xnetwork_id": xnetwork_id,
                    "seeds": seeds
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_query_network_info(self, src_node, p2p_network="default"):
        """Query network"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestQueryNetworkInfo",
                "args": {"p2p_network": p2p_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_check_node_exist_and_reachable(self, src_node, dest_node, p2p_network="default"):
        """Query if node exists"""
        host = self.get_node_host(src_node)
        nid = self.get_node_nid(dest_node)
        if not nid:
            logger_.error(f"nid of dest_node[{dest_node}] not exist in node_nid_group!")
            return False, None
        payload = {
            "request": {
                "command": "TestCheckNodeExistAndReachable",
                "args": {
                    "p2p_network": p2p_network,
                    "nid": nid
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_add_node_list(self, src_node, add_nodes, xnetwork_id, p2p_network="default"):
        """Add nodes, args description
        {
            "xnetwork_id": 1,
            "add_nodes": [
                {
                    "protocol": "noise_tcp",
                    "ip": "127.0.0.1",
                    "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                    "port": 19230
                },
                {
                    "protocol": "noise_tcp",
                    "ip": "127.0.0.1",
                    "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                    "port": 19231
                }
            ]
        }
        """
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestAddNodeList",
                "args": {
                    "p2p_network": p2p_network,
                    "xnetwork_id": xnetwork_id,
                    "add_nodes": add_nodes
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_remove_node_list(self, src_node, remove_nodes, xnetwork_id, p2p_network="default"):
        """Remove nodes, args description
        {
            "xnetwork_id": 1,
            "remove_nodes": [
                {
                    "protocol": "noise_tcp",
                    "ip": "127.0.0.1",
                    "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                    "port": 19230
                },
                {
                    "protocol": "noise_tcp",
                    "ip": "127.0.0.1",
                    "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                    "port": 19231
                }
            ]
        }
        """
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestRemoveNodeList",
                "args": {
                    "p2p_network": p2p_network,
                    "xnetwork_id": xnetwork_id,
                    "remove_nodes": remove_nodes
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_update_node_list(self, src_node, add_nodes, remove_nodes, xnetwork_id, p2p_network="default"):
        """Modify node list, args description
        {
            "xnetwork_id": 1,
            "add_nodes": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                        "port": 19230
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                        "port": 19231
                    }
                ]
            "remove_nodes": [
                {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303032",
                        "port": 19232
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303033",
                        "port": 19233
                    }
            ]
        }
        """
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestUpdateNodeList",
                "args": {
                    "p2p_network": p2p_network,
                    "xnetwork_id": xnetwork_id,
                    "add_nodes": add_nodes,
                    "remove_nodes": remove_nodes
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_change_consensus_nodes(self, src_node, add_nodes, remove_nodes, xnetwork_id, p2p_network="default"):
        """Modify node list, args description
        {
            "xnetwork_id": 1,
            "add_nodes": [
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303030",
                        "port": 19230
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303031",
                        "port": 19231
                    }
                ]
            "remove_nodes": [
                {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303032",
                        "port": 19232
                    },
                    {
                        "protocol": "noise_tcp",
                        "ip": "127.0.0.1",
                        "nid": "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e330303033",
                        "port": 19233
                    }
            ]
        }
        """
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestChangeConsensusNodes",
                "args": {
                    "p2p_network": p2p_network,
                    "xnetwork_id": xnetwork_id,
                    "add_nodes": add_nodes,
                    "remove_nodes": remove_nodes
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response


    def p2p_network_query_msg(self, msg_id, src_node, dest_node, xnetwork_id=DEFAULT_XNETWORK_ID):
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestMsgidResult",
                "args": {
                    "hex_dest_node": self.get_node_nid(dest_node),
                    "xnetwork_id": xnetwork_id,
                    "msg_id": msg_id
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_send_node_network_info(self, src_node, remote_nid, xnetwork_id=DEFAULT_XNETWORK_ID, p2p_network='default'):
        host = self.get_node_admin_host(src_node)
        payload = {
            "request": {
                "command": "SendRemoteNodeNetworkInfo",
                "args": {"xnetwork_id": xnetwork_id,
                         "remote_nid": remote_nid,
                         "p2p_network": p2p_network
                         }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_query_node_network_info(self, src_node, remote_nid, p2p_network='default'):
        host = self.get_node_admin_host(src_node)
        payload = {
            "request": {
                "command": "asyncquery",
                "args": {
                    "command": "QueryRemoteNodeNetworkInfo",
                    "remote_nid": remote_nid,
                    "p2p_network": p2p_network
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_is_ready(self, src_node):
        host = self.get_node_admin_host(src_node)
        payload = {
            "request": {
                "command": "GetHostNodeInfo",
                "args": {}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_get_route_map(self, src_node, path_type=0, target_nid=""):
        host = self.get_node_admin_host(src_node)
        payload = {
            "request": {
                "command": "GetRoutePathInfo",
                "args": {
                    "path_type": path_type, "target_nid": target_nid
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_get_network_info(self, src_node, xnetwork_id=DEFAULT_XNETWORK_ID):
        host = self.get_node_admin_host(src_node)
        payload = {
            "request": {
                "command": "GetNetworkInfo",
                "args": {
                    "xnetwork_id": xnetwork_id
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def p2p_network_send_direct_message(self, msg_id, dest_node, src_node, xnetwork_id=DEFAULT_XNETWORK_ID,
                                        package_size=DEFAULT_PACKAGE_SIZE, msg="", p2p_network='default'):
        """Send unicast"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestSendDirectMessage",
                "args": {
                    "p2p_network": p2p_network,
                    "hex_dest_node": self.get_node_nid(dest_node),
                    "msg_id": msg_id,
                    "package_size": package_size,
                    "xnetwork_id": xnetwork_id,
                    "msg": msg,
                }
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def assert_response_equal(self, response, key, value):
        """assert response key equal value"""
        target_val = self.get_response_val(response, key)
        if not target_val:
            self.logger.error(f"status not exists in response: {response}")
        if not self.assert_api.assert_equal(value, target_val):
            raise AssertException(f"target_val[{target_val}] of response key[{key}] is not equal value[{value}]",
                                  logger_)
        logger_.info(f"target_val[{target_val}] of response key[{key}] is equal value[{value}]")
        return True

    def assert_response_not_equal(self, response, key, value):
        """assert response key not equal value"""
        target_val = self.get_response_val(response, key)
        if not target_val:
            self.logger.error(f"status not exists in response: {response}")
        if not self.assert_api.assert_not_equal(value, target_val):
            raise AssertException(f"target_val[{target_val}] of response key[{key}] is equal value[{value}]",
                                  logger_)
        logger_.info(f"target_val[{target_val}] of response key[{key}] is equal value[{value}]")
        return True

    def assert_is_true(self, value):
        """assert value is true"""
        if not self.assert_api.assert_true(value):
            raise AssertException(f"val[{value}] is not true", logger_)
        logger_.info(f"val[{value}] is true")
        return True

    def assert_is_false(self, value):
        """assert value is true"""
        if not self.assert_api.assert_false(value):
            raise AssertException(f"val[{value}] is not false", logger_)
        logger_.info(f"val[{value}] is false")
        return True

    def get_msg_id_from_node(self, node, send_times=DEFAULT_SEND_TIMES):
        """Get id corresponding to node"""
        current_msg_id = self.get_framework_node_val(node, "current_msg_id")
        logger_.debug(f"node[{node}] get msg_id[{current_msg_id}]")
        end_msg_id = self.get_framework_node_val(node, "end_msg_id")
        if current_msg_id == end_msg_id:
            current_msg_id = int(node.replace("node", '')) * 10000000
        else:
            current_msg_id += send_times
        with open(self.framework_config, 'r') as f:
            try:
                all_framework_config = json.loads(f.read())
                logger_.debug(f"geneframework_config : {all_framework_config}")
            except Exception as e:
                logger_.error(f"all_framework_config: {all_framework_config}")
                raise Exception(f"all_framework_config json load error: {e}")
        all_framework_config[self.cluster_name]['nodes'][node]["current_msg_id"] = current_msg_id
        with open(self.framework_config, 'w') as f:
            try:
                f.write(json.dumps(all_framework_config))
            except Exception as e:
                raise Exception(f"all_framework_config write error: {e}")
        self.reset_framework_conf()
        return current_msg_id

    def light_http_request(self, node, http_port = 18080, method="POST", path="/echo"):
        """Send HTTP POST request to specified command"""
        # such as: http://127.0.0.1:29251
        host = self.get_node_host(node)
        light_host = re.sub(r':\d+(?=/|$|\?|#)', ':{0}'.format(http_port), host)

        url = '{0}{1}'.format(light_host, path)
        response = None
        payload = {
            "arga": "this is arga",
            "argb": "this is argb"
        }

        try:
            if method == "POST":
                ret = requests.post(url, headers=self.headers, data=json.dumps(payload))
                if ret.status_code != 200:
                    logger_.error('http post to url:{0} with body:{1} failed, status_code:{2}'.format(
                        url, json.dumps(payload), ret.status_code))
                    return False, response
            else:
                ret = requests.get(url, headers=self.headers)
                if ret.status_code != 200:
                    logger_.error('http get to url:{0} failed, status_code:{1}'.format(
                        url, ret.status_code))
                    return False, response

            response = ret.text
            logger_.info('http method:{0} to url:{1} with response:{2}'.format(method, light_host, response))
            return True, response
        except Exception as e:
            logger_.error('http post to url:{0} with body:{1} catch exception:{2}'.format(url, json.dumps(payload), e))
            return False, response

    def light_network_initialize(self, src_node, lightnet_network='default', config_path="../conf/cubenet.conf",
                                  http_port=18080, ws_port=28080):
        """Initialize LightNetwork"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestLightNetworkInitialize",
                "args": {"light_network": lightnet_network, "config_path": config_path, "http_port": http_port, "ws_port": ws_port}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response

    def light_network_shutdown(self, src_node, lightnet_network='default'):
        """Shutdown LightNetwork"""
        host = self.get_node_host(src_node)
        payload = {
            "request": {
                "command": "TestLightNetworkShutdown",
                "args": {"light_network": lightnet_network}
            }
        }
        status, response = self.post_req(host, payload)
        return status, response




