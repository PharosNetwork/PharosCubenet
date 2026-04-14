# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

sh generate_wxb_deploy_json.sh kata-p2p-node-64-node
rm -rf ../framework.json
rm -rf ../deploy/conf/ports.json
rm -rf ../deploy/conf/framework.json
cd ..
python3 main.py --generate_framework all
python3 main.py --case_id case25
#python3 main.py --case_id case28