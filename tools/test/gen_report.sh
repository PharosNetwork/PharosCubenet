#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

set -e

echo "start generate report......"

cd ../../
WORKSPACE=`pwd`

cd ${WORKSPACE}/build/test

# Define base path for filtering
BASE_PATH="${WORKSPACE}/build/test/bazel-out/k8-dbg/bin/src"
TEST_PATH="${WORKSPACE}/build/test/bazel-out/k8-dbg/bin/test"

# Capture coverage data from both source and test directories
# This is necessary because header files (like routing_utils.h) are compiled into
# test object files, so their coverage data is in the test directory
lcov -c -o test.info \
     -b ${BASE_PATH} \
     -d ${BASE_PATH} \
     -d ${TEST_PATH} \
     --rc branch_coverage=1 \
     --rc geninfo_unexecuted_blocks=1 \
     --ignore-errors mismatch,mismatch,negative,negative,gcov,gcov,source

# Remove unwanted coverage data
# Keep only source files under src/ and include/ directories
# Exclude all test directories, external, third_party, and specific modules
lcov -r test.info \
     '/usr/*' \
     "${BASE_PATH}/external/*" \
     "${BASE_PATH}/bazel-out/*" \
     "${BASE_PATH}/test/*" \
     "*/third_party/*" \
     '*src/crypto*' \
     '*include/cubenet/utils*' \
     '*src/utils*' \
     '*include/cubenet/network*' \
     '*src/network*' \
     '*src/http_proxy*' \
     '*include/cubenet/http_proxy*' \
     '*include/cubenet/noise*' \
     '*include/cubenet/bloom_filter*' \
     '*include/cubenet/common*' \
     --ignore-errors unused \
     -o coverage.info

/bin/rm -rf report
# Generate HTML report with source path mapping
# Use --substitute to map build paths to actual source paths
# This allows genhtml to find the source files for proper display
genhtml coverage.info -o report \
    --ignore-errors source \
    --synthesize-missing \
    --substitute "s|^${WORKSPACE}/build/test/bazel-out/k8-dbg/bin/src|${WORKSPACE}|"
tar cvf report.tar.gz report

echo "generate unit test cov report.tar.gz done."
echo "go to see report : ${WORKSPACE}/build/test/report.tar.gz"

echo "======================="
cd report
echo ""
echo ""
echo ""
echo "visit this link to view code recoverage: port 8000"
echo ""
echo ""
#python -m SimpleHTTPServer > /dev/null 2>&1 &
python3 -m http.server 8000
echo ""


