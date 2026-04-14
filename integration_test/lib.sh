#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

function deploy_mix_prepare() {
  echo "deploy prepare start..."
  mkdir -p deploy/bin

  # Load deployment config
  if [ -f ../global.json ]; then
    typeset current_dir=$(pwd)
    cd ..
    sh replace_global_placeholders.sh
    cd $current_dir
    OSSUTIL_URL=$(jq -r '.oss.ossutil_url' ../global.json)
    OSSUTIL_CONFIG_URL=$(jq -r '.oss.ossutil_config_url' ../global.json)
    OSS_BUCKET=$(jq -r '.oss.oss_bucket' ../global.json)
    OSS_PATH=$(jq -r '.oss.oss_path' ../global.json)
    OSS_PROTOCOL=$(jq -r '.oss.oss_protocol' ../global.json)
  else
    echo "Warning: ../global.json not found, using default values"
    exit 1
  fi

  rm -rf ossutil64
  rm -rf ossutilconfig-album-dev
  wget "${OSSUTIL_URL}"
  curl -O "${OSSUTIL_CONFIG_URL}"
  chmod 755 ossutil64
  ./ossutil64 cp "${OSS_PROTOCOL}://${OSS_BUCKET}/${OSS_PATH}" deploy/bin/p2p_node --config-file=ossutilconfig-album-dev -f
  # cp ../bin/p2p_node deploy/bin/p2p_node
  chmod 755 deploy/bin/p2p_node
  typeset network_size=${1:-1}
  typeset ips=${2:-"127.0.0.1"}
  typeset node_index=${3:-0}
  typeset is_add=${4:-0}
  echo "network_size: $network_size, ips: $ips, node_index: $node_index, is_add: $is_add"
  if [ $is_add -eq 0 ]; then
      echo "rm framework.json"
      rm -rf deploy/conf/framework.json
  else
      rm -rf deploy/conf/framework_last.json
      mv deploy/conf/framework.json deploy/conf/framework_last.json
  fi
  cd tools
  python3 generate_deploy_json.py --network_size "${network_size}" --ips "${ips}" --node_index "${node_index}"
  cd ..
  python3 main.py --generate_framework all
  echo "deploy prepare end..."
}

function deploy_local_prepare() {
  echo "deploy prepare start..."
  typeset network_size=${1:-4}
  typeset ips=${2:-"127.0.0.1"}
  typeset node_index=${3:-0}
  mkdir -p deploy/bin

  # Load deployment config
  if [ -f ../global.json ]; then
    typeset current_dir=$(pwd)
    cd ..
    sh replace_global_placeholders.sh
    cd $current_dir
    OSSUTIL_URL=$(jq -r '.oss.ossutil_url' ../global.json)
    OSSUTIL_CONFIG_URL=$(jq -r '.oss.ossutil_config_url' ../global.json)
    OSS_BUCKET=$(jq -r '.oss.oss_bucket' ../global.json)
    OSS_PATH=$(jq -r '.oss.oss_path' ../global.json)
    OSS_PROTOCOL=$(jq -r '.oss.oss_protocol' ../global.json)
  else
    echo "Warning: ../global.json not found, using default values"
    exit 1
  fi

  rm -rf ossutil64
  rm -rf ossutilconfig-album-dev
  wget "${OSSUTIL_URL}"
  curl -O "${OSSUTIL_CONFIG_URL}"
  chmod 755 ossutil64
  rm -rf deploy/certs.tar.gz
  ./ossutil64 cp "${OSS_PROTOCOL}://${OSS_BUCKET}/${OSS_PATH}" deploy/bin/p2p_node --config-file=ossutilconfig-album-dev -f
  ./ossutil64  cp "${OSS_PROTOCOL}://${OSS_BUCKET}/cubenet/tools/cert.tar.gz" deploy/certs.tar.gz --config-file=ossutilconfig-album-dev -f

  rm -rf deploy/certs
  tar -zxvf deploy/certs.tar.gz -C deploy

  #cp ../bin/p2p_node deploy/bin/p2p_node
  chmod 755 deploy/bin/p2p_node
  cd tools
  python3 generate_deploy_json.py --network_size "${network_size}" --ips "${ips}" --node_index "${node_index}"
  cd ..
  python3 main.py --generate_framework all
  echo "deploy prepare end..."
}

