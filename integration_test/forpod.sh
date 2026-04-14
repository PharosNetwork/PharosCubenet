#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0


for POD_NAME in $(kubectl get pods | grep kata-p2p-node | awk '{print $1}'); do
    echo $POD_NAME
    #kubectl exec $POD_NAME -- sh -c "cd /deploy/cube_node/cubenet_deploy_agent/log; cat cubenet.log |grep 'neighbor size' |grep -ai 'neighbor_table:010' |tail -n 1"

    #NODE_NAME=$(echo $POD_NAME | awk -F '-' '{print $7}')
    #sh ./deadlock_check.sh deadlock_check_based_admin $NODE_NAME


    kubectl exec $POD_NAME -- sh -c "cd /deploy/cube_node/cubenet_deploy_agent/log; ls cubenet*.log"
done