#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

set -euo pipefail   # Strongly recommended: exit on error, undefined variable error

# More robust way to get the parent directory of the script (recommended)
SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
WORKSPACE="$( cd "${SCRIPT_DIR}/../../" && pwd )" || { echo "cd failed"; exit 1; }

echo "=== Running mycpplint on include ==="
python3 mycpplint.py "${WORKSPACE}/include" > c1.log 2>&1

echo "=== Running statistic.sh on c1.log ==="
sh statistic.sh c1.log   # Change to bash statistic.sh if needed

echo "=== Running mycpplint on src ==="
python3 mycpplint.py "${WORKSPACE}/src" > c2.log 2>&1

echo "=== Running statistic.sh on c2.log ==="
sh statistic.sh c2.log

echo "All done. Logs: c1.log and c2.log"
