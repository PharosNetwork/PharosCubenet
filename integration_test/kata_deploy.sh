#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
GLOBAL_CONF="${SCRIPT_DIR}/../../global.json"

if [ -f "${GLOBAL_CONF}" ]; then
  typeset exec_dir=$(pwd)
  cd ${SCRIPT_DIR}/../..
  sh replace_global_placeholders.sh
  cd $exec_dir
  export CHAIN_SIMILAR_IMAGE_V266=$(jq -r '.wxb.chain_similar_image_v266' "${GLOBAL_CONF}")
  export CHAIN_SIMILAR_IMAGE=$(jq -r '.wxb.chain_similar_image' "${GLOBAL_CONF}")
  export CUBENET_12_L2_IMAGE=$(jq -r '.wxb.cubenet_12_l2_image' "${GLOBAL_CONF}")
  export P2P_NODE_MASTER_IMAGE=$(jq -r '.wxb.p2p_node_master_image' "${GLOBAL_CONF}")
  export WXB_BNT_VERSION=$(jq -r '.wxb.wxb_bnt_version' "${GLOBAL_CONF}")
fi

function reset_deploy() {
    bnt_name=kata-p2p-node-64-node
    cd tools

    case "$P2PNODE_ENV_TYPE" in
        "kata")
            kubectl delete -f ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml
            while [[ $(kubectl get pod |grep $bnt_name|wc -l) -gt 0  ]]; do
                    sleep 3
                    podcount0=$(kubectl get pod |grep $bnt_name|wc -l)
                    echo "sleep for $podcount0 pod ready"
                done
            envsubst < ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml > temp-kata-p2p-node-64-nodes-light.yaml
            kubectl apply -f temp-kata-p2p-node-64-nodes-light.yaml

            ;;
        "aliyun")
            kubectl delete -f ../../performance_test/deploy/yaml/aliyun-p2p-node-64-nodes-light.yaml
            while [[ $(kubectl get pod |grep $bnt_name|wc -l) -gt 0  ]]; do
                    sleep 3
                    podcount0=$(kubectl get pod |grep $bnt_name|wc -l)
                    echo "sleep for $podcount0 pod ready"
                done
            envsubst < ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml > temp-kata-p2p-node-64-nodes-light.yaml
            kubectl apply -f temp-kata-p2p-node-64-nodes-light.yaml

            ;;
        *)
            echo "invalid P2PNODE_ENV_TYPE:$P2PNODE_ENV_TYPE, please set P2PNODE_ENV_TYPE first"
            echo "invalid P2PNODE_ENV_TYPE:$P2PNODE_ENV_TYPE, please set P2PNODE_ENV_TYPE first"
            echo "invalid P2PNODE_ENV_TYPE:$P2PNODE_ENV_TYPE, please set P2PNODE_ENV_TYPE first"
            ;;
    esac

    typeset podcount=$(kubectl get pod |grep $bnt_name|wc -l)
    echo "sleep for $podcount pod ready"
    while [[ $(kubectl get pod |grep $bnt_name|grep Running|wc -l) -lt $podcount || $podcount -eq 0  ]]; do
        sleep 3
        echo "sleep for $podcount pod ready"
        podcount=$(kubectl get pod |grep $bnt_name|wc -l)
    done
    sh setpod_corepattern.sh
    sleep 5
}

function deploy_prepare() {
     cd  tools
     sh generate_deploy_json.sh kata-p2p-node-64-node
     rm -rf ../framework.json
     rm -rf ../deploy/conf/ports.json
     rm -rf ../deploy/conf/framework.json
     cd ..
     python3 main.py --generate_framework all
}

function start_network() {
   cd  tools
   sh start_nw_64_node_kata.sh
}

function start_network_like_chain() {
   typeset kata_consensus_node_num=${1:-20}
   typeset aliyun_consensus_node_num=${2:-80}
   typeset default_node_num=${3:-20}
   cd  tools
   sh start_nw_50_node_kata.sh $kata_consensus_node_num $aliyun_consensus_node_num $default_node_num
}


function start_network_like_chain_1() {
  cd  tools
   sh start_nw_30_node_kata.sh
}

function start_send_msg_circle() {
    echo "p2p node start run case..."
    python3 main.py --case_id case29
}


function clean() {
    cd tools
    kubectl delete -f ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml
}

function stop_node_process() {
    while [ true ]; do
      typeset random_index=$(shuf -i 1-49 -n 1)
      echo "$(date): remove non_consensus_nodes nodes[$random_index] ..."
      python3 main.py --case_id case39_p2p_network_stop_process "node${random_index}"
      sleep 120
    done
}