function build_p2p_node() {
   cd ..
   sh build.sh p2p_node
}

function stop_p2p_node() {
    python3 main.py --stop all
}

function deploy_local() {
    echo "p2p node start deploy..."
    python3 main.py --stop all
    python3 main.py --deploy all
    echo "p2p node start..."
    python3 main.py --start all
    echo "query p2p node status..."
    python3 main.py --status all
}

function integration_test() {
    echo "p2p node start integration test..."
    python3 main.py --case_id all --is_init true
}

function deploy_mix_pod() {
  typeset deploy_name=${1:-mix-deploy}
  typeset is_add=${2:-1}
  typeset node_index_start=${3:-51}
  typeset node_ips=$(kubectl get pod -o wide | grep ${deploy_name} | awk '{match($1, /node-node([0-9]+)/, a); print a[1], $0}' | sort -k1n | grep -Eo ' [0-9]+\.[0-9]+\.[0-9]+\.[0-9]+' | sed 's/^ //' | tr '\n' ',' | sed 's/,$//')
  typeset network_size=$(kubectl get pod -o wide | grep ${deploy_name} | wc -l)
  deploy_mix_prepare $network_size "$node_ips" $node_index_start $is_add
  deploy_local
  cd tools
  python3 merge_framework_config.py
  cd ..
}

function deploy_mix_host() {
  typeset is_add=${1:-1}
  typeset node_index_start=${2:-50}
  typeset node_ips=${3:-'127.0.0.1'}
  typeset network_size=${4:-1}
  deploy_mix_prepare $network_size "$node_ips" $node_index_start $is_add
  deploy_local
  cd tools
  python3 merge_framework_config.py
  cd ..
}

function reset_deploy_kata() {
    typeset bnt_name=kata-p2p-node-64-node
    cd tools
    kubectl delete -f ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml

    while [[ $(kubectl get pod |grep $bnt_name|wc -l) -gt 0  ]]; do
            sleep 3
            podcount0=$(kubectl get pod |grep $bnt_name|wc -l)
            echo "sleep for $podcount0 pod ready"
        done

    kubectl apply -f ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml
    typeset podcount=$(kubectl get pod |grep $bnt_name|wc -l)
    echo "sleep for $podcount pod ready"
    while [[ $(kubectl get pod |grep $bnt_name|grep Running|wc -l) -lt $podcount || $podcount -eq 0  ]]; do
        sleep 3
        echo "sleep for $podcount pod ready"
        podcount=$(kubectl get pod |grep $bnt_name|wc -l)
    done
    sleep 5
}

function deploy_kata_prepare() {
     cd  tools
     sh generate_deploy_json.sh kata-p2p-node-64-node
     rm -rf ../framework.json
     rm -rf ../deploy/conf/ports.json
     rm -rf ../deploy/conf/framework.json
     cd ..
     python3 main.py --generate_framework all
}

function start_network_like_chain() {
   cd  tools
   #sh start_nw_20_node_kata.sh
   sh start_nw_50_node_kata.sh
   cd ..
}

function deploy_kata_clean() {
    cd tools
    kubectl delete -f ../../performance_test/deploy/yaml/kata-p2p-node-64-nodes-light.yaml
}

function add_node() {
    while [ true ]; do
      echo "$(date): add nodes..."
      python3 main.py --case_id case36_p2p_network_add_node_init_for_chain
      sleep 3600

    done
}

function remove_nodes() {
      while [ true ]; do
        echo "$(date): remove nodes..."
        python3 main.py --case_id case37_p2p_network_remove_node_init_for_chain
        sleep 7200
      done
}

function add_consensus_network() {
    python3 main.py --case_id case33_p2p_network_node_add_consensus_network
}

