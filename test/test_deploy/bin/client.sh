#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

set -vx
/bin/rm -f ../log/client_cubenet.log
export CUBENET_MSG_SEQ_BASE=600000
./tcp_client -t 5 -s 127.0.0.1 --server_port 9991 --protocol 6
