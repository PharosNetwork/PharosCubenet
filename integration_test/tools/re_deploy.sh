# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

kubectl delete -f ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml
kubectl apply -f ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml
sleep 60
sh start_nw_64_node_kata.sh