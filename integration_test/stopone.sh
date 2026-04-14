#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

LOG="randomstop.log"

function stop_one_p2p_node() {
    # randomly select a pod
    # POD_NAME=$(kubectl get pods | grep kata-p2p-node | awk '{print $1}' | shuf -n 1)
    POD_NAME=$1
    if [ -z "$POD_NAME" ]; then
        echo "No kata-p2p-node pods found, exiting..." >> $LOG
        exit 1
    fi
    echo "choose $POD_NAME, will kill p2p_node" >> $LOG

    # list processes (remove the -t flag)
    kubectl exec $POD_NAME -- sh -c "ps -ef | grep p2p_node | grep -v grep" >> $LOG 2>&1
    if [ $? -ne 0 ]; then
        echo "Failed to list processes for $POD_NAME, check $LOG" >> $LOG
        continue
    fi

    # check for deadlock
    NODE_NAME=$(echo $POD_NAME | awk -F '-' '{print $7}')
    deadlock_check_based_admin=true
    # Use if to evaluate the boolean
    if [ "$deadlock_check_based_admin" = true ]; then
        echo "deadlock_check_based_admin" >> $LOG

        output=$(sh deadlock_check.sh deadlock_check_based_admin $NODE_NAME)
        echo $output >> $LOG
        echo $output | grep 'deadlock_happened' |grep -v grep

        if [ $? -eq 0 ]; then
            # deadlock happened
            echo "pod:$POD_NAME deadlock_happened" >> $LOG
            echo
            continue
        fi
        echo "pod:$POD_NAME no_deadlock" >> $LOG

    else
        echo "deadlock_check_based_log" >> $LOG

        kubectl cp deadlock_check.sh $POD_NAME:/tmp/deadlock_check.sh
        kubectl exec $POD_NAME -- chmod +x /tmp/deadlock_check.sh
        output=$(kubectl exec $POD_NAME -- /tmp/deadlock_check.sh deadlock_check_based_log)
        echo $output >> $LOG
        # echo $output | awk '{ for (i=1; i<=NF; i++) print $i }' |grep 'no_deadlock'
        echo $output | awk '{ for (i=1; i<=NF; i++) print $i }' |grep 'deadlock_happened'

        if [ $? -eq 0 ]; then
            # deadlock happened
            echo "pod:$POD_NAME deadlock_happened" >> $LOG
            echo
            continue
        fi
        echo "pod:$POD_NAME no_deadlock" >> $LOG

    fi

    # move p2p_node to prevent automatic quick restart
    echo "cd /deploy/cube_node/cubenet_deploy_agent/bin && mv p2p_node p2p_node_bak" >> $LOG
    kubectl exec $POD_NAME -- sh -c "cd /deploy/cube_node/cubenet_deploy_agent/bin && mv p2p_node p2p_node_bak" >> $LOG 2>&1

    # try to terminate processes
    kubectl exec $POD_NAME -- sh -c "ps -ef | grep p2p_node | grep -v grep | awk '{print \$2}' | xargs kill -9" >> $LOG 2>&1
    if [ $? -ne 0 ]; then
        sleep 3
        echo "Failed to kill processes for $POD_NAME, check $LOG" >> $LOG
        echo "cd /deploy/cube_node/cubenet_deploy_agent/bin && mv p2p_node_bak p2p_node" >> $LOG
        kubectl exec $POD_NAME -- sh -c "cd /deploy/cube_node/cubenet_deploy_agent/bin && mv p2p_node_bak p2p_node" >> $LOG  2>&1
	continue
    fi
    echo "kill processes for $POD_NAME done, check $LOG" >> $LOG

    # 60 - 180
    # SLEEPS=`od -An -N2 -i /dev/urandom | awk '{print ($1 % 121) + 60}'`
    SLEEPS=180
    echo "will stop $SLEEPS seconds" >> $LOG
    sleep $SLEEPS

    echo "cd /deploy/cube_node/cubenet_deploy_agent/bin && mv p2p_node_bak p2p_node" >> $LOG
    kubectl exec $POD_NAME -- sh -c "cd /deploy/cube_node/cubenet_deploy_agent/bin && mv p2p_node_bak p2p_node" >> $LOG 2>&1

    # check pod status
    POD_STATUS=$(kubectl get pod $POD_NAME -o jsonpath='{.status.phase}' 2>/dev/null)
    echo "Pod $POD_NAME status: $POD_STATUS" >> $LOG
    # wait for the monitoring and control system to automatically bring up p2p_node
    echo "sleep 20 seconds to check p2p_node" >> $LOG
    sleep 20

    # if pod is still running, check processes
    if [ "$POD_STATUS" = "Running" ]; then
        kubectl exec $POD_NAME -- sh -c "ps -ef | grep p2p_node | grep -v grep" >> $LOG 2>&1 || echo "Failed to check processes for $POD_NAME, check $LOG" >> $LOG
    else
        echo "Pod $POD_NAME is not running, skipping process check" >> $LOG
    fi

    # add delay 30-330
    # SLEEPS=`od -An -N2 -i /dev/urandom | awk '{print ($1 % 301) + 30}'`
    SLEEPS=160
    echo "will sleep $SLEEPS seconds" >> $LOG
    echo
    sleep $SLEEPS

}


stop_one_p2p_node $@