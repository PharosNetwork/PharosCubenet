# -*- coding: utf-8 -*-
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import subprocess, sys, os

# Get script directory as base path
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))

def main():
    git_branch = get_git_branch(SCRIPT_DIR)
    git_commit_hash = get_git_commit_hash(SCRIPT_DIR)
    git_log_latest = get_git_log_latest(SCRIPT_DIR)
    version = get_version(os.path.join(SCRIPT_DIR, "src/version/version"))

    print("CUBE_GIT_BRANCH {}".format(git_branch))
    print("CUBE_GIT_COMMIT_HASH {}".format(git_commit_hash))
    print("CUBE_GIT_LOG_LATEST {}".format(git_log_latest))
    print("CUBE_GIT_DIRTY {}".format("1"))
    print("CUBE_PROGRAM_VERSION {}".format(version))
    print("DUMMY A")

def get_git_commit_hash(path):
    # git log -1 --format=%H
    # long hash
    # p = subprocess.Popen(["git", "log", "-1", "--format=%H"], cwd=path, stdout=subprocess.PIPE)
    # short hash
    p = subprocess.Popen(["git", "log", "-1", "--format=%h"], cwd=path, stdout=subprocess.PIPE)
    (out, err) = p.communicate()
    if p.returncode != 0:
        sys.exit(p.returncode)
    return out.encode("ascii").strip()

def get_git_branch(path):
    #  git rev-parse --abbrev-ref HEAD
    p = subprocess.Popen(["git", "rev-parse", "--abbrev-ref", "HEAD"], cwd=path, stdout=subprocess.PIPE)
    (out, err) = p.communicate()
    if p.returncode != 0:
        sys.exit(p.returncode)
    return out.encode("ascii").strip()

def get_git_log_latest(path):
    # git log -1 --pretty=oneline --abbrev-commit
    p = subprocess.Popen(["git", "log", "-1", "--pretty=oneline", "--abbrev-commit"], cwd=path, stdout=subprocess.PIPE)
    (out, err) = p.communicate()
    if p.returncode != 0:
        sys.exit(p.returncode)
    return out.encode("ascii").strip()

def get_version(version_path):
    version = '0.0.0'
    if os.path.exists(version_path):
        with open(version_path, 'r') as fin:
            for line in fin:
                version = line.strip()
                break
    print("get_version:{0} from file:{1} cwd:{2}".format(version, version_path, os.getcwd()))
    return version

if __name__ == "__main__":
    main()
