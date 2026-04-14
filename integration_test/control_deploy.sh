#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
GLOBAL_CONF="${SCRIPT_DIR}/../global.json"

if [ -f "${GLOBAL_CONF}" ]; then
  typeset current_dir=$(pwd)
  cd ${SCRIPT_DIR}/..
  sh replace_global_placeholders.sh
  cd $current_dir
  export CHAIN_SIMILAR_IMAGE=$(jq -r '.wxb.chain_similar_image' "${GLOBAL_CONF}")
fi

source "$(pwd)/lib.sh"

current_dir=$(pwd)

function deploy_kata_pod() {
    cd $current_dir
    init_control_json
    reset_deploy_kata
    deploy_kata_prepare
    typeset kata_consensus_node_num=4
    typeset kata_total_node_num=50
    typeset kata_nodes=$(seq -f "node%.0f" 0 $((kata_total_node_num-1)) | paste -sd,)
    echo "nodes: $kata_nodes"
    add_nodes 0 $kata_nodes
    python3 main.py --case_id case30_p2p_network_flow_chain_similar ${kata_consensus_node_num}
    typeset kata_consensus_nodes=$(seq -f "node%.0f" 0 $((kata_consensus_node_num-1)) | paste -sd,)
    typeset kata_non_consensus_nodes=$(seq -f "node%.0f" 4 $((kata_total_node_num-1)) | paste -sd,)
    remove_nodes 0 $kata_nodes
    add_nodes 1 $kata_non_consensus_nodes
    add_nodes 2 $kata_consensus_nodes
    add_nodes 3 $kata_nodes
}

function init_nat_env() {
    kubectl create ns nat-ns
    kubectl apply -f ../performance_test/deploy/yaml/nat-vpc.yaml
    kubectl apply -f ../performance_test/deploy/yaml/nat-subnet.yaml
}

function clean_nat_env() {
      kubectl delete ns nat-ns
      kubectl delete -f ../performance_test/deploy/yaml/nat-vpc.yaml
      kubectl delete -f ../performance_test/deploy/yaml/nat-subnet.yaml
}

function init_deployment_pod() {
    typeset deploy_name=${1:-"mix-deploy"}
    typeset is_add=${2:-1}
    typeset node_index_start=${3:-51}
    typeset deploy_yaml=${4:-"mix_deploy.yaml"}

    cd $current_dir

    kubectl delete -f ../performance_test/deploy/yaml/$deploy_yaml
    envsubst < ../performance_test/deploy/yaml/$deploy_yaml > temp-$deploy_yaml
    kubectl apply -f temp-$deploy_yaml

    sleep 60
    typeset network_size=$(kubectl get pod -o wide | grep $deploy_name | wc -l)
    echo "network_size: $network_size"
    deploy_mix_pod $deploy_name $is_add $node_index_start
    typeset nodes=$(seq -f "node%.0f" $node_index_start $((node_index_start+network_size-1)) | paste -sd,)
    echo "nodes: $kata_nodes"
    pwd
    add_nodes 0 $nodes
    add_nodes 3 $nodes
}

function init_local_deploy() {
    typeset is_add=${1:-1}
    typeset node_index_start=${2:-50}
    typeset network_size=1
    cd $current_dir
    clean_local_pod
    deploy_mix_host $is_add $node_index_start "6.12.1.196" $network_size
    pwd
    add_nodes 0 "node${node_index_start}"
    add_nodes 3 "node${node_index_start}"
    python3 main.py --case_id case36_p2p_network_add_node_init_for_chain "node${node_index_start}"
    remove_nodes 0 "node${node_index_start}"
    add_nodes 1 "node${node_index_start}"
}

function clean_deployment_pod() {
    typeset deploy_name=${1:-"mix-deploy"}
    typeset node_index_start=${2:-50}
    typeset deploy_yaml=${3:-"mix_deploy.yaml"}
    cd $current_dir
    kubectl delete -f ../performance_test/deploy/yaml/$deploy_yaml
    typeset network_size=$(kubectl get pod -o wide | grep ${deploy_name} | wc -l)
    typeset nodes=$(seq -f "node%.0f" $node_index_start $((node_index_start+network_size-1)) | paste -sd,)
    remove_nodes 0 $nodes
    remove_nodes 1 $nodes
    remove_nodes 2 $nodes
    remove_nodes 3 $nodes
}

