#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

job_name=$1
NODES=`kubectl get pod -o wide | grep $job_name  | awk '{match($1, /node-node([0-9]+)/, a); print a[1], $0}' | sort -k1n | grep -Eo ' [0-9]+\.[0-9]+\.[0-9]+\.[0-9]+' | sed 's/^ //'`
# NODES=`kubectl get svc | grep $job_name | awk '{print $3}'`
cubenet_p2p_node_port=29250

hosts_file=./hosts
cat /dev/null > $hosts_file

# Check if environment variable exists
if [ -z "${ANSIBLE_SSH_PASS}" ]; then
    echo "Warning: Environment variable ANSIBLE_SSH_PASS is not set, please set it first!"
    exit 1
fi

deploy_config_name="../deploy.json"
tmp_file="../deploy.json.tmp"
jq  ".network_size = 0 | .servers.ips = [] | .cube_port = $cubenet_p2p_node_port" $deploy_config_name  > $tmp_file
mv -f $tmp_file $deploy_config_name

for NodeIP in ${NODES[@]}; do
    echo $NodeIP
    jq  ".network_size += 1 | .servers.ips += [\"$NodeIP\"]" $deploy_config_name  > $tmp_file
    mv -f $tmp_file $deploy_config_name
    echo "$NodeIP ansible_ssh_host=$NodeIP ansible_ssh_user=root ansible_ssh_pass=${ANSIBLE_SSH_PASS}" >> $hosts_file
done