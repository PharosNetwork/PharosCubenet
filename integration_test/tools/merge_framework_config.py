# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import json
import argparse


def merge_config(last_config, new_config, hosts):
    with open(last_config, "r") as f:
        last_config_info = json.load(f)
    with open(new_config, "r") as f:
        new_config_info = json.load(f)
    for k, v in last_config_info['default']["nodes"].items():
        new_config_info['default']['nodes'][k] = v
    with open(new_config, "w") as f:
        json.dump(new_config_info, f, indent=4)

    base_str = "[default]\n"
    for k, v in new_config_info['default']["nodes"].items():
        item = f"{v.get('ip')} ansible_ssh_host={v.get('ip')} ansible_ssh_user={new_config_info.get('default').get("connection").get("ansible_ssh_user")} ansible_ssh_pass={new_config_info.get('default').get("connection").get("ansible_ssh_pass")}"
        base_str = base_str + f"{item}\n"
    with open(hosts, 'w') as f:
        f.write(base_str)




if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.description = 'merge framework json'
    parser.add_argument('--last_config', default="../deploy/conf/framework_last.json", help='last_config_path')
    parser.add_argument('--new_config', default="../deploy/conf/framework.json", help='new_config_path')
    parser.add_argument('--hosts', default="../hosts", help='hosts')
    args, position_args = parser.parse_known_args()
    merge_config(args.last_config, args.new_config, args.hosts)