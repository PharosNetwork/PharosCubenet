#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

set -vx
/bin/rm -f ../log/cubenet.log
./tcp_server -p 9991 -t 5 --protocol 6

