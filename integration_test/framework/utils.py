# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import json
import copy
import os
import subprocess
import random
import socket
import multiprocessing
from framework.logger import Logger

logger_ = Logger().get_logger(__name__)


def get_json(json_str):
    try:
        node_set = json.loads(json_str)
        return node_set
    except Exception as e:
        logger_.error("json_str can't json loads: {}, node_set: {}".format(e, json_str))
        raise e


def multiprocessing_pool(func, func_params, processes):
    with multiprocessing.Pool(processes=processes) as pool:
        results = pool.starmap(func, func_params)
        return results


def get_random_nodes(all_nodes, sample):
    num_to_select = int(len(all_nodes) * sample)
    selected_nodes = random.sample(all_nodes, num_to_select)
    return selected_nodes


def generate_hex_nid(node_name=None):
    # generate from node_name
    hex_nid_prefix = '9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e3'  # 56 bytes
    node_index = node_name[4:]
    if len(node_index) > 4:
        print('GenerateHexNid failed, invalid node_name:{0}'.format(node_name), flush=True)
        return None
    pad_c = 4 - len(node_index)
    for i in range(pad_c):
        node_index = '0{0}'.format(node_index)  # 0002,0012, 0123
    node_index = node_index.encode('utf-8').hex()
    hex_nid = '{0}{1}'.format(hex_nid_prefix, node_index)
    if len(hex_nid) != 64:
        print('GenerateHexNid failed, invalid node_name:{0} hex_nid:{1}'.format(node_name, hex_nid), flush=True)
        return None
    return hex_nid


def generate_cubenet_conf(framework_config, node_name, cubenet_conf_path, mesh="partial", max_in_degree_nodes=None,
                          max_out_degree_nodes=None,  cetina_enable=False,
                          cetina_job_name="cubenet_tasks", cetina_remote_host="",
                          cetina_remote_port=80, handler_thread_cnt=8, worker_thread_cnt=8, protocol="noise_tcp",
                          broadcast_options_strategy='spt', unicast_options_strategy="spt",
                          inner_worker_thread_cnt=8, find_node_policy=2, public_address=False, max_hop_num=5):

    seeds = []
    cubenet_obj = json.loads(open(cubenet_conf_path, 'r').read())
    p2p_obj = cubenet_obj.get('cubenet').get('p2p')

    p2p_obj['nid'] = framework_config.get(node_name).get("nid")
    p2p_obj['handler_thread_cnt'] = handler_thread_cnt
    p2p_obj['worker_thread_cnt'] = worker_thread_cnt
    p2p_obj['inner_worker_thread_cnt'] = inner_worker_thread_cnt
    p2p_obj['routing_options']['find_node_policy'] = find_node_policy
    p2p_obj['routing_options']['max_hop_num'] = max_hop_num
    p2p_obj.pop('host')
    if public_address:
        p2p_obj['host'] = [{"protocol": protocol, "ip": "0.0.0.0",
                            "public_address": [{"ip": framework_config.get(node_name).get("ip"),
                                                "port": framework_config.get(node_name).get("port")}],
                            "port": framework_config.get(node_name).get("port")}]
    else:
        p2p_obj['host'] = [{"protocol": protocol, "ip": "0.0.0.0",
                            "port": framework_config.get(node_name).get("port")}]
    p2p_obj.pop('seeds')
    for i in range(0):
        seeds.append({
            "protocol": protocol,
            "ip": framework_config.get(f'node{i}').get("ip"),
            "nid": framework_config.get(f'node{i}').get("nid"),
            "port": framework_config.get(f'node{i}').get("port")
        })

    p2p_obj['seeds'] = seeds
    admin_obj = cubenet_obj.get('cubenet').get('admin')
    http_server_obj = admin_obj.get('http_server')
    for item in http_server_obj:
        if item.get('server_cert'):
            item['status'] = False
        else:
            item['status'] = True
            item['server_port'] = framework_config.get(node_name).get("admin_port")
    metrics_obj = cubenet_obj.get('cubenet').get('metrics')
    metrics_obj['cetina_enable'] = cetina_enable
    metrics_obj['cetina_job_name'] = cetina_job_name
    metrics_obj['cetina_remote_host'] = cetina_remote_host
    metrics_obj['cetina_remote_port'] = cetina_remote_port

    cubenet_obj["cubenet"]["p2p_node"] = copy.deepcopy(admin_obj)
    p2p_node_obj = cubenet_obj.get('cubenet').get('p2p_node')
    for item in p2p_node_obj.get("http_server"):
        if not item.get('server_cert'):
            item['status'] = False
            item['framework_server_port'] = framework_config.get(node_name).get("framework_port")
    cubenet_obj['cubenet']['p2p']['routing_options']['mesh'] = mesh
    if max_in_degree_nodes and max_out_degree_nodes:
        cubenet_obj['cubenet']['p2p']['routing_options']['max_in_degree_nodes'] = max_in_degree_nodes
        cubenet_obj['cubenet']['p2p']['routing_options']['max_out_degree_nodes'] = max_out_degree_nodes
    cubenet_obj['cubenet']['p2p']['broadcast_options']['strategy'] = broadcast_options_strategy
    cubenet_obj['cubenet']['p2p']['unicast_options'] = {"strategy": unicast_options_strategy}
    return cubenet_obj