function add_root_node() {
    while [ true ]; do
      cd $current_dir
      typeset random_length=$(jq '.wait_join_nodes | length' deploy/conf/control.json)
      if [[ $random_length -eq 0 ]]; then
         echo "wait_join_nodes length is 0."
         sleep 60
         continue
      fi
      random_index=$((RANDOM % random_length))
      typeset random_node=$(jq -r ".wait_join_nodes[$random_index]" deploy/conf/control.json)
      echo "$(date): add wait_join_nodes nodes[$random_node] ..."
      python3 main.py --case_id case36_p2p_network_add_node_init_for_chain $random_node
      exit_status=$?
      if [[ $exit_status -ne 0 ]]; then
          echo "$(date): ERROR - python3 main.py failed with exit status $exit_status for node $random_node"
          sleep 60
          continue
      fi
      remove_nodes 0 $random_node
      add_nodes 1 $random_node
      sleep 200
    done
}

function remove_node() {
    while [ true ]; do
      cd $current_dir
      typeset random_length=$(jq '.non_consensus_nodes | length' deploy/conf/control.json)
      if [[ $random_length -eq 0 ]]; then
         echo "non_consensus_nodes length is 0."
         sleep 60
         continue
      fi
      sleep 200
      random_index=$((RANDOM % random_length))
      typeset random_node=$(jq -r ".non_consensus_nodes[$random_index]" deploy/conf/control.json)
      echo "$(date): remove non_consensus_nodes nodes[$random_node] ..."
      python3 main.py --case_id case37_p2p_network_remove_node_init_for_chain $random_node
      exit_status=$?
      if [[ $exit_status -ne 0 ]]; then
          echo "$(date): ERROR - python3 main.py failed with exit status $exit_status for node $random_node"
          continue
      fi
      add_nodes 0 $random_node
      remove_nodes 1 $random_node
      remove_nodes 2 $random_node
    done
}


function add_consensus_node() {
    while [ true ]; do
      cd $current_dir
      typeset random_index=$(jq '.non_consensus_nodes | length' deploy/conf/control.json)
      random_index=$((RANDOM % random_index))
      typeset random_node=$(jq -r ".non_consensus_nodes[$random_index]" deploy/conf/control.json)
      echo "$(date): add non_consensus_nodes nodes[$random_node] ..."
      python3 main.py --case_id case33_p2p_network_node_add_consensus_network $random_node
      exit_status=$?
      if [[ $exit_status -ne 0 ]]; then
          echo "$(date): ERROR - python3 main.py failed with exit status $exit_status for node $random_node"
          continue
      fi
      add_nodes 2 $random_node
      sleep 300
    done
}

function remove_consensus_node() {
    while [ true ]; do
      sleep 300
      cd $current_dir
      typeset random_index=$(jq '.consensus_nodes | length' deploy/conf/control.json)
      random_index=$((RANDOM % random_index))
      typeset random_node=$(jq -r ".consensus_nodes[$random_index]" deploy/conf/control.json)
      echo "$(date): remove consensus_nodes nodes[$random_node] ..."
      python3 main.py --case_id case34_p2p_network_node_remove_consensus_network $random_node
      exit_status=$?
      if [[ $exit_status -ne 0 ]]; then
          echo "$(date): ERROR - python3 main.py failed with exit status $exit_status for node $random_node"
          continue
      fi
      remove_nodes 2 $random_node
    done
}

function stop_node_process() {
    while [ true ]; do
      sleep 7200
      cd $current_dir
      typeset random_index=$(jq '.non_consensus_nodes | length' deploy/conf/control.json)
      random_index=$((RANDOM % random_index))
      typeset random_node=$(jq -r ".non_consensus_nodes[$random_index]" deploy/conf/control.json)
      echo "$(date): remove non_consensus_nodes nodes[$random_node] ..."
      python3 main.py --case_id case34_p2p_network_node_remove_consensus_network $random_node
    done
}