function remove_consensus_network() {
    python3 main.py --case_id case34_p2p_network_node_remove_consensus_network
}

function init_control_json() {
    cp deploy/conf/control.json deploy/conf/tmp_control.json
    jq '.wait_join_nodes = []' deploy/conf/control.json > deploy/conf/tmp_control.json
    mv deploy/conf/tmp_control.json deploy/conf/control.json
    jq '.consensus_nodes = []' deploy/conf/control.json > deploy/conf/tmp_control.json
    mv deploy/conf/tmp_control.json deploy/conf/control.json
    jq '.non_consensus_nodes = []' deploy/conf/control.json > deploy/conf/tmp_control.json
    mv deploy/conf/tmp_control.json deploy/conf/control.json
    jq '.all_nodes = []' deploy/conf/control.json > deploy/conf/tmp_control.json
    mv deploy/conf/tmp_control.json deploy/conf/control.json
    rm -rf deploy/conf/tmp_control.json
    cp deploy/conf/control.json deploy/conf/tmp_control.json
}

function add_nodes() {
    typeset node_type=${1:-0} # 0 non-consensus
    typeset nodes=$2 # 0 non-consensus
    if [[ ${node_type} -eq 0 ]]; then # join wait
        jq --arg nodes "$nodes" '.wait_join_nodes += ($nodes | split(","))' deploy/conf/control.json > deploy/conf/tmp_control.json
    elif [[ $node_type == 1 ]]; then # 1 non-consensus
        jq --arg nodes "$nodes" '.non_consensus_nodes += ($nodes | split(","))' deploy/conf/control.json > deploy/conf/tmp_control.json
    elif [[ $node_type == 2 ]]; then # 2 consensus
        jq --arg nodes "$nodes" '.consensus_nodes += ($nodes | split(","))' deploy/conf/control.json > deploy/conf/tmp_control.json
    else # all nodes
        jq --arg nodes "$nodes" '.all_nodes += ($nodes | split(","))' deploy/conf/control.json > deploy/conf/tmp_control.json
    fi
    rm -rf deploy/conf/control.json
    cp deploy/conf/tmp_control.json deploy/conf/control.json
}

function remove_nodes() {
    typeset node_type=${1:-0} # 0 wait, 1 non-consensus, 2 consensus, other all nodes
    typeset node_names=$2
    IFS=',' read -r -a nodes <<< "$node_names"
    typeset tmp_file="deploy/conf/tmp_control.json"
    cp deploy/conf/control.json "$tmp_file"
    for node in "${nodes[@]}"; do
        if [[ ${node_type} -eq 0 ]]; then
            jq --arg node "$node" 'del(.wait_join_nodes[] | select(. == $node))' "$tmp_file" > "${tmp_file}.tmp" && mv "${tmp_file}.tmp" "$tmp_file"
        elif [[ ${node_type} -eq 1 ]]; then
            jq --arg node "$node" 'del(.non_consensus_nodes[] | select(. == $node))' "$tmp_file" > "${tmp_file}.tmp" && mv "${tmp_file}.tmp" "$tmp_file"
        elif [[ ${node_type} -eq 2 ]]; then
            jq --arg node "$node" 'del(.consensus_nodes[] | select(. == $node))' "$tmp_file" > "${tmp_file}.tmp" && mv "${tmp_file}.tmp" "$tmp_file"
        else
            jq --arg node "$node" 'del(.all_nodes[] | select(. == $node))' "$tmp_file" > "${tmp_file}.tmp" && mv "${tmp_file}.tmp" "$tmp_file"
        fi
    done

    rm -rf deploy/conf/control.json
    cp "$tmp_file" deploy/conf/control.json
}

function clean_local_pod() {
    ps -aux | grep p2p_node | grep -v grep | awk '{print $2}' | xargs kill -9
}

