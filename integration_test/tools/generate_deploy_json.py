# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import json
import argparse
import secrets

def generate_deploy_config(parser_args):
    args, position_args = parser_args.parse_known_args()
    deploy_file_path = args.deploy_file
    with open(deploy_file_path, 'r') as f:
        data = json.load(f)
    data['servers']['ips_info'] = {}
    network_size = args.network_size
    ips_info = data['servers']['ips_info']
    node_index_start = args.node_index
    msg_range = args.msg_range
    base_port = args.base_port
    is_bnt = args.is_bnt
    base_admin_port = args.base_admin_port
    base_framework_port = args.base_framework_port
    ips = args.ips.split(",")
    ports = args.ports.split(",")
    admin_ports = args.admin_ports.split(",")
    framework_ports = args.framework_ports.split(",")
    data['network_size'] = network_size
    if args.ports and len(ports) != len(ips):
        print(f"check ip and port num! ports:{args.ports}, ips:{ips}")
        return
    if args.admin_ports and len(admin_ports) != len(ips):
        print(f"check ip and admin_port num! admin_ports:{args.admin_ports}, ips:{ips}")
        return
    if args.framework_ports and len(framework_ports) != len(ips):
        print(f"check ip and framework_port num! framework_ports:{args.framework_ports}, ips:{ips}")
        return
    current_ip_index = 0
    for i in range(network_size):
        node_index = node_index_start + i
        node_name = f"node{node_index}"
        if current_ip_index == len(ips):
            current_ip_index = 0
        port = base_port + node_index if not args.ports else ports[current_ip_index]
        admin_port = admin_ports[current_ip_index] if args.admin_ports else ((base_admin_port + node_index) if not is_bnt else base_admin_port)
        framework_port = framework_ports[current_ip_index] if args.framework_ports else ((base_framework_port + node_index) if not is_bnt else base_framework_port)

        ips_info[node_name] = {
            "current_msg_id": node_index * msg_range,
            "end_msg_id": (node_index + 1) * msg_range - 1,
            "host": f"http://{ips[current_ip_index]}:{framework_port}",
            "ip": ips[current_ip_index],
            "port": port,
            "admin_port": admin_port,
            "framework_port": framework_port,
            "nid": secrets.token_hex(32),
            "deploy_path": f"{data['deploy_path']}/{node_name}"
        }
        current_ip_index = current_ip_index + 1


    print(json.dumps(data, indent=4))
    with open(deploy_file_path, 'w') as f:
        json.dump(data, f, indent=4)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.description = 'generate deploy json'
    parser.add_argument('--network_size', default=4, type=int, help='network_size')
    parser.add_argument('--ips', default="127.0.0.1", help='ips')
    parser.add_argument('--ports', default="", help='ports')
    parser.add_argument('--admin_ports', default="", help='admin_ports')
    parser.add_argument('--framework_ports', default="", help='framework_ports')
    parser.add_argument('--base_port', default=19250, type=int, help='base_port')
    parser.add_argument('--base_admin_port', default=39250, type=int, help='base_admin_port')
    parser.add_argument('--base_framework_port', default=29250, type=int, help='base_framework_port')
    parser.add_argument('--is_bnt', default=0, type=int, help='is_bnt')
    parser.add_argument('--msg_range', default=10000000, type=int, help='msg_range')
    parser.add_argument('--node_index', default=0, type=int, help='node_index')
    parser.add_argument('--deploy_file', default="../deploy.json", help='deploy_file')

    generate_deploy_config(parser)
