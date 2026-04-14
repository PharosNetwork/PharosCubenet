#!/usr/bin/env python
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import os
import os.path
import fnmatch
import sys

def all_files(root, patterns='*', file_exclude='', dir_exclude='',
              single_level=False, yield_folders=False):
    patterns = patterns.split(';')
    file_exclude = file_exclude.split(';')
    dir_exclude = dir_exclude.split(';')
    for path, subdirs, files in os.walk(root):
        if yield_folders:
            files.extend(subdirs)
        files.sort()

        exclude_flag = False
        for expat in dir_exclude:
            for subpath in path.split('/'):
                if fnmatch.fnmatch(subpath, expat):
                    exclude_flag = True
                    break
            if exclude_flag:
                break
        if exclude_flag:
            continue

        for name in files:
            for pattern in patterns:
                if fnmatch.fnmatch(name, pattern):
                    exclude_flag = False
                    for expat in file_exclude:
                        if fnmatch.fnmatch(name, expat):
                            exclude_flag = True
                            break
                    if not exclude_flag:
                        yield os.path.join(path, name)
                        break

        if single_level:
            break


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Please set the absolute path as the first parameter for parse.")
        sys.exit()
    dirname = os.path.dirname(__file__)
    if not dirname:
        dirname = '.'
    cpplint = dirname + "/cpplint.py"

    patterns = "*.cpp;*.h;*.c"
    file_exclude = "mpmc_blocking_q.h;gf256.cpp;gf256.h;*dummy*;*mock*;*_generated.h;*_compacted.h;datastream.h;varint.h;serialize.h;logging.h;bloom_filter.h;bytes_ref.h"
    dir_exclude = "cameron314;erasure_code;crypto;CLI11;contracts;programs;version;types;tfcommon;p2p_ffi;protos"

    for path in all_files(sys.argv[1], patterns, file_exclude, dir_exclude):
        os.system("python " +
                  cpplint +
                  " --verbose=4" +
                  " --linelength=120" +
                  " --filter=-build/header_guard,-legal/copyright,-build/include_order,-build/c++11,-build/c++14,-runtime/string %s" % path)
