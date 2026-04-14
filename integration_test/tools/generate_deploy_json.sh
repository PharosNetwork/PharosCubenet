#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

job_name=$1
base_port=19250
NODES=$(kubectl get pod -o wide | grep "$job_name" | awk '{match($1, /node-node([0-9]+)/, a); print a[1], $0}' | sort -k1n | grep -Eo ' [0-9]+\.[0-9]+\.[0-9]+\.[0-9]+' | sed 's/^ //' | tr '\n' ',' | sed 's/,$//')
PORTS=$(kubectl get pod -o wide | grep "$job_name" | awk '{print $1}' | wc -l | xargs -I {} seq 1 {} | sed "s/.*/$base_port/" | tr '\n' ',' | sed 's/,$//')
network_size=$(kubectl get pod -o wide | grep "$job_name" | wc -l)

python3 generate_deploy_json.py --network_size "${network_size}" --ips "${NODES}" --ports "${PORTS}"  --is_bnt 1