def generate_ip_match(bnt_name):
    print(1)
    svc_cmd = f"kubectl get svc | grep {bnt_name}"
    pod_cmd = f"kubectl get pod -o wide | grep {bnt_name}"
    svc_result = ""
    pod_result = ""
    data_match = {}
    svc_return_info = subprocess.Popen(svc_cmd, shell=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                       bufsize=1, universal_newlines=True)
    with svc_return_info.stdout:
        for line in iter(svc_return_info.stdout.readline, ''):
            svc_result += line
    svc_return_info.wait()
    svc_lines = [i.split(" ") for i in svc_result.split("\n") if i]
    svc_lines = [[z for z in i if z] for i in svc_lines]
    for item in svc_lines:
        data_match[item[0].replace("-svc", '')] = {"svc_ip": item[2], "first_tcp_port": item[4].split('/')[0]}

    pod_return_info = subprocess.Popen(pod_cmd, shell=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                       bufsize=1, universal_newlines=True)
    with pod_return_info.stdout:
        for line in iter(pod_return_info.stdout.readline, ''):
            pod_result += line
    pod_return_info.wait()

    pod_lines = [i.split(" ") for i in pod_result.split("\n") if i]
    pod_lines = [[z for z in i if z] for i in pod_lines]
    for item in pod_lines:
        item_key = item[0].replace("-pod", "")
        item_value = data_match[item_key]
        item_value["pod_ip"] = item[5]
        data_match.pop(item_key)
        data_match[f"{item[5]}"] = item_value
    print(f"ip_match: {data_match}")
    return data_match


