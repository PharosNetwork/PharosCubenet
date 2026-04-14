# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import json
import os
import re

import subprocess
from multiprocessing import Pool

import time

bnt = "kata-p2p-node-64-node"


def get_pod_match():
    result = subprocess.run(
        "kubectl get pod -o wide |  grep kata-p2p-node-64-node | awk '{print $1}'",
        stdout=subprocess.PIPE, shell=True)
    node_data = []
    if result.returncode == 0:
        output = result.stdout.decode("utf-8").strip()
        node_data = [i for i in output.split("\n")]
    else:
        print("Command Failed with error:\n", result.stderr)
    print("data:", node_data)


    result = subprocess.run(
        "kubectl get pod -o wide |  grep kata-p2p-node-64-node | awk '{print $6}'",
        stdout=subprocess.PIPE, shell=True)
    ip_data = []
    if result.returncode == 0:
        output = result.stdout.decode("utf-8").strip()
        ip_data = [i for i in output.split("\n")]
    else:
        print("Command Failed with error:\n", result.stderr)
    print("data:", ip_data)
    data = {}
    for i, o in enumerate(node_data):
        data[o.split("-")[-3]] = {"name": o, "ip": ip_data[i]}
    return data


def worker_function(consentor_nodes,non_consentor_nodes, k, pod_match):
    cmd_str = ""
    count=0
    for z, y in non_consentor_nodes.items():
        cmd = f"tcset eth0 --network {y.get('ip')} --port 29250 --loss 100% --add;"
        cmd_str += cmd
        count+=1

    # print(f"""kubectl exec  {pod_match.get(k).get("name")} -c  qos-simulator-agent -- bash -c "source /deploy/agent_env/bin/activate;tcdel eth0 --all; sleep 5;tcshow eth0; {cmd_str}" """)


    result = subprocess.run(
        f"""kubectl exec  {pod_match.get(k).get("name")} -c  qos-simulator-agent -- bash -c "source /deploy/agent_env/bin/activate;tcdel eth0 --all; sleep 5;tcshow eth0; {cmd_str}" """,
        stdout=subprocess.PIPE, shell=True)
    if result.returncode == 0:
        print(
            f"""exec ok: kubectl exec  {pod_match.get(k)} -c  qos-simulator-agent -- bash -c "source /deploy/agent_env/bin/activate; tcdel eth0 --all; sleep 5;tcshow eth0;{cmd_str}" """)

    return cmd_str





def run_qos():

    pod_match = get_pod_match()

    consentor_nodes = {k: v for k, v in pod_match.items() if k in ("node1", "node10", "node11", "node12")}
    non_consentor_nodes = {k: v for k, v in pod_match.items() if k not in ("node1", "node10", "node11", "node12")}
    with Pool(4) as pool:
        inputs = [(consentor_nodes,non_consentor_nodes, k, pod_match) for k in consentor_nodes]
        # results = pool.map(worker_function, inputs)
        results = pool.starmap(worker_function, inputs)
        print("Results:", results)


run_qos()


