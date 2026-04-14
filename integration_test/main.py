#!/usr/bin/env python3
# -*- coding:utf8 -*-
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import os.path
import traceback
import json
import subprocess
import csv
import argparse
import secrets
import random
import time
import importlib.util
import sys
import datetime
import pdb

from framework.logger import Logger
from framework.report import ResultReport, ExecStatus

"""
deploy_config:
{
    "network_size":11,
    "deploy_path": "/data/p2p_node",
    "cube_port":29230,
    "ansible": {
        "ansible_ssh_pass": "",
        "ansible_host_file": "./hosts",
        "ansible_ssh_user": "root"
    },
    "servers": {
        "ips": ["127.0.0.1"],
        "csv_path":"./ecs.csv"
    }
}

Note: If IPs are provided, directly use the IP list; Otherwise parse the IP list from CSV file.
     If ecs.csv file is directly exported from Alibaba Cloud official website like ecs_instance_list_all_region_2023-03-31.csv, the format may have issues,
     need to open with Excel and save as CSV file.
"""

logger_ = Logger().get_logger(__name__)


class DeployMaster(object):

    def __init__(self, cmdargs, deploy_config='./deploy.json', framework_config='deploy/conf/framework.json',
                 cluster_name="default"):
        self.port_config = 'deploy/conf/ports.json'
        self.deploy_config_ = deploy_config
        self.network_size_ = None
        self.cube_port_ = None
        self.cmdargs = cmdargs
        self.framework_config = framework_config
        self.framework_config_info = {}
        self.cluster_name = cluster_name
        self.deploy_path_ = '/data/p2p_node'  # Deployment directory, where nodes are finally copied and executed
        self.ansible_host_file = './hosts'  # ansible hosts file
        self.ansible_ssh_pass = None  # Machine login password
        self.ansible_ssh_user = cmdargs.user  # Machine login user
        self.cetina_remote_host = None  # Machine login password
        self.cetina_remote_port = None  # Machine login password
        self.cetina_job_name = None  # Machine login password
        self.cetina_enable = None  # Machine login password
        self.ips_ = []  # Machine IP list
        self.ip_groups_ = {  # Machine grouped IP list sorted by key (hostname, public_ip)
            # "cnshanghai": [["iZuf652snk8ohvd032z7fcZ", "pri_ip1", "pub_ip1"], ["iZm5ebwo1ob517dunks8n2Z", "pri_ip2", "pub_ip2"]],
            # "cnchengdu": [["iZm5ebwo1ob517dunks8n6Z", "pri_ip3", "pub_ip3"], ["iZm5ebwo1ob517dunks8n3Z", "pri_ip4", "pub_ip4"]],
        }
        self.node_distribute_ = {  # Node distribution, i.e., which machine each node should be distributed on
            # 'node0': 'ip1',
            # 'node2': 'ip2',
        }
        self.ip_distribute_ = {  # Machine distribution, i.e., which nodes are distributed on each machine
            # 'ip1': [],
            # 'ip2': [],
        }
        self.node_nid_group_ = {  # node_name and nid distribution
            # 'node1': "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e30300",
        }
        self.node_host_set_ = {
            # "node1": ""
        }
        self.node_port_set_ = {
            # "node1": "9999"
        }
        self.report = None

    def generate_port_file(self):
        """Global port mapping"""
        if not os.path.isfile(self.port_config):
            data = {}
            for k, v in self.ip_distribute_.items():
                data[k] = {'current': 29230, 'max': 60000}
            with open(self.port_config, 'w') as f:
                json.dump(data, f, indent=4)
        else:
            with open(self.port_config, 'r') as f:
                ctx = json.load(f)
            for k, v in self.ip_distribute_.items():
                if k not in ctx:
                    ctx[k] = {'current': 29230, 'max': 60000}

    def generate_framework_config_from_deploy_json(self, deploy_data):
        all_framework_config = {}
        all_framework_config[self.cluster_name] = {}
        all_framework_config[self.cluster_name]["nodes"] = {}
        all_framework_config[self.cluster_name]["connection"] = {}
        all_framework_config[self.cluster_name]["deploy"] = {}
        all_framework_config[self.cluster_name]["monitor"] = {}
        with open(self.framework_config, 'w') as f:
            for node, node_info in deploy_data['servers']['ips_info'].items():
                all_framework_config[self.cluster_name]["nodes"][node] = node_info
            all_framework_config[self.cluster_name]['connection'] = {
                "ansible_host": self.ansible_host_file,
                "ansible_ssh_pass": self.ansible_ssh_pass,
                "ansible_ssh_user": self.ansible_ssh_user,
            }
            all_framework_config[self.cluster_name]['deploy'] = {
                "cube_port": self.cube_port_,
                "deploy_path": self.deploy_path_,
                "network_size": self.network_size_,
            }
            all_framework_config[self.cluster_name]['monitor'] = {
                "cetina_remote_host":  self.cetina_remote_host,
                "cetina_remote_port": self.cetina_remote_port,
                "cetina_job_name": self.cetina_job_name,
                "cetina_enable": self.cetina_enable,
            }
            f.write(json.dumps(all_framework_config, indent=4))


    # Load deploy manage configuration file
    def init_deploy_master(self):
        try:
            with open(self.framework_config, 'r') as f:
                self.framework_config_info = json.load(f)
            logger_.info(f"framework config info: {self.framework_config_info}")
            print(self.framework_config_info.get("default"))
            self.deploy_path_ = self.framework_config_info.get("default").get("deploy").get("deploy_path")
            logger_.info(f"deploy_path_: {self.deploy_path_}")
            self.ips_ = [item.get('ip') for _, item in self.framework_config_info.get("default").get('nodes').items()]
            logger_.info(f"ips_ : {self.ips_}")
            self.ip_groups_ = {'default': []}
            for ip in self.ips_:
                self.ip_groups_['default'].append(['', ip, ip])

            # ansible hosts file preparation
            self.ansible_ssh_pass = self.framework_config_info.get("default").get("connection").get("ansible_ssh_pass")
            self.ansible_host_file = self.framework_config_info.get("default").get("connection").get("ansible_host")
            self.ansible_ssh_user = self.framework_config_info.get("default").get("connection").get("ansible_ssh_user")
            self.make_ansible_hosts()
            self.network_size_ = self.framework_config_info.get("default").get("deploy").get("network_size")
            # Calculate which nodes are distributed on each machine; calculate which machine each node is assigned to
            if not self.cube_distribute():
                return False

        except Exception as e:
            print('LoadFrameworkConfig failed, catch exception:{0}'.format(e))
            return False
        return True

    def init_deploy_config(self):
        try:
            conf = json.loads(open(self.deploy_config_, 'r').read())
            if conf.get('deploy_path'):
                self.deploy_path_ = conf.get('deploy_path')

            self.network_size_ = conf.get('network_size')
            self.cube_port_ = conf.get('cube_port')

            if conf.get("servers").get("ips_info"):
                self.ips_ = [item.get('ip') for _, item in conf.get("servers").get('ips_info').items()]
                self.ip_groups_ = {'default': []}
                for ip in self.ips_:
                    self.ip_groups_['default'].append(['', ip, ip])
            else:
                print("not set ips_info.")
                return False
            # Prepare ansible hosts file
            ansible = conf.get('ansible')
            if not ansible.get('ansible_ssh_pass'):
                print('LoadDeployConfig failed, empty ansible_ssh_pass')
                return False
            self.ansible_ssh_pass = ansible.get('ansible_ssh_pass')
            if ansible.get('ansible_host_file'):
                self.ansible_host_file = ansible.get('ansible_host_file')
            if ansible.get('ansible_ssh_user'):
                self.ansible_ssh_user = ansible.get('ansible_ssh_user')
            self.make_ansible_hosts()

            monitor = conf.get('monitor')
            if monitor.get('cetina_remote_host') is None:
                print('LoadDeployConfig failed, empty cetina_remote_host')
                return False
            self.cetina_remote_host = monitor.get('cetina_remote_host')
            if monitor.get('cetina_remote_port'):
                self.cetina_remote_port = monitor.get('cetina_remote_port')
            if monitor.get('cetina_job_name'):
                self.cetina_job_name = monitor.get('cetina_job_name')
            self.cetina_enable = monitor.get('cetina_enable', False)


        except Exception as e:
            print('LoadDeployConfig failed, catch exception:{0}'.format(e))
            return False
        return True

    # Write ip_groups to ansible hosts file
    def make_ansible_hosts(self):
        with open(self.ansible_host_file, 'w') as fout:
            index = 0
            for city, v in self.ip_groups_.items():
                fout.write('[{0}]\n'.format(city))
                for server in v:
                    public_ip = server[2]
                    line = '{0} ansible_ssh_host={1} ansible_ssh_user={2} ansible_ssh_pass={3}\n'.format(
                        public_ip, public_ip, self.ansible_ssh_user, self.ansible_ssh_pass)
                    fout.write(line)
                    index += 1
                fout.write('\n')
        return

    # Calculate how many nodes are distributed on each machine based on ips and network_size, and the order of distributed nodes
    def cube_distribute(self):
        for node_name, node_info in self.framework_config_info.get("default").get("nodes").items():
            if self.ip_distribute_.get(node_info.get("ip")):
                self.ip_distribute_[node_info.get("ip")].append(node_name)
            else:
                self.ip_distribute_[node_info.get("ip")] = [node_name]

            self.node_distribute_[node_name] = node_info.get("ip")

        return True


    # Version modified by ChatGPT after RunLocalCommandV2
    # where bufsize=1 means to set buffer size to 1, universal_newlines=True means converting output to text mode (i.e., default encoding is UTF-8). Using with statement can automatically close standard output stream.
    # Use end='' parameter to avoid outputting extra newline characters, and call flush=True method immediately to flush buffer each time new output is read. This enables real-time output
    def run_local_command_v3(self, cmd):
        result = ''
        print("cmd:", cmd, flush=True)
        try:
            process = subprocess.Popen(cmd,
                                       shell=True,
                                       stdout=subprocess.PIPE,
                                       stderr=subprocess.STDOUT,
                                       bufsize=1,
                                       universal_newlines=True)
            with process.stdout:
                while True:
                    line = process.stdout.readline()
                    if not line:
                        break
                    result += line
                    print(line, end='', flush=True)

            returncode = process.wait()
            if returncode:
                print('run command:{0} failed, returncode:{1}'.format(cmd, returncode), flush=True)
                # raise subprocess.CalledProcessError(returncode, return_info)
                return False, result
        except Exception as e:
            print('run command:{0} failed, exception:{1}'.format(cmd, e), flush=True)
            return False, result
        return True, result

    def run_local_command(self, cmd):
        return self.run_local_command_v3(cmd)

    def run_ansible_command(self, ip, cmd, mode='shell', fork=1):
        if mode == 'shell':
            acmd = 'ansible {0} -m shell -f {1} -a "{2}" '.format(ip, fork, cmd)
            return self.run_local_command(acmd)
            acmd = 'ansible {0} -m raw -f {1} -a "{2}" '.format(ip, fork, cmd)
            return self.RunLocalCommand(acmd)
        if mode == 'copy':
            acmd = 'ansible {0} -m copy -f {1} -a "{2}" '.format(ip, fork, cmd)
            return self.run_local_command(acmd)
        return False, None

    # Generate a deploy_agent.tar.gz deployment package locally, which will be distributed to each node as a deployment package for a single machine
    def create_deploy_agent_tar(self):
        cmd = '/usr/bin/rm -rf ./deploy/cubenet_deploy_agent && mkdir ./deploy/cubenet_deploy_agent'
        if not self.run_local_command(cmd)[0]:
            return False
        cmd = 'cp -rf ./deploy/bin ./deploy/cubenet_deploy_agent/'
        if not self.run_local_command(cmd)[0]:
            return False
        cmd = 'cp -rf ./deploy/certs ./deploy/cubenet_deploy_agent/'
        if not self.run_local_command(cmd)[0]:
            return False
        cmd = 'cp -rf ./deploy/conf ./deploy/cubenet_deploy_agent/'
        if not self.run_local_command(cmd)[0]:
            return False
        cmd = 'mkdir ./deploy/cubenet_deploy_agent/tool'
        if not self.run_local_command(cmd)[0]:
            return False
        cmd = 'cp -f ./deploy_agent.py  ./deploy/cubenet_deploy_agent/tool/'
        if not self.run_local_command(cmd)[0]:
            return False
        cmd = 'cp -f ./deploy.json  ./deploy/cubenet_deploy_agent/tool/'
        if not self.run_local_command(cmd)[0]:
            return False
        cmd = 'cd ./deploy && rm -f cubenet_deploy_agent.tar.gz &&  tar zcvf cubenet_deploy_agent.tar.gz cubenet_deploy_agent '
        if not self.run_local_command(cmd)[0]:
            return False

        print("create_deploy_agent_tar: ./deploy/cubenet_deploy_agent.tar.gz ok")
        return True

    # Copy the generated cubenet_deploy_agent.tar.gz to specified remote machine or all machines (target_server=all)
    def copy_deploy_agent_tar_to_remote(self, target_server='all'):
        if not self.create_deploy_agent_tar():
            print('create_deploy_agent_tar failed')
            return False

        # First create directory on remote machine
        cmd = 'mkdir -p {0}'.format(self.deploy_path_)
        if not self.run_ansible_command(target_server, cmd, 'shell', 8)[0]:
            return False

        # Copy cubenet_deploy_agent.tar.gz to remote /data/cube_data directory
        cmd = 'src=./deploy/cubenet_deploy_agent.tar.gz  dest={0}'.format(self.deploy_path_)
        if not self.run_ansible_command(target_server, cmd, 'copy', 8)[0]:
            return False
        return True

    # Decompress the generated cubenet_deploy_agent.tar.gz on remote machine
    def decompress_deploy_agent_tar_in_remote(self, target_server='all'):
        # Decompress on remote machine
        cmd = 'cd {0} && tar zxvf ./cubenet_deploy_agent.tar.gz'.format(self.deploy_path_)
        if not self.run_ansible_command(target_server, cmd, 'shell', 8)[0]:
            return False
        return True

    # Start deployment, default is all, or specify specific node node[x]
    def deploy_process(self, target_node='all'):
        target_server = None
        if target_node != 'all':
            target_server = self.node_distribute_.get(target_node)
            if not target_server:
                print('deploy_process {0} failed, not found the owner ip'.format(target_node))
                return False
        else:
            target_server = 'all'
        print("\n-----------begin deploy to target_node:{0} target_server:{1}------------------\n".format(
            target_node, target_server))

        status = self.copy_deploy_agent_tar_to_remote(target_server)
        if not status:
            return False

        status = self.decompress_deploy_agent_tar_in_remote(target_server)
        if not status:
            return False

        # Also need to call remote deploy_agent.py to execute local deployment script: python3 deploy_agent.py --deploy
        if target_server == "all":
            for nd in self.node_distribute_:
                cmd = 'cd {0}/cubenet_deploy_agent/tool && python3 deploy_agent.py --deploy --protocol={1}  --host_ip={2}'.format(
                    self.deploy_path_, self.cmdargs.protocol, self.node_distribute_[nd])
                if not self.run_ansible_command(self.node_distribute_[nd], cmd, 'shell', 8)[0]:
                    return False
        else:
            cmd = 'cd {0}/cubenet_deploy_agent/tool && python3 deploy_agent.py --deploy --protocol={1}'.format(
                self.deploy_path_, self.cmdargs.protocol)
            if not self.run_ansible_command(target_server, cmd, 'shell', 8)[0]:
                return False

        print("\n-----------end deploy to target_node:{0} target_server:{1}------------------\n".format(
            target_node, target_server))
        return True

    # Start node, call remote deploy_agent.py script to execute: python3 deploy_agent.py --start target_node
    def start_node(self, target_node='all'):
        print('\n-----------begin start_node target_node:{0}------------------\n'.format(target_node))
        target_server = None
        if target_node != 'all':
            target_server = self.node_distribute_.get(target_node)
            if not target_server:
                print('start_node {0} failed, not found the owner ip'.format(target_node))
                return False
        else:
            target_server = 'all'

        if target_server == 'all' and len(self.node_distribute_) > 500:
            # start seeds first, in deploy_agent.py seeds is node0 ~ node3
            seeds_server = []
            node0_server = self.node_distribute_.get('node0')
            node1_server = self.node_distribute_.get('node1')
            node2_server = self.node_distribute_.get('node2')
            node3_server = self.node_distribute_.get('node3')
            if node0_server not in seeds_server:
                seeds_server.append(node0_server)
            if node1_server not in seeds_server:
                seeds_server.append(node1_server)
            if node2_server not in seeds_server:
                seeds_server.append(node2_server)
            if node3_server not in seeds_server:
                seeds_server.append(node3_server)

            print('start seeds server first')
            for seeds_target_server in seeds_server:
                cmd = 'cd {0}/cubenet_deploy_agent/tool && python3 deploy_agent.py --start {1} --host_ip={2}'.format(
                    self.deploy_path_, target_node, seeds_target_server)
                if not self.run_ansible_command(seeds_target_server, cmd, 'shell', 4)[0]:
                    return False

            print('start !seeds nodes, step 100 nodes, each step sleep 1min')
            step_size = 0
            left_sever = len(self.ips_) - 1
            for ts in self.ips_:
                if ts in seeds_server:
                    continue
                node_list = self.ip_distribute_.get(ts)
                if step_size > 100:
                    print("\nwait 60seconds, then continue, left servers:{0}...\n".format(left_sever))
                    time.sleep(60)
                    step_size = 0

                step_size += len(node_list)
                left_sever -= 1

                cmd = 'cd {0}/cubenet_deploy_agent/tool && python3 deploy_agent.py --start {1} --host_ip={2}'.format(
                    self.deploy_path_, target_node, ts)
                if not self.run_ansible_command(ts, cmd, 'shell', 4)[0]:
                    return False

        else:  # != all or nodes_size <= 500
            for ts in self.ips_:
                cmd = 'cd {0}/cubenet_deploy_agent/tool && python3 deploy_agent.py --start {1} --host_ip={2}'.format(
                    self.deploy_path_, target_node, ts)

                print("===={}".format(cmd))
                if not self.run_ansible_command(ts, cmd, 'shell', 4)[0]:
                    return False

        print('\n-----------end start_node target_node:{0}------------------\n'.format(target_node))
        return True

    # Stop node, call remote deploy_agent.py script to execute: python3 deploy_agent.py --stop target_node
    def stop_node(self, target_node='all'):
        print('\n-----------begin stop_node target_node:{0}------------------\n'.format(target_node))
        target_server = None
        if target_node != 'all':
            target_server = self.node_distribute_.get(target_node)
            if not target_server:
                print('stop_node {0} failed, not found the owner ip'.format(target_node))
                return False
        else:
            target_server = 'all'

        if target_server == 'all':
            for ip in self.ip_distribute_:
                cmd = 'cd {0}/cubenet_deploy_agent/tool && python3 deploy_agent.py --stop {1} --host_ip={2}'.format(
                    self.deploy_path_, target_node, ip)
                if not self.run_ansible_command(target_server, cmd, 'shell', 32)[0]:
                    return False
        else:
            cmd = 'cd {0}/cubenet_deploy_agent/tool && python3 deploy_agent.py --stop {1} --host_ip={2}'.format(
                self.deploy_path_, target_node, target_server)
            if not self.run_ansible_command(target_server, cmd, 'shell', 32)[0]:
                return False

        print('\n-----------end stop_node target_node:{0}------------------\n'.format(target_node))
        return True

    # Check node running status
    def status_node(self, target_node='all'):
        print('\n-----------begin status_node target_node:{0}------------------\n'.format(target_node))
        target_server = None
        total_num = self.network_size_
        node_index, cmd = '', ''
        if target_node != 'all':
            target_server = self.node_distribute_.get(target_node)
            if not target_server:
                print('status_node {0} failed, not found the owner ip'.format(target_node))
                return False
            total_num = 1
            node_index = int(target_node[4:])
            cmd = "ps -ef |grep -w 'p2p_node:{0}' |grep -v grep ".format(node_index)
        else:
            target_server = 'all'
            cmd = "ps -ef |grep 'p2p_node:' |grep -v grep "

        status, result = self.run_ansible_command(target_server, cmd, 'shell', 64)
        sp_result = result.split('\n')
        alive_num = 0
        alive_nodes = []
        for line in sp_result:
            if line.find('p2p_node:') != -1:
                if line[-1] == '\n':
                    line = line[:-1]
                node_index = int(line[line.find('p2p_node:'):].split(':')[1])
                alive_nodes.append(node_index)
                alive_num += 1

        if not status or (alive_num != total_num):
            print('status_node failed, alive_num:{0} total_num:{1}'.format(alive_num, total_num))
            if target_node == 'all':
                for i in range(self.network_size_):
                    if i not in alive_nodes:
                        print("node{} not running".format(i))
            return False

        print("\n{0}:{1} is running".format(target_node, alive_num))
        print('\n-----------end status_node target_node:{0}------------------\n'.format(target_node))
        return True

    def generate_framework_json(self):
        with open(self.deploy_config_, "r") as f:
            data = json.load(f)
        self.generate_framework_config_from_deploy_json(data)


    def run_case_file(self, position_args, args_dict):
        target = args_dict.get("case_id")
        target_cases = target.split(",")
        module_name = "P2PTestCase"
        status = True
        for case_name in target_cases:
            file_path = "cases/{}.py".format(case_name)
            try:
                logger_.info(f"start run case[{case_name}].")
                spec = importlib.util.spec_from_file_location(module_name, file_path)
                module = importlib.util.module_from_spec(spec)
                sys.modules[module_name] = module
                spec.loader.exec_module(module)
                client = getattr(module, module_name)()
                status = client.run(*position_args, **args_dict)
                if status:
                    print(f"run case[{case_name}] success!")
                else:
                    print(f"run case[{case_name}] fail!")
                    status = False
                logger_.info(f"end run case[{case_name}].")
            except Exception as e:
                status = False
                error_stack = traceback.format_exc()
                print(f"run case[{case_name}] fail!, error: {error_stack}")
                logger_.error(f"import and run case[{case_name}] error: {e}, error_stack: {error_stack}")
                time.sleep(5)
        return status


    def run_function_case(self, args_dict, position_args):
        target, is_init = args_dict.get("case_id"), args_dict.get("is_init")
        if not is_case_register(target):
            return self.run_case_file(position_args, args_dict)

        target_cases = target.split(",")
        with open('./case.json', "r") as f:
            cases = json.loads(f.read())
        if target == "all":
            target_cases = [case[0] for case in sorted(cases.items(), key=lambda item: item[1]['order']) if
                            case[1]['enable']]
            if not is_init:
                target_cases = target_cases[2:]
        self.report = ResultReport(target_cases)
        self.report.case_summary.start_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        status = True
        for case_id in target_cases:
            self.report.case_result[case_id].start_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
            self.report.current_case = case_id
            logger_.info(f"current case is [{case_id}]!")
            if not cases.get(case_id):
                logger_.error(f"case_id[{case_id}] is not in case.json!")
                self.report.case_result[case_id].end_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
                continue
            module_name = "P2PTestCase"
            file_path = "cases/{}".format(cases.get(case_id).get("path"))
            self.report.case_result[case_id].case_file = file_path
            try:
                logger_.info(f"start run case[{case_id}].")
                spec = importlib.util.spec_from_file_location(module_name, file_path)
                module = importlib.util.module_from_spec(spec)
                sys.modules[module_name] = module
                spec.loader.exec_module(module)
                client = getattr(module, module_name)()
                status = client.run(*position_args, **args_dict)
                if status:
                    print(f"run case[{case_id}] success!")
                    self.report.case_result[case_id].exec_status = ExecStatus.exec_success.value
                else:
                    print(f"run case[{case_id}] fail!")
                    status = False
                    self.report.case_result[case_id].exec_status = ExecStatus.exec_fail.value
                logger_.info(f"end run case[{case_id}].")
                self.report.case_result[case_id].end_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
                time.sleep(5)
            except Exception as e:
                print(f"run case[{case_id}] fail!")
                status = False
                self.report.case_result[case_id].exec_status = ExecStatus.exec_fail.value
                self.report.case_result[case_id].end_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
                error_stack = traceback.format_exc()
                logger_.error(f"import and run case[{case_id}] error: {e}, error_stack: {error_stack}")
            time.sleep(5)

        self.report.case_summary.end_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        return status

    def run_function(self, args, position_args):
        args_dict = vars(args)
        return self.run_function_case(args_dict, position_args)


