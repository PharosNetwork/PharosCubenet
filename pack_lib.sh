# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

mkdir -p ./lib
/usr/bin/rm -rf ./lib/*.a

find ./bazel-bin/*  -name "*.a" -exec cp "{}" ./lib \;

cd ./lib

ls *.a |wc -l

/usr/bin/rm -rf *.o

for f in `ls *.a`
do

echo $f
ar x $f

done

#/usr/bin/rm -rf *.a

#ar cq libcubenet.a *.o
ar cru libcubenet.a *.o

/usr/bin/rm -rf *.o


