# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import argparse, sys, os
from datetime import datetime

class VariableStore:
    def __init__(self, values, is_reliable, name_prefix):
        self.values = values
        self.name_prefix = name_prefix
        self.is_reliable = is_reliable

    def get(self, name):
        return self.values.get(self.name_prefix + name)

class MultipleVariableStore:
    def __init__(self):
        self.values = []

    def add_file(self, path, is_reliable, name_prefix = ""):
        result = {}
        with open(path, "r") as f:
            for entry in f.read().split("\n"):
                if entry:
                    key_value = entry.split(' ', 1)
                    key = key_value[0].strip()
                    if key in result:
                        sys.stderr.write("Error: Duplicate key '{}'\n".format(key))
                        sys.exit(1)
                    else:
                        result[key] = key_value[1].strip()
                        print("read key:{0} value:{1} from file:{2}".format(key, key_value[1].strip(), path))
        self.values.append(VariableStore(result, is_reliable, name_prefix))

    def get(self, name):
        for l in self.values:
            result = l.get(name)
            if result is not None:
                return (result, l.is_reliable)
        return (None, False)

def setup_path(file_path):
    header_dir = os.path.normpath(os.path.join(file_path, ".."))
    if not os.path.exists(header_dir):
        os.makedirs(header_dir)

