#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

LOG="randomstop.log"

while true; do
    # randomly select a pod
    POD_NAMES=$(kubectl get pods | grep kata-p2p-node | awk '{print $1}' | shuf -n 10)

    for POD_NAME in $POD_NAMES; do
        echo "sh stopone.sh $POD_NAME"
        sh stopone.sh $POD_NAME &
    done

    echo "sleep 360s"
    sleep 360
done