function enter_node() {
    node=$1
    bnt=$BNT_NAME
    if [ -z "$bnt" ]; then
        echo "bnt is empty, please set it in env"
        exit 1
    fi

    node_name=""
    if [[ "$node" == *"$bnt"* ]]; then
        node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node}" | awk '{print $1}')
    else
        node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node}-" | awk '{print $1}')
    fi
    if [[ "$node" == "101.16"* ]]; then
      echo '1'
      node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node}" | awk '{print $1}')
      echo $node_name
    fi

    kubectl exec -it $node_name bash
}

function ssh_node() {
    node=$1
    cmd=$2
    bnt=$BNT_NAME
    if [ -z "$bnt" ]; then
        echo "bnt is empty, please set it in env"
        exit 1
    fi
    node_name=""
    if [[ "$node" == *"$bnt"* ]]; then
        node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node}" | awk '{print $1}')
    else
        node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node}-" | awk '{print $1}')
    fi

    if [[ "$node" == "101.16"* ]]; then
      node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node} " | awk '{print $1}')
      echo $node_name
    fi

    kubectl exec  $node_name -- bash -c "$cmd"
}

function scp_node() {
    node=$1
    src_file_path=$2
    dst_file_path=$3
    bnt=$BNT_NAME
    if [ -z "$bnt" ]; then
        echo "bnt is empty, please set it in env"
        exit 1
    fi
    node_name=""
    if [[ "$node" == *"$bnt"* ]]; then
        node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node}" | awk '{print $1}')
    else
        node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node}-" | awk '{print $1}')
    fi

    if [[ "$node" == "101.16*" ]]; then
      node_name=$(kubectl get pod -o wide | grep $bnt | grep "${node}" | awk '{print $1}')
    fi

    kubectl cp $node_name:$src_file_path $dst_file_path
}

function install_tcconfig() {
    typeset node_name=$1

    # Load deployment config
    if [ -f ../global.json ]; then
        typeset current_dir=$(pwd)
        cd ${SCRIPT_DIR}/..
        sh replace_global_placeholders.sh
        cd $current_dir
        PYPI_MIRROR=$(jq -r '.pypi.mirror_url' ../global.json)
    else
        echo "../global.json not found"
        exit 1
    fi

    ssh_node $node_name "pip3 uninstall -y tcconfig docker requests urllib3"
    ssh_node $node_name "yum install -y python3-urllib3 python3-requests"
    ssh_node $node_name "pip3 install tcconfig==0.23.0 -i ${PYPI_MIRROR}"
}


function host_install() {
    modprobe ifb
    lsmod | grep ifb
    ip link add ifb0 type ifb
    ip link show ifb0
    ip link set ifb0 up
    ip link show ifb0



    dnf clean all
    dnf makecache
    dnf install -y kernel-modules-extra-4.18.0-348.7.1.el8_5.x86_64
    # load module
    modprobe sch_netem
    # verify
    lsmod | grep sch_netem

}

function install_tcconfig_all() {
    bnt=$BNT_NAME
    if [ -z "$bnt" ]; then
        echo "bnt is empty, please set it in env"
        exit 1
    fi
    kubectl get pod | grep $bnt | awk '{print $1}' | while read pod; do
        {
        echo "=== $pod ==="
        install_tcconfig $pod
        } &
    done
    wait 
}

function ps_core_all() {
    bnt=$BNT_NAME
    if [ -z "$bnt" ]; then
        echo "bnt is empty, please set it in env"
        exit 1
    fi
    kubectl get pod | grep $bnt | awk '{print $1}' | while read pod; do
        {
        echo $pod $(ssh_node $pod "cd /deploy/cube_node/cubenet_deploy_agent/bin && ls core* | wc -l")
        }
    done

}




function clear_tc_rule() {
    typeset node_name=$1
    ssh_node $node_name "tcdel eth0 --all"
}


