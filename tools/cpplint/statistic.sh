#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0


total_error_limit=10

echo 'cpplink file is:'$1

grep 'Total errors found:' $1 |awk -F 'Total errors found:' '{print $2}' > value.txt

sum=0
for i in `cat value.txt`
do
	sum=$(($sum+$i))
done

echo total errors: $sum
if [ $sum -gt $total_error_limit ]
then echo The total number of errors in the project is $sum, more than $total_error_limit, so failed
exit 1
fi

echo "The total number of errors in the project is ${sum}, less than $total_error_limit, so succeed"
