#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

echo "start all tests......"

typeset current_dir=`pwd`
typeset PJROOT="$(cd ../.. && pwd)"

# build test_cubenet with cov
cd ${PJROOT}
sh build.sh ut_coverage

# prepare ctest environment
sh test.sh
cd ${PJROOT}/build/test && ln -s ../../bazel-out ./bazel-out

# run ut case
cd ${PJROOT}/build
#ctest
typeset exit_code=$?

ctest --output-on-failure --repeat until-pass:30 -j 8
#ctest -j 8
#ctest -R CubemliaTableTests -j 8
# ctest -R P2pNetworkImplTests
# ctest -R P2pNetworkTests/P2pNetworkTestsAddNetworkFullMeshNoise
# ctest -R P2pNetworkTests/P2pNetworkTestsAddNetworkFullMeshTcp
# ctest -R P2pNetworkTests/P2pNetworkTestsMstBroadcastTcp

# generate report
cd ${current_dir}
sh gen_report.sh

exit ${exit_code}