# tc configuration notes: since there are client and server, to configure port 19250 for each node,
# you need to configure both client and server separately.
# tcset configures one-way delay, so one round of RTT will be twice the setting.
# If both client and server are configured, RTT may be 4 times the setting.
function set_delay() {
    typeset node_name=$1
    typeset delay=${2:-'100ms'}
    typeset tcp_port=${3:-19250}
    ssh_node $node_name "tcset eth0 --delay $delay --dst-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --delay $delay --src-port $tcp_port --direction outgoing --add"
    ssh_node $node_name "tcset eth0 --delay $delay --src-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --delay $delay --dst-port $tcp_port --direction outgoing --add"
}

function set_bandwidth() {
    typeset node_name=$1
    typeset rate=${2:-'500Mbps'}
    typeset tcp_port=${3:-19250}
    ssh_node $node_name "tcset eth0 --rate $rate --dst-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --rate $rate --src-port $tcp_port --direction outgoing --add"
    ssh_node $node_name "tcset eth0 --rate $rate --src-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --rate $rate --dst-port $tcp_port --direction outgoing --add"
}

function set_duplicate() {
    typeset node_name=$1
    typeset duplicate=${2:-'5%'}
    typeset tcp_port=${3:-19250}
    ssh_node $node_name "tcset eth0 --duplicate $duplicate --dst-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --duplicate $duplicate --src-port $tcp_port --direction outgoing --add"
    ssh_node $node_name "tcset eth0 --duplicate $duplicate --src-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --duplicate $duplicate --dst-port $tcp_port --direction outgoing --add"
}

function set_loss() {
    typeset node_name=$1
    typeset loss=${2:-'5%'}
    typeset tcp_port=${3:-19250}
    ssh_node $node_name "tcset eth0 --loss $loss --dst-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --loss $loss --src-port $tcp_port --direction outgoing --add"
    ssh_node $node_name "tcset eth0 --loss $loss --src-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --loss $loss --dst-port $tcp_port --direction outgoing --add"
}

function set_reorder() {
    typeset node_name=$1
    typeset reorder=${2:-'5%'}
    typeset tcp_port=${3:-19250}
    ssh_node $node_name "tcset eth0 --delay 1ms --reordering $reorder --dst-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --delay 1ms --reordering $reorder --src-port $tcp_port --direction outgoing --add"
    ssh_node $node_name "tcset eth0 --delay 1ms --reordering $reorder --src-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --delay 1ms --reordering $reorder --dst-port $tcp_port --direction outgoing --add"
}

function set_bit_error() {
    typeset node_name=$1
    typeset corrupt=${2:-'5%'}
    typeset tcp_port=${3:-19250}
    ssh_node $node_name "tcset eth0 --corrupt $corrupt --dst-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --corrupt $corrupt --src-port $tcp_port --direction outgoing --add"
    ssh_node $node_name "tcset eth0 --corrupt $corrupt --src-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --corrupt $corrupt --dst-port $tcp_port --direction outgoing --add"

}

function set_jitter() {
    typeset node_name=$1
    typeset delay=${2:-'100ms'}
    typeset distro=${3:-'50ms'}
    typeset tcp_port=${4:-19250}
    ssh_node $node_name "tcset eth0 --delay $delay --delay-distro $distro --dst-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --delay $delay --delay-distro $distro --src-port $tcp_port --direction outgoing --add"
    ssh_node $node_name "tcset eth0 --delay $delay --delay-distro $distro --src-port $tcp_port --direction incoming --add"
    ssh_node $node_name "tcset eth0 --delay $delay --delay-distro $distro --dst-port $tcp_port --direction outgoing --add"
}

# passwordless SSH login setup
function set_ssh_login() {
      bnt=$BNT_NAME
      if [ -z "$bnt" ]; then
          echo "bnt is empty, please set it in env"
          exit 1
      fi

      # Load SSH config from global.json
      if [ -f ../global.json ]; then
           typeset current_dir=$(pwd)
           cd ${SCRIPT_DIR}/..
           sh replace_global_placeholders.sh
           cd $current_dir
          SSH_COMMENT=$(jq -r '.ssh.comment' ../global.json)
          SSH_PUB_KEY_PATH=$(jq -r '.ssh.public_key_path' ../global.json)
      else
          echo "../global.json not found"
          exit 1
      fi

      kubectl get pod | grep $bnt | awk '{print $1}' | while read pod; do
          {
          echo "=== $pod ==="
          kubectl exec $pod -- bash -c "ssh-keygen -t rsa -b 4096 -C '${SSH_COMMENT}' -f ~/.ssh/id_rsa -N '' -q"
          typeset pub=$(cat $SSH_PUB_KEY_PATH)
          kubectl exec -it $pod -- bash -c "echo $pub >> ~/.ssh/authorized_keys"
          } &
      done
      wait
}