def is_case_register(case_id):
    case = case_id.split(",")[0]
    with open('./case.json', "r") as f:
        cases = json.loads(f.read())
    return cases.get(case) or case == "all"


def main(parser):
    args, position_args = parser.parse_known_args()
    # args  = parser.parse_args()

    config = args.config
    dm = DeployMaster(deploy_config=config, cmdargs=args)

    if args.deploy:
        if not dm.init_deploy_master():
            return

        target_node = args.deploy
        dm.deploy_process(target_node=target_node)
        return

    if args.start:
        if not dm.init_deploy_master():
            return

        target_node = args.start
        dm.start_node(target_node=target_node)
        return

    if args.stop:
        if not dm.init_deploy_master():
            return

        target_node = args.stop
        dm.stop_node(target_node=target_node)
        return

    if args.generate_framework:
        if not dm.init_deploy_config():
            return

        dm.generate_framework_json()
        return

    if args.status:
        if not dm.init_deploy_master():
            return

        target_node = args.status
        dm.status_node(target_node=target_node)
        return

    if args.case_id:
        if not dm.init_deploy_master():
            return

        status = dm.run_function(args, position_args)
        print(f"current exec status: {status}.")
        if is_case_register(args.case_id):
            print("32323")
            dm.report.calc_case_result()
            dm.report.generate_xml()

        print("11111")
        if not status:
            sys.exit(1)
        return

    parser.print_help()
    return

