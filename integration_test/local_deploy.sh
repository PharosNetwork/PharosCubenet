#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

function deploy_mix_prepare() {
  echo "deploy prepare start..."
  mkdir -p deploy/bin
  cp ../bin/p2p_node deploy/bin/p2p_node
  chmod 755 deploy/bin/p2p_node
  network_size=${1:-1}
  ips=${2:-"127.0.0.1"}
  node_index=${3:-0}
  is_add=${4:-0}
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

function deploy_prepare() {
  echo "deploy prepare start..."
  network_size=${1:-4}
  ips=${2:-"127.0.0.1"}
  node_index=${3:-0}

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
  ./ossutil64  cp "${OSS_PROTOCOL}://${OSS_BUCKET}/cubenet/tools/cert.tar.gz" deploy/certs.tar.gz --config-file=ossutilconfig-album-dev -f

    rm -rf deploy/certs
    tar -zxvf deploy/certs.tar.gz -C deploy

  mkdir -p deploy/bin
  cp ../bin/p2p_node deploy/bin/p2p_node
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

function deploy() {
    echo "p2p node start deploy..."
    python3 main.py --stop all
    python3 main.py --deploy all
    echo "p2p node start..."
    python3 main.py --start all
    echo "query p2p node status..."
    python3 main.py --status all
}

function start_send_msg_circle() {
    echo "p2p node start run case..."
    python3 main.py --case_id case28
}

function integration_test() {
    echo "p2p node start integration test..."
    python3 main.py --case_id all --is_init true
}

function start_network_for_chain_test() {
    echo "p2p node start network for chain test..."
    python3 main.py --case_id case33
    sleep 5
    python3 main.py --case_id case34
}

function deploy_mix() {
  is_add=${1:-1}
  node_index_start=${2:-50}
  node_ips=$(kubectl get pod -o wide | grep "mix-deploy" | awk '{match($1, /node-node([0-9]+)/, a); print a[1], $0}' | sort -k1n | grep -Eo ' [0-9]+\.[0-9]+\.[0-9]+\.[0-9]+' | sed 's/^ //' | tr '\n' ',' | sed 's/,$//')
  network_size=$(kubectl get pod -o wide | grep "mix-deploy" | wc -l)
  deploy_mix_prepare $network_size "$node_ips" $node_index_start $is_add
  deploy
  cd tools
  python3 merge_framework_config.py
}

function run() {
    act=${1:-"deploy"}
    if [[ $act == start_send_msg_circle ]]; then
        deploy_prepare
        stop_p2p_node
        deploy
        start_send_msg_circle
    elif [[ $act == deploy ]]; then
        deploy_prepare
        stop_p2p_node
        deploy
    elif [[ $act == integration_test ]]; then
        deploy_prepare
        stop_p2p_node
        deploy
        integration_test
    elif [[ $act == chain ]]; then
        deploy_prepare
        stop_p2p_node
        deploy
        start_network_for_chain_test
    fi
}


function main {
  typeset cmd=$1
  shift 1
  $cmd $@
}
main $@