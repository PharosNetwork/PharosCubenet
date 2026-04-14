#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

echo "start all tests......"

current_dir=`pwd`

# build test_cubenet with cov
cd ../../
WORKSPACE=`pwd`

sh build.sh ut
sh test.sh
cd ${WORKSPACE}/build/test && ln -s ../../bazel-out ./bazel-out

cd $WORKSPACE/build
#ctest -j8
#ctest --output-on-failure --repeat until-pass:50 -j 8
#ctest -j16 -R CubeAdminHttpsTests -V
