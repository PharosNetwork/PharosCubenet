#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0


for POD_NAME in $(kubectl get pods | grep kata-p2p-node | awk '{print $1}'); do
    echo $POD_NAME
    kubectl exec $POD_NAME -- sh -c "echo "./core.%e.%p" | tee /proc/sys/kernel/core_pattern"
done
