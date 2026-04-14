#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

## This script is used to prepare ctest environment
typeset current_dir=`pwd`

# cmake begin
if [ ! -d "./build/" ];then
    mkdir build && cd build
else
    cd build
fi

# clean previous result
find -L . -name "*.gcda" | xargs /bin/rm -f
find -L . -name "*.gcno" | xargs /bin/rm -f

cmake .. -DTESTS=ON
cd ..
rm -rf ${current_dir}/build/test/test_cubenet

ln -s ${current_dir}/bazel-bin/test/test_cubenet ${current_dir}/build/test/test_cubenet