def main():

    parser = argparse.ArgumentParser(description='Bake a git hash into a header & source.')
    parser.add_argument('--header',
                        required=True,
                        help='output header file')
    parser.add_argument('--source',
                        required=True,
                        help='output source file')
    parser.add_argument('--volatile_file',
                         required=True,
                         help='file containing the volatile variables')
    parser.add_argument('--stable_file',
                         required=True,
                         help='file containing the stable variables')
    parser.add_argument('--commit_hash_name',
                         help='variablename of the hash')
    parser.add_argument('--workspace_dirty_name',
                         help='variablename of the boolean communicating if the workspace has no local changes')
    parser.add_argument('--branch_name',
                         help='branch name')
    parser.add_argument('--git_log_latest',
                         help='git log latest')
    parser.add_argument('--version_inc',
                         help='version info')
    
    args = parser.parse_args()

    variables = MultipleVariableStore()
    variables.add_file(args.stable_file, True)
    variables.add_file(args.volatile_file, False)

    (commit_hash, commit_hash_reliable) = variables.get(args.commit_hash_name.strip())
    (is_dirty_str, is_dirty_reliable) = variables.get(args.workspace_dirty_name.strip())
    is_dirty = "0" != is_dirty_str

    program_version, reli =  variables.get(args.version_inc)
    branch_name, reli = variables.get(args.branch_name)
    commit_hash_name, reli = variables.get(args.commit_hash_name)
    git_log_latest, reli = variables.get(args.git_log_latest)
    build_date, reli = variables.get("BUILD_TIMESTAMP")
    build_date = datetime.fromtimestamp(int(build_date)).strftime("%Y-%m-%d %H:%M:%S")
    build_user, reli = variables.get("BUILD_USER")
    build_host, reli = variables.get("BUILD_HOST")
    print("smaugsmaug bazel build info:")
    print(program_version, branch_name, commit_hash_name, git_log_latest, build_date, build_user, build_host)

    setup_path(args.header)
    CPP_HEADER = """
// version.h generated auto by bazel

#pragma once

#include <string>
#include <sstream>

namespace cubenet {{

const std::string CUBE_VERSION_DEFAULT = "0.4.0";
const std::string CUBE_PROGRAM_VERSION = "{0}";
const std::string CUBE_GIT_BRANCH = "{1}";
const std::string CUBE_GIT_COMMIT_HASH = "{2}";
const std::string CUBE_GIT_LOG_LATEST = "{3}";
const std::string CUBE_BUILD_DATE = "{4}";
const std::string CUBE_BUILD_USER = "{5}";
const std::string CUBE_BUILD_HOST = "{6}";


std::string GetMd5();
void PrintVersion();
std::string GetCubeVersion();
std::string GetCubeVersionFull();

}} // end namespace cubenet

""".format(program_version, branch_name, commit_hash_name, git_log_latest, build_date, build_user, build_host)
    print("CPP_HEADER:{0}".format(CPP_HEADER))


    with open(args.header, "w") as f:
        f.write(CPP_HEADER)


    setup_path(args.source)
    CPP_FILE = """

// version.h/cpp generated auto by bazel

#include "generated/version.h"

#include <unistd.h>
#include <cstring>

#include <string>
#include <mutex>
#include <iostream>

namespace cubenet {

std::string GetMd5() {
    static std::string cache_md5;
    static std::once_flag flag;

    std::call_once(flag, []() -> void {
        const uint32_t MAXBUFSIZE = 1024;
        char buf[MAXBUFSIZE];
        int count = readlink( "/proc/self/exe", buf, MAXBUFSIZE);
        if ( count < 0 || count >= (int)MAXBUFSIZE )    {
            return;
        }
        buf[ count ] = '\\0';

        std::string xnode_path = buf;

        std::string md5_cmd = "md5sum " + xnode_path;
        FILE *output = popen(md5_cmd.c_str(), "r");
        if (!output) {
            return;
        }
        char md5_buff[128] = {0};
        if (fgets(md5_buff, sizeof(md5_buff), output) != nullptr) {
            std::string md5_str(md5_buff);
            auto end = md5_str.find(' ');
            if (end != std::string::npos) {
                cache_md5 = md5_str.substr(0, end);
            } else {
                cache_md5 = md5_str;
            }
        }
        pclose(output);
        return;
    });
    
    return cache_md5;
}

void PrintVersion() {
    std::cout << "================================================" << std::endl;
    std::cout << "cube_node version: " << GetCubeVersion() << std::endl;
    std::cout << "git branch: " << CUBE_GIT_BRANCH << std::endl;
    std::cout << "git commit hash: " << CUBE_GIT_COMMIT_HASH << std::endl;
    std::cout << "git commit info: " << CUBE_GIT_LOG_LATEST << std::endl;
    std::cout << "build date: " << CUBE_BUILD_DATE << std::endl;
    std::cout << "build user: " << CUBE_BUILD_USER << std::endl;
    std::cout << "build host: " << CUBE_BUILD_HOST << std::endl;
    std::cout << "MD5:" << GetMd5() << std::endl;
    std::cout << "================================================" << std::endl;
}

std::string GetCubeVersion() {
    if (CUBE_PROGRAM_VERSION == "None") {
        return CUBE_VERSION_DEFAULT;
    }
    return CUBE_PROGRAM_VERSION;
}

std::string GetCubeVersionFull() {
    static std::string cache_version_full;
    static std::once_flag flag;

    std::call_once(flag, []() {
        // Return empty if version info is not available
        if (CUBE_PROGRAM_VERSION == "None" || CUBE_GIT_BRANCH == "None") {
            cache_version_full = "";
            return;
        }

        std::string version_full;

        version_full += GetCubeVersion();
        version_full += ";";

        version_full += CUBE_GIT_BRANCH;
        version_full += ";";

        version_full += CUBE_GIT_COMMIT_HASH;
        version_full += ";";

        version_full += CUBE_GIT_LOG_LATEST;
        version_full += ";";

        version_full += CUBE_BUILD_DATE;
        version_full += ";";

        version_full += CUBE_BUILD_USER;
        version_full += ";";

        version_full += CUBE_BUILD_HOST;
        version_full += ";";

        version_full += GetMd5();
        version_full += ";";

        cache_version_full = version_full;
    });

    return cache_version_full;
}

} // end namespace cubenet

    

    """

    with open(args.source, "w") as f:
        f.write(CPP_FILE)

if __name__ == "__main__":
    main()