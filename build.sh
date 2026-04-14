#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

set -e

target=${1:-"all"}

mkdir -p ./bin
/usr/bin/rm -rf ./bin/*
/usr/bin/rm -rf bazel-bin/generated/*

enablegperfcpu=OFF
enablegperfheap=OFF
dbg_or_opt="-c dbg --cxxopt=-g"
#dbg_or_opt="-c opt"

#babassl_or_tongsuo="tongsuo"
babassl_or_tongsuo="tongsuo_840"

# Load config from global.json
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
GLOBAL_CONF="${SCRIPT_DIR}/global.json"

if [ -f "${GLOBAL_CONF}" ]; then
    sh replace_global_placeholders.sh
    BAZEL_CACHE=$(jq -r '.bazel.remote_cache' "${GLOBAL_CONF}")
    OSSUTIL_URL=$(jq -r '.oss.ossutil_url' "${GLOBAL_CONF}")
    OSSUTIL_CONFIG_URL=$(jq -r '.oss.ossutil_config_url' "${GLOBAL_CONF}")
    OSS_BUCKET=$(jq -r '.oss.oss_bucket' "${GLOBAL_CONF}")
    OSS_PATH=$(jq -r '.oss.oss_path' "${GLOBAL_CONF}")
    OSS_PROTOCOL=$(jq -r '.oss.oss_protocol' "${GLOBAL_CONF}")

    if [ "$BAZEL_CACHE" = "null" ] || [ -z "$BAZEL_CACHE" ]; then
        echo "Error: bazel.remote_cache not found in global.json"
        exit 1
    fi
else
    echo "Error: global.json not found"
    exit 1
fi

# Base parameters
bazel_args="--remote_cache=${BAZEL_CACHE} --jobs=12 --subcommands ${dbg_or_opt} --cxxopt=-Wno-pessimizing-move --cxxopt=-Wno-deprecated-declarations --define ssl_distrib=${babassl_or_tongsuo} --define ENABLE_GPERF_CPU=${enablegperfcpu} --define ENABLE_GPERF_HEAP=${enablegperfheap}"

mkdir -p ./bin/ ./tools/cubenet_deploy/bin/

# Generate SSZ header files if not exist
generate_ssz_headers() {
    if [ ! -f "src/libraries/types/cubenet.ssz.h" ] || [ ! -f "src/libraries/types/cubenet.h" ]; then
        echo "Generating SSZ header files..."
        bazel build //src/schema:_cubenet_ssz         ${bazel_args}
        cp -f bazel-bin/src/schema/cubenet.h      ./src/libraries/types/cubenet.h
        cp -f bazel-bin/src/schema/cubenet.ssz.h ./src/libraries/types/cubenet.ssz.h
    fi
}

case $target in
  ut)
    bazel build //test:test_cubenet ${bazel_args} --define CUBE_ENABLE_UT_MODE=ON
    ;;
  ut_coverage)
    bazel build //test:test_cubenet ${bazel_args} \
      --define CUBE_ENABLE_UT_MODE=ON \
      --define COVERAGE=ON \
      --copt=-fpic \
      --copt=-fno-inline \
      --collect_code_coverage \
      --compilation_mode=dbg \
      --copt -g \
      --copt=-O0
    ;;
  ssz)
    bazel build //src/schema:cubenet_ssz         ${bazel_args}
    bazel build //example/p2p_node/schema:_consensus_ssz ${bazel_args}
    cp -f bazel-bin/src/schema/cubenet.h      ./src/libraries/types/cubenet.h
    cp -f bazel-bin/src/schema/cubenet.ssz.h ./src/libraries/types/cubenet.ssz.h
    cp -f bazel-bin/example/p2p_node/schema/consensus.h  example/p2p_node/schema/consensus.h
    cp -f bazel-bin/example/p2p_node/schema/consensus.ssz.h  example/p2p_node/schema/consensus.ssz.h
    ;;
  tcp)
#    generate_ssz_headers
    bazel build //example/tcp_client:tcp_client   ${bazel_args}
    bazel build //example/tcp_server:tcp_server   ${bazel_args}
    ;;
  cube_node)
#    generate_ssz_headers
    bazel build //example/cube_node:cube_node     ${bazel_args}
    cp -f bazel-bin/example/cube_node/cube_node ./bin/
    cp -f bazel-bin/example/cube_node/cube_node ./tools/cubenet_deploy/bin/
    ;;
  p2p_node)
#    generate_ssz_headers
    bazel build //example/p2p_node:p2p_node      ${bazel_args}
    cp -f bazel-bin/example/p2p_node/p2p_node ./bin
    #cp -f ./bin/p2p_node ./integration_test/deploy/bin/
    ;;
  p2p_node_for_image)
#    generate_ssz_headers
    bazel build //example/p2p_node:p2p_node      ${bazel_args}
    cp -f bazel-bin/example/p2p_node/p2p_node ./bin
    rm -rf ossutil64
    rm -rf ossutilconfig
    wget "${OSSUTIL_URL}"
    wget "${OSSUTIL_CONFIG_URL}"
    chmod 755 ossutil64
    ./ossutil64 cp  ./bin/p2p_node ${OSS_PROTOCOL}://${OSS_BUCKET}/${OSS_PATH} --config-file=ossutilconfig-album-dev -f
    ;;
  all)
#    generate_ssz_headers
    bazel build //test:test_cubenet ${bazel_args} --define CUBE_ENABLE_UT_MODE=ON
    bazel build //example/tcp_client:tcp_client   ${bazel_args}
    bazel build //example/tcp_server:tcp_server   ${bazel_args}
    bazel build //example/p2p_node:p2p_node       ${bazel_args}
    bazel build //example/cube_node:cube_node     ${bazel_args}
    bazel build //example/build_p2p:build_p2p     ${bazel_args}
    bazel build //example/huge_p2p:huge_p2p_pr    ${bazel_args}
    bazel build //src/p2p_network:libcubenet.so   ${bazel_args}
    bazel build //example/huge_p2p:test           ${bazel_args}
    bazel build //tools/cube_data:cube_data       ${bazel_args}
    ;;
  *)
    echo "unknown target: ${target}"
esac