# generate network topology file
function generate_topology_file() {
  typeset topology_type=$1 # bus, ring, star, tree, hybrid, note: environment defaults to full mesh
  typeset domain_labels=$2 # range of read-only nodes to set, node1,node2,node3, recommend at least 6 for hybrid type, at least 3 for other types
  typeset consensus_domain_label=$3 # configure consensus nodes to connect to this network topology, only one node needs to be set
  IFS=',' read -ra domains <<< "$domain_labels"
  IFS=',' read -ra consensus_domains <<< "$consensus_domain_label"
  typeset domain_ips_string=''
  typeset consensus_domain_ips_string=''
  for domain_label in "${domains[@]}"; do
      domain_ip=$(jq -r ".default.nodes.$domain_label.ip" "deploy/conf/framework.json")
      if [ -z "$domain_ips_string" ]; then
          domain_ips_string="$domain_ip"
      else
          domain_ips_string="$domain_ips_string,$domain_ip"
      fi
  done
  for consensus_domain_label in "${consensus_domains[@]}"; do
      consensus_domain_ip=$(jq -r ".default.nodes.$consensus_domain_label.ip" "deploy/conf/framework.json")
      if [ -z "$consensus_domain_ips_string" ]; then
          consensus_domain_ips_string="$consensus_domain_ip"
      else
          consensus_domain_ips_string="$consensus_domain_ips_string,$consensus_domain_ip"
      fi
  done
  echo "domain_ips_string: $domain_ips_string"
  echo "consensus_domain_ips_string: $consensus_domain_ips_string"
  python3 generate_network_topology.py $topology_type $domain_ips_string $consensus_domain_ips_string
}


# clear network topology rules
function clean_topology_rules() {
    bnt=$BNT_NAME
    if [ -z "$bnt" ]; then
        echo "bnt is empty, please set it in env"
        exit 1
    fi
    kubectl get pod | grep $bnt | awk '{print $1}' | while read pod; do
      {
        ssh_node $pod "iptables -F INPUT 2>/dev/null || true; iptables -F OUTPUT 2>/dev/null || true"
      } &
    done
}

# set network topology
function set_topology_rules() {
    clean_topology_rules
    index=0
    for i in $(cat node_rules.json | jq -cr '.|keys|.[]' | sort -V); do
        echo "Applying rules for $i"
        rule=$(jq -r --arg domain "$i" '.[$domain]' node_rules.json)
        if [ -n "$rule" ]; then
            {
               ssh_node $i "$rule || true"
            } &
        else
            echo "No rules found for $i"
        fi
    done
}

function show_result_msg() {
   typeset msg_id=$1
    bnt=$BNT_NAME
    if [ -z "$bnt" ]; then
        echo "bnt is empty, please set it in env"
        exit 1
    fi
    kubectl get pod | grep $bnt | awk '{print $1}' | while read pod; do
      {
        echo $pod  $(ssh_node $pod "grep 'KTestSendBroadcastReq message type' -r /deploy/cube_node/cubenet_deploy_agent/log | grep msg_id:$msg_id | wc -l")
      } &
    done
}

function show_date() {
   typeset msg_id=$1
    bnt=$BNT_NAME
    if [ -z "$bnt" ]; then
        echo "bnt is empty, please set it in env"
        exit 1
    fi
    kubectl get pod | grep $bnt | awk '{print $1}' | while read pod; do
      {
        echo $pod  $(ssh_node $pod "date")
      } &
    done
}