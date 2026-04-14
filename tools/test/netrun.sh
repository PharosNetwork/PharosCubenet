#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

set -e
set -vx

typeset act=${1}

function do_build {
  typeset current_dir0=`pwd`
  # build test_cubenet with cov
  cd ../../
  WORKSPACE=`pwd`

  source bzl_test_cubenet.sh
  source test.sh
  cd ${WORKSPACE}/build/test && ln -svnf ../../bazel-out ./bazel-out
  cd ${current_dir0}
}

if [[ $act == "withbuild" ]]; then
  do_build
  echo code=$?
fi
pwd

export CUBENET_NETWORK_SIZE=30
export CUBENET_KEEP_CHECK_COUNT=20
export CUBENET_MAX_CONN_RETRY_COUNT=3000
export CUBENET_CHECK_NETREADY_USE_SLEEP=1
export CUBENET_MAX_SLEEP_AFTER_REPRODUCE=10
export CUBENET_MAX_ALLOW_OK_TO_ERROR=3
export CUBENET_MAX_HANG_TIME=999999

export CUBENET_CONF_CONNECT_TIMEOUT=60000
export CUBENET_CONF_HEARTBEAT_INTERVAL=3000
export CUBENET_CONF_HEARTBEAT_LOST_COUNT=100

typeset count=0
while true; do
  ((count++)) || true
  echo "====== count=$count  $(date +'%Y%m%d_%H%M%S')"
  (cd ../../build/test; /bin/rm -rf ../log/*.log ../log/log*; ./test_cubenet -t P2pNetworkTests/P2pNetworkTestsFullMeshNoDeadlock; echo $? > exit_code) || true
  typeset code=$(cat ../../build/test/exit_code)
  [[ $code -ne 0 ]] && echo "error occured code=$code" && break
  #(cd ../../build/log; if grep -R "HandleNeighborCheckResponse ok, remove node" .; then echo "PingPong make sense"; sleep infinity; fi) || true
  #read
  #(cd ../../build/test; /bin/rm -rf ../log/*.log; ./test_cubenet -t P2pNetworkTests/P2pNetworkTestsMultilayerMulticast) || true
  #read
  #sleep 1
done

