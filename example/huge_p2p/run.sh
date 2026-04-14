#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

ps -ef |grep huge_p2p_pr |awk -F ' ' '{print $2}' |xargs kill -9
rm -rf ./std_*
rm -rf ../log/*

size=$1
begin=$2
end=$3
for((i=$begin;i<$end;i++));
do
echo $i
echo "nohup ./huge_p2p_pr  --index $i --size $size --seed_ip 100.88.242.96 > ./std_$i 2>&1 &"
nohup ./huge_p2p_pr  --index $i --size $size --seed_ip 100.88.242.96 > ./std_$i 2>&1 &
sleep 1
done
