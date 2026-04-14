# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

sh generate_wxb_deploy_json.sh kata-p2p-node-64-node
rm -rf ../framework.json
rm -rf ../deploy/conf/ports.json
rm -rf ../deploy/conf/framework.json
cd ..
python3 main.py --generate_framework all
echo "will run case33 with 20 consensus nodes..."

typeset kata_consensus_node_num=${1:-20}
typeset aliyun_consensus_node_num=${2:-80}
typeset default_node_num=${3:-20}


case "$P2PNODE_ENV_TYPE" in
    "kata")
        python3 main.py --case_id case33 $kata_consensus_node_num

        ;;
    "aliyun")
        python3 main.py --case_id case33 $aliyun_consensus_node_num

        ;;
    *)
        python3 main.py --case_id case33 $default_node_num
        ;;
esac
