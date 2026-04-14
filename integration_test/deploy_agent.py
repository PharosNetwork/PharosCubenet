#!/usr/bin/env python3
# -*- coding:utf8 -*-
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import pdb
import os
import copy
import socket
import json
import shutil
import subprocess
import random
import socket
import csv
import argparse
import time

"""
deploy_config:
{
    "network_size":11,
    "deploy_path": "/data/p2p_node",
    "cube_port":19230,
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

Note: If IPs are provided, directly use the IP list; Otherwise parse the IP list from CSV file
"""


class DeployAgent(object):

    def __init__(self, cmdargs, cluster_name="default"):
        self.host_public_ip_ = cmdargs.host_ip
        self.cmdargs = cmdargs
        self.cluster_name = cluster_name
        self.framework_config = '../conf/framework.json'
        self.deploy_path_ = '/data/p2p_node'  # Deployment directory, where nodes are finally copied and executed
        self.seeds_ = []  # Seed node list, [{"nid": "", "ip":"", "port":xx}]
        self.framework_conf = {}
        self.ips_ = []  # Machine IP list
        self.node_distribute_ = {  # Node distribution, which machine each node should be located on
            # 'node0': 'ip1',
            # 'node2': 'ip2',
        }
        self.ip_distribute_ = {  # Machine distribution, which nodes are distributed on each machine
            # 'ip1': [],
            # 'ip2': [],
        }
        self.init_framework_conf()

    def init_framework_conf(self):
        with open(self.framework_config, 'r') as f:
            try:
                all_framework_config_str = f.read()
                all_framework_config = json.loads(all_framework_config_str)
            except Exception as e:
                raise Exception(f"all_framework_config json load error: {e}")
        self.framework_conf = all_framework_config.get(self.cluster_name)

    def init_deploy_agent(self):
        try:
            self.deploy_path_ = self.framework_conf.get("deploy").get("deploy_path")
            self.ips_ = [item.get('ip') for _, item in self.framework_conf.get('nodes').items()]

            # Calculate which nodes on each machine; calculate which machine each node is assigned to
            if not self.cube_distribute():
                return False

        except Exception as e:
            print('LoadDeployConfig failed, catch exception:{0}'.format(e))
            return False
        return True

    # Calculate how many nodes distributed on each machine based on ips and network_size, and the order of distributed nodes
    def cube_distribute(self):
        for node_name, node_info in self.framework_conf.get("nodes").items():
            if self.ip_distribute_.get(node_info.get("ip")):
                self.ip_distribute_[node_info.get("ip")].append(node_name)
            else:
                self.ip_distribute_[node_info.get("ip")] = [node_name]

            self.node_distribute_[node_name] = node_info.get("ip")

        return True

    def generate_hex_nid(self, node_name=None):
        hex_nid = self.framework_conf.get("nodes").get(node_name).get("nid")
        return hex_nid

    def get_p2p_port(self, node_name):
        port = self.framework_conf.get("nodes").get(node_name).get("port")
        return port

    def get_p2p_framework_port(self, node_name):
        port = self.framework_conf.get("nodes").get(node_name).get("framework_port")
        return port

    def get_p2p_admin_port(self, node_name):
        port = self.framework_conf.get("nodes").get(node_name).get("admin_port")
        return port

    def generate_cubenet_conf(self, node_name):
        cubenet_conf_template = os.path.join(self.deploy_path_, './cubenet_deploy_agent/conf/cubenet.conf')

        # Need to ensure these directories exist before calling
        node_path = os.path.join(self.deploy_path_, node_name)  # /data/p2p_node/node0
        p2p_conf_path = os.path.join(node_path, './conf/p2p.conf')
        new_cubenet_conf_path = os.path.join(node_path, './conf/cubenet.conf')
        cubenet_obj = json.loads(open(cubenet_conf_template, 'r').read())
        # modify cubenet.conf
        p2p_obj = cubenet_obj.get('cubenet').get('p2p')
        # modify nid
        p2p_obj['nid'] = self.generate_hex_nid(node_name)
        # modify host
        # protocol = p2p_obj['host'][0].get('protocol') or 'ssl'
        protocol = self.cmdargs.protocol
        p2p_obj.pop('host')
        p2p_obj['host'] = [
            {"protocol": protocol, "ip": "0.0.0.0", "port": self.get_p2p_port(node_name) }]
        # modify seeds
        p2p_obj.pop('seeds')
        seeds = []
        for _, node_info in self.framework_conf.get('nodes').items():
            seeds.append({
                "protocol": protocol,
                "ip": node_info.get('ip'),
                "port": node_info.get('port'),
                "nid": node_info.get('nid')
            })

        p2p_obj['seeds'] = seeds
        # modify http
        admin_obj = cubenet_obj.get('cubenet').get('admin')
        http_server_obj = admin_obj.get('http_server')
        for item in http_server_obj:
            if item.get('server_cert'):
                item['status'] = False  # disable https
            else:
                item['status'] = True  # enable http
                # http port is uniformly added to p2p port by adding 2000, need to ensure < 65535
                item['server_port'] = self.get_p2p_admin_port(node_name)

        # modify cube_data
        cube_data_obj = admin_obj.get('cube_data_server')
        cube_data_obj["status"] = False
        cube_data_obj["ip"] = self.node_distribute_.get('node0')  # cube_data is deployed on node0 by default

        # modify metrics
        metrics_obj = cubenet_obj.get('cubenet').get('metrics')
        metrics_obj['cetina_enable'] = False
        metrics_obj['cetina_job_name'] = 'cubenet_test_task3'

        open(new_cubenet_conf_path, 'w').write(json.dumps(cubenet_obj, indent=4))
        print('generate new cubenet.conf:{0}'.format(new_cubenet_conf_path), flush=True)
        cubenet_obj["cubenet"]["p2p_node"] = copy.deepcopy(admin_obj)
        p2p_node_obj = cubenet_obj.get('cubenet').get('p2p_node')
        for item in p2p_node_obj.get("http_server"):
            if not item.get('server_cert'):
                item['status'] = True
                item['framework_server_port'] = self.get_p2p_framework_port(node_name)
        open(p2p_conf_path, 'w').write(json.dumps(cubenet_obj, indent=4))
        print('generate new p2p_conf_path:{0}'.format(new_cubenet_conf_path), flush=True)
        return

    # Generate all files for a specific nodex (including configuration and binary)
    def generate_node(self, node_name):
        node_path = os.path.join(self.deploy_path_, node_name)  # /data/p2p_node/node0
        if os.path.exists(node_path):
            shutil.rmtree(node_path)  # First forcibly delete /data/p2p_node/node0
        os.mkdir(node_path)  # Then create directory /data/p2p_node/node0
        print('mkdir {0}'.format(node_path), flush=True)

        # conf directory
        os.mkdir(os.path.join(node_path, './conf'))
        print('mkdir {0}'.format(os.path.join(node_path, './conf')), flush=True)
        shutil.copyfile(os.path.join(self.deploy_path_, './cubenet_deploy_agent/conf/log.conf'),
                        os.path.join(node_path, './conf/log.conf'))
        print('copy ./cubenet_deploy_agent/conf/log.conf to {0}'.format(os.path.join(node_path, './conf/log.conf')),
              flush=True)
        self.generate_cubenet_conf(node_name)  # generate cubenet.conf

        # log directory
        os.mkdir(os.path.join(node_path, './log'))
        print('mkdir {0}'.format(os.path.join(node_path, './log')), flush=True)

        # bin directory
        os.mkdir(os.path.join(node_path, './bin'))
        print('mkdir {0}'.format(os.path.join(node_path, './bin')), flush=True)
        shutil.copyfile(os.path.join(self.deploy_path_, './cubenet_deploy_agent/bin/p2p_node'),
                        os.path.join(node_path, './bin/p2p_node'))
        print('copy ./cubenet_deploy_agent/bin/p2p_node to {0}'.format(os.path.join(node_path, './bin/p2p_node')),
              flush=True)
        # copy owner and group
        st = os.stat(os.path.join(self.deploy_path_, './cubenet_deploy_agent/bin/p2p_node'))
        os.chown(os.path.join(node_path, './bin/p2p_node'), st.st_uid, st.st_gid)
        os.chmod(os.path.join(node_path, './bin/p2p_node'), st.st_mode)  # keep executable x permission
        run_cube_node_sh = os.path.join(node_path, './bin/.start.sh')
        with open(run_cube_node_sh, 'w') as fout:
            branch = os.environ.get("branch", "")
            line = f'nohup ./p2p_node --preconf true --index {node_name.replace("node", "")} > std.log 2>&1 &\n'
            if branch:
                line = f'nohup ./p2p_node --preconf true --branch {branch} --index {node_name.replace("node", "")} > std.log 2>&1 &\n'
            fout.write(line)

        # certs directory
        shutil.copytree(os.path.join(self.deploy_path_, './cubenet_deploy_agent/certs'),
                        os.path.join(node_path, './certs'))  # copy entire certs directory
        print('copy ./cubenet_deploy_agent/certs dir to {0}'.format(os.path.join(node_path, './certs')), flush=True)

        return

    def generate_all_node(self):
        node_list = self.ip_distribute_.get(self.host_public_ip_)
        if not node_list:
            print("generate_all_node failed, empty node_list", flush=True)
            return False

        print("\n-----------host_ip:{0} begin deploy_process node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)

        for node_name in node_list:
            node_path = os.path.join(self.deploy_path_, node_name)  # /data/p2p_node/node0
            print('---- Generate Files for {0} ----'.format(node_name), flush=True)
            self.generate_node(node_name)
            print('---- Generate Files for {0} done, dir:{1} ----\n'.format(node_name, node_path), flush=True)

        print("\n-----------host_ip:{0} end deploy_process node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)
        return True

    # Version modified by ChatGPT after RunLocalCommandV2 (deploy_master.py)
    # where bufsize=1 means to set buffer size to 1, universal_newlines=True means converting output to text mode (i.e., default encoding is UTF-8). Using with statement can automatically close standard output stream.
    # Use end='' parameter to avoid outputting extra newline characters, and call flush=True method immediately to flush buffer each time new output is read. This enables real-time output
    def run_local_command(self, cmd):
        print("cmd:", cmd, flush=True)
        try:
            return_info = subprocess.Popen(cmd,
                                           shell=True,
                                           stdout=subprocess.PIPE,
                                           stderr=subprocess.STDOUT,
                                           bufsize=1,
                                           universal_newlines=True)
            with return_info.stdout:
                while True:
                    line = return_info.stdout.readline()
                    if not line:
                        break
                    print(line, end='', flush=True)

            returncode = return_info.returncode
            if returncode:
                # raise subprocess.CalledProcessError(returncode, return_info)
                return False
        except Exception as e:
            print('run command:{0} failed, exception:{1}'.format(cmd, e), flush=True)
            return False
        return True

    # Local deployment, generate node files belonging to the local machine
    def deploy_process(self):
        return self.generate_all_node()

    # Update binary file p2p_node
    def update_binary(self):
        node_list = self.ip_distribute_.get(self.host_public_ip_)
        if not node_list:
            print("update_binary failed, empty node_list", flush=True)
            return False

        print("\n-----------host_ip:{0} begin update_binary node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)

        for node_name in node_list:
            node_path = os.path.join(self.deploy_path_, node_name)  # /data/p2p_node/node0
            if not os.path.exists(node_path):
                print('path:{0} not exist'.format(node_path), flush=True)
                return False

            # bin directory
            shutil.copyfile('./bin/p2p_node', os.path.join(node_path, './bin/p2p_node'))
            print('copy ./bin/p2p_node to {0}'.format(os.path.join(node_path, './bin/p2p_node')), flush=True)
            # copy owner and group
            st = os.stat('./bin/p2p_node')
            os.chown(os.path.join(node_path, './bin/p2p_node'), st.st_uid, st.st_gid)
            os.chmod(os.path.join(node_path, './bin/p2p_node'), st.st_mode)  # keep executable x permission

        print("\n-----------host_ip:{0} end update_binary node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)
        return True

    # Start all nodes belonging to the machine (target_node=all) or specified node
    def start_node(self, target_node='all'):
        print("self.host_public_ip_:", self.host_public_ip_)
        print("self.ip_distribute_:", self.ip_distribute_)
        node_list = self.ip_distribute_.get(self.host_public_ip_)
        if not node_list:
            print("start_node {0} failed, empty node_list".format(target_node), flush=True)
            return False
        if target_node != 'all':
            if target_node not in node_list:
                print('start_node failed, target_node:{0} not found'.format(target_node), flush=True)
                return False
            node_list = [target_node]  # only contain target_node

        print("\n-----------host_ip:{0} begin start_node node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)

        for node_name in node_list:
            node_path = os.path.join(self.deploy_path_, node_name)  # /data/p2p_node/node0
            if not os.path.exists(node_path):
                print('path:{0} not exist'.format(node_path), flush=True)
                return False

            cmd = 'cd {0}/bin && /usr/bin/rm -rf ./log/cubenet*.log && sh .start.sh '.format(node_path)
            self.run_local_command(cmd)
            time.sleep(0.5)

        print("\n-----------host_ip:{0} end start_node node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)
        return True

    # Stop all nodes belonging to the machine (target_node=all) or specified node
    def stop_node(self, target_node='all'):
        node_list = self.ip_distribute_.get(self.host_public_ip_)
        if not node_list:
            print("stop_node {0} failed, empty node_list".format(target_node), flush=True)
            return False
        if target_node != 'all':
            if target_node not in node_list:
                print('stop_node failed, target_node:{0} not found'.format(target_node), flush=True)
                return False
            node_list = [target_node]  # only contain target_node

        print("\n-----------host_ip:{0} begin stop_node node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)

        if target_node == 'all':
            cmd = "ps -ef |grep 'p2p_node:' |grep -v grep |awk -F ' ' '{{print $2}}' |xargs kill -9  "
            self.run_local_command(cmd)
        else:
            for node_name in node_list:
                node_index = int(node_name[4:])
                node_path = os.path.join(self.deploy_path_, node_name)  # /data/p2p_node/node0
                if not os.path.exists(node_path):
                    print('path:{0} not exist'.format(node_path), flush=True)
                    return False

                # Note the escaping {{}}; using grep -w for exact matching, avoiding cases like grep p2p_node:2 also matching p2p_node:21
                cmd = "ps -ef |grep -w 'p2p_node:{}' |grep -v grep |awk -F ' ' '{{print $2}}' |xargs kill -9  ".format(
                    node_index)
                self.run_local_command(cmd)

        print("\n-----------host_ip:{0} end stop_node node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)
        return True

    # Modify network connection mode of all nodes on this machine: full/partial
    def change_mesh(self, mesh='full', max_in_degree_nodes=None, max_out_degree_nodes=None):
        node_list = self.ip_distribute_.get(self.host_public_ip_)
        if not node_list:
            print('change_mesh failed, empty node_list', flush=True)
            return False

        print("\n-----------host_ip:{0} begin change_mesh node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)

        for node_name in node_list:
            node_path = os.path.join(self.deploy_path_, node_name)  # /data/p2p_node/node0
            if not os.path.exists(node_path):
                print('path:{0} not exist'.format(node_path), flush=True)
                return False
            cubenet_conf_path = os.path.join(node_path, './conf/cubenet.conf')
            cubenet_conf = json.loads(open(cubenet_conf_path, 'r').read())
            cubenet_conf['cubenet']['p2p']['routing_options']['mesh'] = mesh
            if max_in_degree_nodes and max_out_degree_nodes:
                cubenet_conf['cubenet']['p2p']['routing_options']['max_in_degree_nodes'] = int(max_in_degree_nodes)
                cubenet_conf['cubenet']['p2p']['routing_options']['max_out_degree_nodes'] = int(max_out_degree_nodes)
            open(cubenet_conf_path, 'w').write(json.dumps(cubenet_conf, indent=4))
            print('update {} mesh:{} max_in_degree_nodes:{}, max_out_degree_nodes:{}'.format(
                cubenet_conf_path, mesh, max_in_degree_nodes, max_out_degree_nodes))

        print("\n-----------host_ip:{0} end change_mesh node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)
        return True

    # Execute log-related commands in log directory of specified nodes or all nodes
    def run_log_command(self, command, target_node='all'):
        node_list = self.ip_distribute_.get(self.host_public_ip_)
        if not node_list:
            print("run_log_command {0} failed, empty node_list".format(target_node), flush=True)
            return False
        if target_node != 'all':
            if target_node not in node_list:
                print('run_log_command failed, target_node:{0} not found'.format(target_node), flush=True)
                return False
            node_list = [target_node]  # only contain target_node

        print("\n-----------host_ip:{0} begin run_log_command node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)

        for node_name in node_list:
            node_path = os.path.join(self.deploy_path_, node_name)  # /data/p2p_node/node0
            if not os.path.exists(node_path):
                print('path:{0} not exist'.format(node_path), flush=True)
                return False

            cmd = 'cd {0}/log &&  {1} '.format(node_path, command)
            status = self.run_local_command(cmd)
            print('cmd status={}\n'.format(status), flush=True)
            # time.sleep(0.1)

        print("\n-----------host_ip:{0} end run_log_command node_list:{1}------------------\n".format(
            self.host_public_ip_, node_list),
            flush=True)
        return True


# end class DeployAgent


def main(parser):
    args = parser.parse_args()

    da = DeployAgent(cmdargs=args)

    # Complete deployment of local nodes
    if args.deploy:
        if not da.init_deploy_agent():
            return
        da.deploy_process()
        return

    # Only update binary
    if args.update_bin:
        if not da.init_deploy_agent():
            return
        da.update_binary()
        return

    # Start specified nodes or all nodes
    if args.start:
        if not da.init_deploy_agent():
            return
        target_node = args.start
        da.start_node(target_node=target_node)
        return

    # Stop specified nodes or all nodes
    if args.stop:
        if not da.init_deploy_agent():
            return
        target_node = args.stop
        da.stop_node(target_node=target_node)
        return

    # Modify network connection mode of specified nodes or all nodes
    if args.changemesh:
        if not da.init_deploy_agent():
            return
        mesh = args.changemesh
        max_in_degree_nodes = args.max_in_degree_nodes
        max_out_degree_nodes = args.max_out_degree_nodes
        da.change_mesh(mesh, max_in_degree_nodes, max_out_degree_nodes)
        return

    # Execute log-related commands in log directory of specified nodes or all nodes
    if args.lognode:
        if not da.init_deploy_agent():
            return
        target_node = args.lognode
        command = args.logcmd
        da.run_log_command(command, target_node)
        return

    parser.print_help()
    return


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.description = 'p2p_node deploy agent tool'
    parser.add_argument('--config', default='./deploy.json', help='deploy config json')
    parser.add_argument('--deploy', action='store_true', help='generate cube_nodes belong to local host')
    parser.add_argument('--update_bin', action='store_true', help='only replace binary')
    parser.add_argument('--start', help='start nodes, choices in [ all, node[x] ], all meaning all nodes of local host')
    parser.add_argument('--stop', help='stop nodes, choices in [ all, node[x] ], all meaning all nodes of local host')
    parser.add_argument('--changemesh', help='change mesh type, choices: [full, partial]')
    parser.add_argument('--protocol', default='noise_tcp',
                        help='change protocol, choices in [noise_tcp, ssl, quic]')
    parser.add_argument('--host_ip', default='127.0.0.1', help='current host ip')
    parser.add_argument('--user', default='root',
                        help='user name used to run ansible command line')
    parser.add_argument('--max_in_degree_nodes', help='if mesh is partial, set max_in_degree_nodes')
    parser.add_argument('--max_out_degree_nodes', help='if mesh is partial, set max_out_degree_nodes')
    # log search: cd node[x]/log, then run cmd
    parser.add_argument('--lognode',
                        help='do log search of nodes, choices in [ all , node[x] ], all meaning all nodes of local host')
    parser.add_argument('--logcmd', help='log search cmd in node[x]/log dir')

    main(parser)