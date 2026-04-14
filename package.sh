# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

cd tools

rm -f ./cubenet_deploy.tar.gz
tar --exclude="cubenet_deploy/bin/huge_p2p_pr_*"  -zcvf cubenet_deploy.tar.gz cubenet_deploy

cd ../
mv tools/cubenet_deploy.tar.gz .