def str2bool(v):
    if isinstance(v, bool):
        return v
    if v.lower() in ('yes', 'true', 't', 'y', '1'):
        return True
    elif v.lower() in ('no', 'false', 'f', 'n', '0'):
        return False
    else:
        raise argparse.ArgumentTypeError('Boolean value expected.')


if __name__ == '__main__':
    arg_parser = argparse.ArgumentParser()
    arg_parser.description = 'p2p_node deploy master tool'
    arg_parser.add_argument('--config', default='./deploy.json', help='deploy config json, default is ./deploy.json')
    arg_parser.add_argument('--test', action='store_true', help='check work befor deploy runing ok or not')
    arg_parser.add_argument('--deploy', help='deploy to remote nodes, choices in [ all, node[x] ]')
    arg_parser.add_argument('--start', help='start nodes, choices in [ all, node[x] ]')
    arg_parser.add_argument('--stop', help='stop nodes, choices in [ all, node[x] ]')
    arg_parser.add_argument('--status', help='query running status of nodes, choices in [ all, node[x] ]')
    arg_parser.add_argument('--user', default='root', help='user name used to run ansible command line')
    arg_parser.add_argument('--protocol', default='noise_tcp', help='change protocol, choices in [noise_tcp, ssl, quic]')
    # function test
    arg_parser.add_argument('--case_id', help='operations to case, choices caseid in case.json [case01/case01,case02/all]')
    arg_parser.add_argument('--is_init', type=str2bool, nargs='?', const=True, default=False, help='Indicate if initialization is true or false')
    arg_parser.add_argument('--generate_framework', default="", help='start nodes, choices in [ all, node[x] ]')

    main(arg_parser)
