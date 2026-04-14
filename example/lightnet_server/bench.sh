#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

# Read configuration from global.json
GLOBAL_CONFIG="../global.json"

# Extract lightnet bench configuration from global.json
BENCH_HOST=$(grep -A5 '"lightnet"' "$GLOBAL_CONFIG" | grep '"bench_host"' | sed 's/.*": *"\([^"]*\)".*/\1/')
BENCH_PORT=$(grep -A5 '"lightnet"' "$GLOBAL_CONFIG" | grep '"bench_port"' | sed 's/.*: *\([0-9]*\).*/\1/')
BENCH_THREADS=$(grep -A5 '"lightnet"' "$GLOBAL_CONFIG" | grep '"bench_threads"' | sed 's/.*: *\([0-9]*\).*/\1/')
BENCH_CONNECTIONS=$(grep -A5 '"lightnet"' "$GLOBAL_CONFIG" | grep '"bench_connections"' | sed 's/.*: *\([0-9]*\).*/\1/')
BENCH_DURATION=$(grep -A5 '"lightnet"' "$GLOBAL_CONFIG" | grep '"bench_duration"' | sed 's/.*": *"\([^"]*\)".*/\1/')

echo "Bench config: host=${BENCH_HOST}, port=${BENCH_PORT}, threads=${BENCH_THREADS}, connections=${BENCH_CONNECTIONS}, duration=${BENCH_DURATION}"

# Run wrk benchmark with configuration from global.json
wrk -t${BENCH_THREADS} -c${BENCH_CONNECTIONS} -d${BENCH_DURATION} --latency http://${BENCH_HOST}:${BENCH_PORT}/hello

# Use Lua script to send JSON
# wrk -t4 -c200 -d30s --latency -s post_echo.lua http://${BENCH_HOST}:${BENCH_PORT}/echo