function send_tx_msg() {
    cd $current_dir
    python3 main.py --case_id case31_p2p_network_send_transaction_msg
}

function stop_tx_msg() {
    cd $current_dir
    python3 main.py --case_id case32_p2p_network_stop_send_transaction_msg
}

function run_case() {
    while [ true ]; do
      cd $current_dir
      typeset random_length=$(jq '.wait_join_nodes | length' deploy/conf/control.json)
      if [[ $random_length -eq 0 ]]; then
         echo "wait_join_nodes length is 0."
         sleep 60
         continue
      else
        random_index=$((RANDOM % random_length))
        typeset random_node=$(jq -r ".wait_join_nodes[$random_index]" deploy/conf/control.json)
        echo "$(date): add wait_join_nodes nodes[$random_node] ..."
        python3 main.py --case_id case36_p2p_network_add_node_init_for_chain $random_node
        exit_status=$?
        if [[ $exit_status -ne 0 ]]; then
            echo "$(date): ERROR - case36_p2p_network_add_node_init_for_chain failed with exit status $exit_status for node $random_node" >> error.log
            sleep 10
        else
            remove_nodes 0 $random_node
            add_nodes 1 $random_node
        fi
      fi
      sleep 100

      cd $current_dir
      random_length=$(jq '.non_consensus_nodes | length' deploy/conf/control.json)
      if [[ $random_length -eq 0 ]]; then
         echo "non_consensus_nodes length is 0."
         sleep 10
      else
        random_index=$((RANDOM % random_length))
        random_node=$(jq -r ".non_consensus_nodes[$random_index]" deploy/conf/control.json)
        echo "$(date): remove non_consensus_nodes nodes[$random_node] ..."
        python3 main.py --case_id case37_p2p_network_remove_node_init_for_chain $random_node
        exit_status=$?
        if [[ $exit_status -ne 0 ]]; then
            echo "$(date): ERROR - case37_p2p_network_remove_node_init_for_chain failed with exit status $exit_status for node $random_node" >> error.log
            sleep 10
        else
           add_nodes 0 $random_node
           remove_nodes 1 $random_node
           remove_nodes 2 $random_node
        fi
      fi
      sleep 100

      cd $current_dir
      random_index=$(jq '.non_consensus_nodes | length' deploy/conf/control.json)
      random_index=$((RANDOM % random_index))
      random_node=$(jq -r ".non_consensus_nodes[$random_index]" deploy/conf/control.json)
      echo "$(date): add non_consensus_nodes nodes[$random_node] ..."
      python3 main.py --case_id case33_p2p_network_node_add_consensus_network $random_node
      exit_status=$?
      if [[ $exit_status -ne 0 ]]; then
          echo "$(date): ERROR - case33_p2p_network_node_add_consensus_network failed with exit status $exit_status for node $random_node" >> error.log
          sleep 10
      else
         add_nodes 2 $random_node
      fi
      sleep 100

      cd $current_dir
      typeset random_index=$(jq '.consensus_nodes | length' deploy/conf/control.json)
      random_index=$((RANDOM % random_index))
      typeset random_node=$(jq -r ".consensus_nodes[$random_index]" deploy/conf/control.json)
      echo "$(date): remove consensus_nodes nodes[$random_node] ..."
      python3 main.py --case_id case34_p2p_network_node_remove_consensus_network $random_node
      exit_status=$?
      if [[ $exit_status -ne 0 ]]; then
          echo "$(date): ERROR - case34_p2p_network_node_remove_consensus_network failed with exit status $exit_status for node $random_node" >> error.log
          sleep 10
      else
         remove_nodes 2 $random_node
      fi
      sleep 250

    done
}