class ConfigHandler(object):
    def __init__(self, cube_port=19230, network_size=4, ips=['127.0.0.1'], cluster_name="default",
                 deploy_path="/data/p2p_node", p2p_node_server_port=29250, bnt_name=''):
        self.host_public_ip_ = None  # Local machine public IP (query csv file via hostname; second query via private_ip; finally access public network directly)
        self.network_size_ = network_size  # Total number of network nodes
        self.cluster_name = cluster_name
        self.deploy_path_ = deploy_path
        self.framework_config_path = "./deploy/conf/framework.json"
        self.network_num = 0
        self.csv_file_ = None  # ecs table file exported from Alibaba Cloud
        self.seeds_ = []  # Seed node list, [{"nid": "", "ip":"", "port":xx}]
        self.cube_port_ = cube_port  # As initial port
        self.p2p_node_server_port_ = p2p_node_server_port  # As initial port
        self.ips_ = ips  # machine ip list
        self.ip_groups_ = {  # Machine grouped IP list sorted by key (hostname, public_ip)
            # "cnshanghai": [["iZuf652snk8ohvd032z7fcZ", "pri_ip1", "pub_ip1"], ["iZm5ebwo1ob517dunks8n2Z", "pri_ip2", "pub_ip2"]],
            # "cnchengdu": [["iZm5ebwo1ob517dunks8n6Z", "pri_ip3", "pub_ip3"], ["iZm5ebwo1ob517dunks8n3Z", "pri_ip4", "pub_ip4"]],
        }
        self.node_distribute_ = {
            # 'node0': 'ip1',
            # 'node2': 'ip2',
        }
        self.node_nid_group_ = {}
        self.node_host_set_ = {}
        # Machine distribution, which nodes are distributed on each machine
        self.ip_distribute_ = {
            # 'ip1': [],
            # 'ip2': [],
        }
        self.protocol = 'noise_tcp'
        self.ip_match = {}
        self.bnt_name = bnt_name

    def cube_distribute(self):
        ips = self.ips_
        network_size = self.network_size_
        if not ips:
            print('CubeDistribute failed, empty ips', flush=True)
            return False

        ip_size = len(ips)
        if network_size <= ip_size:
            # Number of nodes is less than number of machines, then assign one node to each machine in sequence until all distributed
            for index in range(network_size):
                node_name = 'node{0}'.format(index)
                self.node_distribute_[node_name] = ips[index]
                self.ip_distribute_[ips[index]] = [node_name]
            index += 1
            while index < ip_size:
                self.ip_distribute_[ips[index]] = []
                index += 1
        else:
            avg_size = int(network_size / ip_size)
            mod_size = network_size % ip_size  # remainder
            # The first mod_size machines start node count of avg_size + 1; remaining nodes are avg_size. (i.e., distribute the remainder sequentially, with one extra node assigned to each of the first nodes by the remainder)
            index = 0
            for ip_index in range(len(ips)):
                ip = ips[ip_index]
                step_node_size = avg_size
                if ip_index < mod_size:
                    step_node_size += 1

                for i in range(step_node_size):
                    node_name = 'node{0}'.format(index)
                    self.node_distribute_[node_name] = ip
                    if ip not in self.ip_distribute_:
                        self.ip_distribute_[ip] = [node_name]
                    else:
                        self.ip_distribute_[ip].append(node_name)
                    index += 1
        return True

    @staticmethod
    def generate_hex_nid(node_name=None):
        # generate from node_name
        hex_nid_prefix = '9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e3'  # 56 bytes
        node_index = node_name[4:]
        if len(node_index) > 4:
            print('GenerateHexNid failed, invalid node_name:{0}'.format(node_name), flush=True)
            return None
        pad_c = 4 - len(node_index)
        for i in range(pad_c):
            node_index = '0{0}'.format(node_index)  # 0002,0012, 0123
        node_index = node_index.encode('utf-8').hex()
        hex_nid = '{0}{1}'.format(hex_nid_prefix, node_index)
        if len(hex_nid) != 64:
            print('GenerateHexNid failed, invalid node_name:{0} hex_nid:{1}'.format(node_name, hex_nid), flush=True)
            return None
        return hex_nid

    def get_p2p_port(self, node_name):
        ip = self.node_distribute_.get(node_name)
        group_nodes = self.ip_distribute_.get(ip)
        order_index = group_nodes.index(node_name)
        port = self.cube_port_ + order_index
        return port

    def get_host_info(self):
        hostname = None
        private_ip = None
        public_ip = None
        try:
            hostname = socket.gethostname()
            private_ip = socket.gethostbyname(hostname)
            print('get hostname:{0} private_ip:{1}'.format(hostname, private_ip), flush=True)
        except Exception as e:
            print(e)

        # First match local IP information by hostname (for Alibaba Cloud external network deployment)
        for k, v in self.ip_groups_.items():
            for item in v:
                if hostname == item[0]:
                    self.host_public_ip_ = item[2]
                    return True

        # Then match via private IP (mainly for onepunch multi-machine intranet deployment)
        for k, v in self.ip_groups_.items():
            for item in v:
                if private_ip == item[1]:
                    self.host_public_ip_ = item[2]
                    return True

        # Finally, only address special case 127.0.0.1
        if len(self.ips_) == 1 and self.ips_[0] == '127.0.0.1':
            self.host_public_ip_ = '127.0.0.1'
            return True
        return False

    def init_config(self):
        try:
            # For directly given IP list, default all to use default group
            self.ip_groups_ = {'default': []}
            for ip in self.ips_:
                # Assume public IP and intranet IP use the same IP, set hostname to empty
                self.ip_groups_['default'].append(['', ip, ip])

            # Calculate which nodes are distributed on each machine; calculate which machine each node is assigned to
            if not self.cube_distribute():
                return False
            seeds_num = 1
            if self.network_size_ >= 4:
                seeds_num = 4
            self.seeds_ = []
            self.generate_ip_match()
            for i in range(seeds_num):
                node_name = 'node{0}'.format(i)
                ip = self.node_distribute_.get(node_name)
                self.seeds_.append({
                    "protocol": self.protocol,
                    "ip": ip if not self.bnt_name else self.ip_match[self.node_distribute_.get(node_name)].get(
                        "svc_ip"),
                    "nid": self.generate_hex_nid(node_name),
                    "port": self.get_p2p_port(node_name) if not self.bnt_name
                    else self.ip_match[self.node_distribute_.get(node_name)].get("first_tcp_port")
                })

        except Exception as e:
            print('LoadDeployConfig failed, catch exception:{0}'.format(e), flush=True)
            return False
        return True

    def generate_framework_config(self):
        if not os.path.isfile(self.framework_config_path):
            with open(self.framework_config_path, 'a') as f:
                f.write("{}")
        with open(self.framework_config_path, 'r') as f:
            all_framework_config = json.loads(f.read())
        all_framework_config[self.cluster_name] = {}
        nid_distribute = {}
        for node_name, ip in self.node_distribute_.items():
            hex_nid = self.generate_hex_nid(node_name)
            nid_distribute[node_name] = [hex_nid, ip]
            self.node_nid_group_[node_name] = hex_nid
            self.node_host_set_[
                node_name] = f"http://{self.node_distribute_.get(node_name)}:{self.p2p_node_server_port_}"

        with open(self.framework_config_path, 'w') as f:
            for node in self.node_host_set_:
                node_info = dict()
                node_info["current_msg_id"] = int(node.replace("node", '')) * 10000000
                node_info["end_msg_id"] = (int(node.replace("node", '')) + 1) * 10000000 - 1
                node_info["host"] = self.node_host_set_.get(node)
                node_info["ip"] = self.node_distribute_.get(node)
                node_info["port"] = self.p2p_node_server_port_
                node_info["nid"] = self.node_nid_group_.get(node)
                node_info["deploy_path"] = f"{self.deploy_path_}/{node}"
                all_framework_config[self.cluster_name][node] = node_info
            f.write(json.dumps(all_framework_config))

    def generate_ip_match(self):
        svc_cmd = f"kubectl get svc | grep {self.bnt_name}"
        pod_cmd = f"kubectl get pod -o wide | grep {self.bnt_name}"
        svc_result = ""
        pod_result = ""
        data_match = {}
        svc_return_info = subprocess.Popen(svc_cmd, shell=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                           bufsize=1, universal_newlines=True)
        with svc_return_info.stdout:
            for line in iter(svc_return_info.stdout.readline, ''):
                svc_result += line
        svc_return_info.wait()
        svc_lines = [i.split(" ") for i in svc_result.split("\n") if i]
        svc_lines = [[z for z in i if z] for i in svc_lines]
        for item in svc_lines:
            data_match[item[0][:-4]] = {"svc_ip": item[2], "first_tcp_port": item[4].split('/')[0]}

        pod_return_info = subprocess.Popen(pod_cmd, shell=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                           bufsize=1, universal_newlines=True)
        with pod_return_info.stdout:
            for line in iter(pod_return_info.stdout.readline, ''):
                pod_result += line
        pod_return_info.wait()

        pod_lines = [i.split(" ") for i in pod_result.split("\n") if i]
        pod_lines = [[z for z in i if z] for i in pod_lines]
        for item in pod_lines:
            item_key = item[0][:-4]
            item_value = data_match[item_key]
            item_value["pod_ip"] = item[5]
            data_match.pop(item_key)
            data_match[f"{item[5]}"] = item_value
        data_match["6.12.1.196"] = {'svc_ip': '6.12.1.196', 'first_tcp_port': '39250', 'pod_ip': '6.12.1.196'}
        self.ip_match = data_match
        return data_match

    def generate_cubenet_conf(self, node_name, cubenet_conf_path, mesh="partial", max_in_degree_nodes=None,
                              max_out_degree_nodes=None, is_change_port=False, cetina_enable=False,
                              cetina_job_name="cubenet_tasks", cetina_remote_host="",
                              cetina_remote_port=80, handler_thread_cnt=8, worker_thread_cnt=8,
                              broadcast_options_strategy='spt', unicast_options_strategy="spt",
                              inner_worker_thread_cnt=8, find_node_policy=2, public_address=False):
        if is_change_port:
            self.cube_port_ = self.cube_port_ + 2000
            seeds_num = 1
            if self.network_size_ >= 4:
                seeds_num = 4
            self.seeds_ = []
            for i in range(seeds_num):
                seed_node_name = 'node{0}'.format(i)
                ip = self.node_distribute_.get(seed_node_name)
                self.seeds_.append({
                    "protocol": self.protocol,
                    "ip": ip if not self.bnt_name else self.ip_match[self.node_distribute_.get(node_name)].get(
                        "svc_ip"),
                    "nid": self.generate_hex_nid(seed_node_name) if not is_change_port else self.generate_hex_nid(
                        f"{seed_node_name[:4]}{int(seed_node_name[4:]) + (self.network_size_ * self.network_num)}"),
                    "port": self.get_p2p_port(seed_node_name) if not self.bnt_name
                    else self.ip_match[self.node_distribute_.get(node_name)].get("first_tcp_port")
                })
        self.seeds_ = []
        cubenet_obj = json.loads(open(cubenet_conf_path, 'r').read())
        p2p_obj = cubenet_obj.get('cubenet').get('p2p')
        if is_change_port:
            p2p_obj['nid'] = self.generate_hex_nid(
                f"{node_name[:4]}{int(node_name[4:]) + (self.network_size_ * self.network_num)}")
        else:
            p2p_obj['nid'] = self.generate_hex_nid(node_name)

        p2p_obj['handler_thread_cnt'] = handler_thread_cnt
        p2p_obj['worker_thread_cnt'] = worker_thread_cnt
        p2p_obj['inner_worker_thread_cnt'] = inner_worker_thread_cnt
        p2p_obj['routing_options']['find_node_policy'] = find_node_policy
        p2p_obj.pop('host')
        if public_address:
            p2p_obj['host'] = [{"protocol": self.protocol, "ip": "0.0.0.0",
                                "public_address": [{"ip": ip if not self.bnt_name else self.ip_match[
                                    self.node_distribute_.get(node_name)].get("svc_ip"),
                                                    "port": self.get_p2p_port(node_name) if not self.bnt_name
                                                    else self.ip_match[self.node_distribute_.get(node_name)].get(
                                                        "first_tcp_port")}],
                                "port": self.get_p2p_port(node_name) if not self.bnt_name
                                else self.ip_match[self.node_distribute_.get(node_name)].get("first_tcp_port")}]
        else:
            p2p_obj['host'] = [{"protocol": self.protocol, "ip": "0.0.0.0",
                                "port": self.get_p2p_port(node_name) if not self.bnt_name
                                else self.ip_match[self.node_distribute_.get(node_name)].get("first_tcp_port")}]
        p2p_obj.pop('seeds')
        p2p_obj['seeds'] = self.seeds_
        admin_obj = cubenet_obj.get('cubenet').get('admin')
        http_server_obj = admin_obj.get('http_server')
        for item in http_server_obj:
            if item.get('server_cert'):
                item['status'] = False
            else:
                item['status'] = True
                item['server_port'] = self.get_p2p_port(node_name) + self.network_size_
        metrics_obj = cubenet_obj.get('cubenet').get('metrics')
        metrics_obj['cetina_enable'] = cetina_enable
        metrics_obj['cetina_job_name'] = cetina_job_name
        metrics_obj['cetina_remote_host'] = cetina_remote_host
        metrics_obj['cetina_remote_port'] = cetina_remote_port

        cubenet_obj["cubenet"]["p2p_node"] = copy.deepcopy(admin_obj)
        p2p_node_obj = cubenet_obj.get('cubenet').get('p2p_node')
        for item in p2p_node_obj.get("http_server"):
            if not item.get('server_cert'):
                item['status'] = False
                item['framework_server_port'] = self.get_p2p_port(node_name) + self.network_size_ * 2
                if os.environ.get("cubenet_p2p_node_port"):
                    item['framework_server_port'] = os.environ.get("CUBENET_P2P_NODE_PORT")
                item['framework_server_port'] = self.get_p2p_port(node_name) + self.network_size_ * 2
        cubenet_obj['cubenet']['p2p']['routing_options']['mesh'] = mesh
        if max_in_degree_nodes and max_out_degree_nodes:
            cubenet_obj['cubenet']['p2p']['routing_options']['max_in_degree_nodes'] = max_in_degree_nodes
            cubenet_obj['cubenet']['p2p']['routing_options']['max_out_degree_nodes'] = max_out_degree_nodes
        cubenet_obj['cubenet']['p2p']['broadcast_options']['strategy'] = broadcast_options_strategy
        cubenet_obj['cubenet']['p2p']['unicast_options'] = {"strategy": unicast_options_strategy}
        self.network_num += 1
        return cubenet_obj