function start_base_network() {
    # create basic network with pre-configured 7 consensus and 33 non-consensus nodes
    cd tools
    sh start_nw_50_node_kata.sh

}

function get_all_session_info() {
     typeset domain_ip=$1
     typeset domain_port=$2
     result=$(curl -X POST -H "Content-Type: application/json" -d '{"request": {"command": "GetAllSessionsInfo", "args": {}}}'  http://$domain_ip:$domain_port/api/query)
     echo $result
}


function reset_deploy_and_check_network() {
    dir_path=$(pwd)
    while true; do
      echo "$(date): reset_deploy_and_check_network..." >> check_session.log
      cd $dir_path
      reset_deploy
      cd $dir_path
      deploy_prepare
      cd $dir_path
      start_network_like_chain
      sleep 300
      status=0

      json_file="$dir_path/deploy/conf/framework.json"
      for row in $(jq -c '.default.nodes | to_entries[]' "$json_file"); do
          (
            set +e
            key=$(echo "$row" | jq -r '.key')
            ip=$(echo "$row" | jq -r '.value.ip')
            admin_port=$(echo "$row" | jq -r '.value.admin_port')
            result=$(get_all_session_info $ip $admin_port 2>/dev/null)
            ret_code=$?

            if [ $ret_code -ne 0 ] || [ -z "$result" ]; then
                echo "$key $ip skip: request failed or no response" >> check_session.log
                exit 0
            fi

            # check JSON validity
            if ! echo "$result" | jq -e . >/dev/null 2>&1; then
                echo "$key $ip skip: returned invalid JSON data" >> check_session.log
                exit 0
            fi

            status=0
            for ky in $(echo "$result" | jq -r '.response.info | keys[]' 2>/dev/null); do
                if [ -z "$ky" ]; then
                    continue
                fi

                size=$(echo "$result" | jq -r ".response.info[\"$ky\"].size" 2>/dev/null)
                session0=$(echo "$result" | jq -r ".response.info[\"$ky\"].sessions[0]" 2>/dev/null)

                if { [ "$size" = "1" ] && [ "$session0" = "0" ]; } || [ "$size" = "4" ]; then
                    echo "$key $ip normal: key=$ky value=$(echo "$result" | jq -c ".response.info[\"$ky\"]" 2>/dev/null)" >> check_session.log
                else
                    echo "$key $ip abnormal: key=$ky value=$(echo "$result" | jq -c ".response.info[\"$ky\"]" 2>/dev/null)" >> check_session.log
                    status=1
                fi
            done
        ) || {
            echo "$key $ip skip: unknown error occurred during processing" >> check_session.log
        }

      done
      sleep 180
      for row in $(jq -c '.default.nodes | to_entries[]' "$json_file"); do
          (
            set +e
            key=$(echo "$row" | jq -r '.key')
            ip=$(echo "$row" | jq -r '.value.ip')
            admin_port=$(echo "$row" | jq -r '.value.admin_port')
            result=$(get_all_session_info $ip $admin_port 2>/dev/null)
            ret_code=$?

            if [ $ret_code -ne 0 ] || [ -z "$result" ]; then
                echo "$key $ip skip: request failed or no response" >> check_session.log
                exit 0
            fi

            # check JSON validity
            if ! echo "$result" | jq -e . >/dev/null 2>&1; then
                echo "$key $ip skip: returned invalid JSON data" >> check_session.log
                exit 0
            fi

            status=0
            for ky in $(echo "$result" | jq -r '.response.info | keys[]' 2>/dev/null); do
                if [ -z "$ky" ]; then
                    continue
                fi

                size=$(echo "$result" | jq -r ".response.info[\"$ky\"].size" 2>/dev/null)
                session0=$(echo "$result" | jq -r ".response.info[\"$ky\"].sessions[0]" 2>/dev/null)

                if { [ "$size" = "1" ] && [ "$session0" = "0" ]; } || [ "$size" = "4" ]; then
                    echo "$key $ip normal: key=$ky value=$(echo "$result" | jq -c ".response.info[\"$ky\"]" 2>/dev/null)" >> check_session.log
                else
                    echo "$key $ip abnormal: key=$ky value=$(echo "$result" | jq -c ".response.info[\"$ky\"]" 2>/dev/null)" >> check_session.log
                    status=1

                fi
            done
        ) || {
            echo "$key $ip skip: unknown error occurred during processing" >> check_session.log
        }

      done
      sleep 180
      for row in $(jq -c '.default.nodes | to_entries[]' "$json_file"); do
          (
            set +e
            key=$(echo "$row" | jq -r '.key')
            ip=$(echo "$row" | jq -r '.value.ip')
            admin_port=$(echo "$row" | jq -r '.value.admin_port')
            result=$(get_all_session_info $ip $admin_port 2>/dev/null)
            ret_code=$?

            if [ $ret_code -ne 0 ] || [ -z "$result" ]; then
                echo "$key $ip skip: request failed or no response" >> check_session.log
                exit 0
            fi

            # check JSON validity
            if ! echo "$result" | jq -e . >/dev/null 2>&1; then
                echo "$key $ip skip: returned invalid JSON data" >> check_session.log
                exit 0
            fi

            status=0
            for ky in $(echo "$result" | jq -r '.response.info | keys[]' 2>/dev/null); do
                if [ -z "$ky" ]; then
                    continue
                fi

                size=$(echo "$result" | jq -r ".response.info[\"$ky\"].size" 2>/dev/null)
                session0=$(echo "$result" | jq -r ".response.info[\"$ky\"].sessions[0]" 2>/dev/null)

                if { [ "$size" = "1" ] && [ "$session0" = "0" ]; } || [ "$size" = "4" ]; then
                    echo "$key $ip normal: key=$ky value=$(echo "$result" | jq -c ".response.info[\"$ky\"]" 2>/dev/null)" >> check_session.log
                else
                    echo "$key $ip abnormal: key=$ky value=$(echo "$result" | jq -c ".response.info[\"$ky\"]" 2>/dev/null)" >> check_session.log
                    status=1

                fi
            done
        ) || {
            echo "$key $ip skip: unknown error occurred during processing" >> check_session.log
        }

      done
      sleep 180

    done

}

function add_node() {
    while [ true ]; do
      echo "$(date): add nodes..."
      python3 main.py --case_id case36_p2p_network_add_node_init_for_chain
      sleep 3600

    done
}

function add_consensus_network() {
    python3 main.py --case_id case33_p2p_network_node_add_consensus_network
}

function remove_consensus_network() {
    python3 main.py --case_id case34_p2p_network_node_remove_consensus_network
}

function remove_nodes() {
      while [ true ]; do
        echo "$(date): remove nodes..."
        python3 main.py --case_id case37_p2p_network_remove_node_init_for_chain
        sleep 7200
      done
}

function restart_node_process() {
    # restart node process
    echo "start restart_node_process"
}

function rolling_upgrade() {
    # rolling upgrade
    echo "start rolling_upgrade"
}

function reset_deploy_like_l2() {
    bnt_name=kata-p2p-node-64-node
    yaml_path=../../performance_test/deploy/yaml/kata-p2p-node-6-nodes-light.yaml
    cd tools
    case "$P2PNODE_ENV_TYPE" in
        "kata")
            kubectl delete -f $yaml_path
            while [[ $(kubectl get pod |grep $bnt_name|wc -l) -gt 0  ]]; do
                    sleep 3
                    podcount0=$(kubectl get pod |grep $bnt_name|wc -l)
                    echo "sleep for $podcount0 pod ready"
                done
            envsubst < $yaml_path > temp-kata-p2p-node-6-nodes-light.yaml
            kubectl apply -f temp-kata-p2p-node-6-nodes-light.yaml
            ;;
        "aliyun")
            kubectl delete -f  $yaml_path
            while [[ $(kubectl get pod |grep $bnt_name|wc -l) -gt 0  ]]; do
                    sleep 3
                    podcount0=$(kubectl get pod |grep $bnt_name|wc -l)
                    echo "sleep for $podcount0 pod ready"
                done
            envsubst < $yaml_path > temp-kata-p2p-node-6-nodes-light.yaml
            kubectl apply -f temp-kata-p2p-node-6-nodes-light.yaml
            ;;
        *)
            echo "invalid P2PNODE_ENV_TYPE:$P2PNODE_ENV_TYPE, please set P2PNODE_ENV_TYPE first"
            echo "invalid P2PNODE_ENV_TYPE:$P2PNODE_ENV_TYPE, please set P2PNODE_ENV_TYPE first"
            echo "invalid P2PNODE_ENV_TYPE:$P2PNODE_ENV_TYPE, please set P2PNODE_ENV_TYPE first"
            ;;
    esac
    typeset podcount=$(kubectl get pod |grep $bnt_name|wc -l)
    echo "sleep for $podcount pod ready"
    while [[ $(kubectl get pod |grep $bnt_name|grep Running|wc -l) -lt $podcount || $podcount -eq 0  ]]; do
        sleep 3
        echo "sleep for $podcount pod ready"
        podcount=$(kubectl get pod |grep $bnt_name|wc -l)
    done
    sh setpod_corepattern.sh
    sleep 5
}
function reset_deploy_network_like_l2() {
    dir_path=$(pwd)
    cd $dir_path
    reset_deploy_like_l2
    cd $dir_path
    deploy_prepare
    cd $dir_path
    start_network_like_chain 1
    sleep 60
    cd $dir_path
    python3 main.py --case_id case45_p2p_network_like_l2
    sleep 10
    check_log="check_log.log"
    echo '' > $check_log
    node_name="node6"
    kubectl get pod | grep kata-p2p-node-64-node  | grep $node_name  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c 'date -s "-30 seconds"'
    while true ; do
        echo "===========start check============" >> $check_log
        kubectl get pod | grep kata-p2p-node-64-node  | grep $node_name  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "mv /deploy/cube_node/cubenet_deploy_agent/bin/p2p_node /deploy/cube_node/cubenet_deploy_agent/bin/p2p_node_bak"
        kubectl get pod | grep kata-p2p-node-64-node  | grep $node_name  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "ps -aux | grep p2p_node | grep -v grep | awk '{print \$2}' | xargs kill -9"
        random_seconds=$(shuf -i 10-50 -n 1)
        echo "sleep random_seconds: $random_seconds" >> $check_log
        sleep $random_seconds
        scd_last_log_1=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node2  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        thd_last_log_1=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node3  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        for_last_log_1=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node4  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        fif_last_log_1=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node5  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        six_last_log_1=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node6  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        echo "scd_last_log_1: $scd_last_log_1" >> $check_log
        echo "thd_last_log_1: $thd_last_log_1" >> $check_log
        echo "for_last_log_1: $for_last_log_1" >> $check_log
        echo "fif_last_log_1: $fif_last_log_1" >> $check_log
        echo "six_last_log_1: $six_last_log_1" >> $check_log
        kubectl get pod | grep kata-p2p-node-64-node  | grep $node_name  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "mv /deploy/cube_node/cubenet_deploy_agent/bin/p2p_node_bak /deploy/cube_node/cubenet_deploy_agent/bin/p2p_node"
        while true; do
          p2p_process=$(kubectl get pod | grep kata-p2p-node-64-node  | grep $node_name  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "ps -aux | grep p2p_node | grep -v grep")
          echo "p2p_process: $p2p_process" >> $check_log
          if [[ -z "$p2p_process" ]]; then
              echo "p2p_node process does not exist" >> $check_log
              sleep 5
          else
            echo "p2p_node has restarted" >> $check_log
            break
          fi
        done
        sleep 20
        scd_last_log_2=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node2  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        thd_last_log_2=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node3  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        for_last_log_2=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node4  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        fif_last_log_2=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node5  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        six_last_log_2=$(kubectl get pod | grep kata-p2p-node-64-node  | grep node6  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "cat /deploy/cube_node/cubenet_deploy_agent/log/cubenet.log | grep \"KTestSendBroadcastReq message type\" | tail -1")
        echo "scd_last_log_2: $scd_last_log_2" >> $check_log
        echo "thd_last_log_2: $thd_last_log_2" >> $check_log
        echo "for_last_log_2: $for_last_log_2" >> $check_log
        echo "fif_last_log_2: $fif_last_log_2" >> $check_log
        echo "six_last_log_2: $six_last_log_2" >> $check_log
        if [[ "$scd_last_log_1" == "$scd_last_log_2" ]]; then
            echo "node2 did not receive message after startup" >> $check_log
            sleep 100000000000
        else
            echo "node2 received message after startup" >> $check_log
            sleep 2
        fi
        if [[ "$thd_last_log_1" == "$thd_last_log_2" ]]; then
            echo "node3 did not receive message after startup" >> $check_log
            sleep 100000000000
        else
            echo "node3 received message after startup" >> $check_log
            sleep 2
        fi
        if [[ "$for_last_log_1" == "$for_last_log_2" ]]; then
            echo "node4 did not receive message after startup" >> $check_log
            sleep 100000000000
        else
            echo "node4 received message after startup" >> $check_log
            sleep 2
        fi
        if [[ "$fif_last_log_1" == "$fif_last_log_2" ]]; then
            echo "node5 did not receive message after startup" >> $check_log
            sleep 100000000000
        else
            echo "node5 received message after startup" >> $check_log
            sleep 2
        fi
        if [[ "$six_last_log_1" == "$six_last_log_2" ]]; then
            echo "node6 did not receive message after startup" >> $check_log
            sleep 100000000000
        else
            echo "node6 received message after startup" >> $check_log
            sleep 2
        fi
        echo "===========end check============" >> $check_log
    done
}
function get_neighbor_size() {
     typeset domain_ip=$1
     typeset domain_port=$2
     result=$(curl -X POST -H "Content-Type: application/json" -d '{"request": {"command": "GetHostNodeInfo", "args": {"p2p_network": "default"}}}'  http://$domain_ip:$domain_port/api/query | jq -r '.response.info[0].neighbor_size')
     echo $result
}
function get_msg_result_info() {
     typeset domain_ip=$1
     typeset domain_port=$2
     result=$(curl -X POST -H "Content-Type: application/json" -d '{"request": {"command": "TestQueryMsgResult", "args": {"p2p_network": "default"}}}'  http://$domain_ip:$domain_port/api/command | jq -r '.response.status')
     echo $result
}
function stop_broadcast_info() {
     typeset domain_ip=$1
     typeset domain_port=$2
     result=$(curl -X POST -H "Content-Type: application/json" -d '{"request": {"command": "TestResetMsgResult", "args": {"p2p_network": "default", "msg_status": 0}}}'  http://$domain_ip:$domain_port/api/command | jq -r '.response.status')
     echo $result
}
function restart_broadcast_info() {
     typeset domain_ip=$1
     typeset domain_port=$2
     result=$(curl -X POST -H "Content-Type: application/json" -d '{"request": {"command": "TestResetMsgResult", "args": {"p2p_network": "default", "msg_status": 1}}}'  http://$domain_ip:$domain_port/api/command | jq -r '.response.status')
     echo $result
}
function reset_deploy_network_like_l2_aliyun() {
    dir_path=$(pwd)
    sh restart.sh
    sleep 180
    sh set_network.sh
    sleep 30
    cd $dir_path
    python3 main.py --case_id case45_p2p_network_like_l2
    sleep 30
    check_log="check_log.log"
    echo '' > $check_log
    kubectl get pod | grep kata-p2p-node-64-node | grep -E 'node20-|node19-|node18-|node17-|node16-|node15-|node14-|node13-|node12-|node11-'  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c 'date -s "-30 seconds"'
    target_node=$(kubectl get pod -o wide | grep kata-p2p-node-64-node | grep -E 'node1-' | awk '{print $6}')
    while true ; do
        echo "===========start check============" >> $check_log
        stop_broadcast_info $target_node 29250
        kubectl get pod | grep kata-p2p-node-64-node | grep -E 'node20-|node19-|node18-|node17-|node16-|node15-|node14-|node13-|node12-|node11-'  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "mv /deploy/cube_node/cubenet_deploy_agent/bin/p2p_node /deploy/cube_node/cubenet_deploy_agent/bin/p2p_node_bak"
        kubectl get pod | grep kata-p2p-node-64-node | grep -E 'node20-|node19-|node18-|node17-|node16-|node15-|node14-|node13-|node12-|node11-'  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "ps -aux | grep p2p_node | grep -v grep | awk '{print \$2}' | xargs kill -9"
        sleep 3
        stop_broadcast_info $target_node 29250
        random_seconds=$(shuf -i 10-50 -n 1)
        echo "sleep random_seconds: $random_seconds" >> $check_log
        sleep $random_seconds
        kubectl get pod | grep kata-p2p-node-64-node | grep -E 'node20-|node19-|node18-|node17-|node16-|node15-|node14-|node13-|node12-|node11-'  | awk '{print $1}' | xargs -I {}  kubectl exec  {} -- bash -c "mv /deploy/cube_node/cubenet_deploy_agent/bin/p2p_node_bak /deploy/cube_node/cubenet_deploy_agent/bin/p2p_node"
        sh set_network.sh
        sleep 180
        # check if the interface return status is normal before deciding whether to restart again
        while true ; do
          result=$(get_msg_result_info $target_node 29250)
          if [[ $result == "ok" ]]; then
             echo "result: $result, restart again." >> $check_log
             break
          else
              echo "result: $result, sleep 1s." >> $check_log
             sleep 1
          fi
        done
        echo "===========end check============" >> $check_log
    done
}



function main {
  typeset cmd=$1
  shift 1
  $cmd $@
}

main $@