function set_delay_random_pods() {
    typeset delay=${1:-"200ms"}
    typeset bnt=$BNT_NAME
    local pods=($(kubectl get pods --no-headers -o custom-columns=":metadata.name" | grep $bnt))
    local pod_count=${#pods[@]}
    if (( pod_count < 5 )); then
        echo "Current pod count is less than 5, only $pod_count pods"
        return 1
    fi
    local selected_pods=($(printf "%s\n" "${pods[@]}" | shuf -n 5))
    echo "Selected Pods:"
    printf "%s\n" "${selected_pods[@]}"

    for pod in "${selected_pods[@]}"; do
       {
        echo "==========${pod}============"
        set_delay "$pod" "$delay" 2>/dev/null
        sleep 10
        clear_tc_rule "$pod" 2>/dev/null
        } &
    done
    wait
}

function set_loss_random_pods() {
    typeset loss=${1:-"5%"}
    typeset bnt=$BNT_NAME
    local pods=($(kubectl get pods --no-headers -o custom-columns=":metadata.name" | grep $bnt))
    local pod_count=${#pods[@]}
    if (( pod_count < 5 )); then
        echo "Current pod count is less than 5, only $pod_count pods"
        return 1
    fi
    local selected_pods=($(printf "%s\n" "${pods[@]}" | shuf -n 5))
    echo "Selected Pods:"
    printf "%s\n" "${selected_pods[@]}"

    for pod in "${selected_pods[@]}"; do
       {
        echo "==========${pod}============"
        set_loss "$pod" "$loss" 2>/dev/null
        sleep 10
        clear_tc_rule "$pod" 2>/dev/null
        } &
    done
    wait
}

function set_reorder_random_pods() {
    typeset reorder=${1:-"10%"}
    typeset bnt=$BNT_NAME
    local pods=($(kubectl get pods --no-headers -o custom-columns=":metadata.name" | grep $bnt))
    local pod_count=${#pods[@]}
    if (( pod_count < 5 )); then
        echo "Current pod count is less than 5, only $pod_count pods"
        return 1
    fi
    local selected_pods=($(printf "%s\n" "${pods[@]}" | shuf -n 5))
    echo "Selected Pods:"
    printf "%s\n" "${selected_pods[@]}"

    for pod in "${selected_pods[@]}"; do
       {
        echo "==========${pod}============"
        set_reorder "$pod" "$reorder" 2>/dev/null
        sleep 10
        clear_tc_rule "$pod" 2>/dev/null
        } &
    done
    wait
}

function set_bit_error_random_pods() {
    typeset corrupt=${1:-"10%"}
    typeset bnt=$BNT_NAME
    local pods=($(kubectl get pods --no-headers -o custom-columns=":metadata.name" | grep $bnt))
    local pod_count=${#pods[@]}
    if (( pod_count < 5 )); then
        echo "Current pod count is less than 5, only $pod_count pods"
        return 1
    fi
    local selected_pods=($(printf "%s\n" "${pods[@]}" | shuf -n 5))
    echo "Selected Pods:"
    printf "%s\n" "${selected_pods[@]}"

    for pod in "${selected_pods[@]}"; do
       {
        echo "==========${pod}============"
        set_bit_error "$pod" "$corrupt" 2>/dev/null
        sleep 10
        clear_tc_rule "$pod" 2>/dev/null
        } &
    done
    wait
}

function set_bandwidth_random_pods() {
    typeset bandwidth=${1:-"100Mbps"}
    typeset bnt=$BNT_NAME
    local pods=($(kubectl get pods --no-headers -o custom-columns=":metadata.name" | grep $bnt))
    local pod_count=${#pods[@]}
    if (( pod_count < 5 )); then
        echo "Current pod count is less than 5, only $pod_count pods"
        return 1
    fi
    local selected_pods=($(printf "%s\n" "${pods[@]}" | shuf -n 5))
    echo "Selected Pods:"
    printf "%s\n" "${selected_pods[@]}"

    for pod in "${selected_pods[@]}"; do
       {
        echo "==========${pod}============"
        set_bandwidth "$pod" "$bandwidth" 2>/dev/null
        sleep 10
        clear_tc_rule "$pod" 2>/dev/null
        } &
    done
    wait
}

function set_jitter_random_pods() {
    typeset delay=${1:-'100ms'}
    typeset distro=${2:-'50ms'}
    typeset bnt=$BNT_NAME
    local pods=($(kubectl get pods --no-headers -o custom-columns=":metadata.name" | grep $bnt))
    local pod_count=${#pods[@]}
    if (( pod_count < 5 )); then
        echo "Current pod count is less than 5, only $pod_count pods"
        return 1
    fi
    local selected_pods=($(printf "%s\n" "${pods[@]}" | shuf -n 5))
    echo "Selected Pods:"
    printf "%s\n" "${selected_pods[@]}"

    for pod in "${selected_pods[@]}"; do
       {
        echo "==========${pod}============"
        set_jitter "$pod" "$delay"  "$distro" 2>/dev/null
        sleep 10
        clear_tc_rule "$pod" 2>/dev/null
        } &
    done
    wait
}

function set_duplicate_random_pods() {
    typeset duplicate=${1:-"10%"}
    typeset bnt=$BNT_NAME
    local pods=($(kubectl get pods --no-headers -o custom-columns=":metadata.name" | grep $bnt))
    local pod_count=${#pods[@]}
    if (( pod_count < 5 )); then
        echo "Current pod count is less than 5, only $pod_count pods"
        return 1
    fi
    local selected_pods=($(printf "%s\n" "${pods[@]}" | shuf -n 5))
    echo "Selected Pods:"
    printf "%s\n" "${selected_pods[@]}"

    for pod in "${selected_pods[@]}"; do
       {
        echo "==========${pod}============"
        set_duplicate "$pod" "$duplicate" 2>/dev/null
        sleep 10
        clear_tc_rule "$pod" 2>/dev/null
        } &
    done
    wait
}


function run_random_network_chaos() {
    typeset interval=${1:-100}
    typeset log_file=${2:-"network_chaos.log"}

    echo "[$(date)] Starting network chaos testing, logging to: $log_file" | tee -a $log_file

    while true; do
        # record start time
        typeset start_time=$(date)
        echo "[$start_time] Starting new round of random network testing" | tee -a $log_file

        # random selection
        typeset random_choice=$((RANDOM % 7 + 1))

        case $random_choice in
            1)
                echo "[$(date)] Executing: bandwidth limit test" | tee -a $log_file
                set_bandwidth_random_pods 2>&1 | tee -a $log_file
                ;;
            2)
                echo "[$(date)] Executing: network jitter test" | tee -a $log_file
                set_jitter_random_pods 2>&1 | tee -a $log_file
                ;;
            3)
                echo "[$(date)] Executing: bit error test" | tee -a $log_file
                set_bit_error_random_pods 2>&1 | tee -a $log_file
                ;;
            4)
                echo "[$(date)] Executing: packet reordering test" | tee -a $log_file
                set_reorder_random_pods 2>&1 | tee -a $log_file
                ;;
            5)
                echo "[$(date)] Executing: packet loss test" | tee -a $log_file
                set_loss_random_pods 2>&1 | tee -a $log_file
                ;;
            6)
                echo "[$(date)] Executing: latency test" | tee -a $log_file
                set_delay_random_pods 2>&1 | tee -a $log_file
                ;;
            7)
                echo "[$(date)] Executing: packet duplication test" | tee -a $log_file
                set_duplicate_random_pods 2>&1 | tee -a $log_file
                ;;
        esac

        echo "[$(date)] Waiting for $interval seconds..." | tee -a $log_file
        sleep $interval
    done
}





function run() {
    act=${1:-"deploy"}
    if [[ $act == deploy ]]; then
        cd $current_dir
        deploy_kata_pod # bnt pod
        cd $current_dir
        init_local_deploy # host
        cd $current_dir
        init_deployment_pod # deployment pod
    elif [[ $act == clean ]]; then
        cd $current_dir
        clean_nat_env
        cd $current_dir
        clean_deployment_pod
        cd $current_dir
        clean_local_pod
        cd $current_dir
        deploy_kata_clean
    elif [[ $act == send_tx ]]; then
        cd $current_dir
        send_tx_msg
    elif [[ $act == stop_tx ]]; then
        cd $current_dir
        stop_tx_msg
    elif [[ $act == run_case ]]; then
        cd $current_dir
        run_case
    fi
}



function main {
  typeset cmd=$1
  shift 1
  $cmd $@
}
main $@