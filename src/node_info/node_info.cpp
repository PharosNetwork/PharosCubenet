// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/node_info/node_info.h"

#include <limits>

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {

CubeVersionFull CubeVersionFull::Parse(const std::string& line) {
    try {
        if (line.empty()) {
            CUBE_LOG_WARN("CubeVersionFull parse failed, empty line");
            return CubeVersionFull{};
        }

        std::vector<std::string> fields;
        fields.reserve(8);

        std::stringstream ss(line);
        std::string field;

        while (std::getline(ss, field, ';')) {
            fields.push_back(std::move(field));  // Don't trim, preserve original content
        }

        while (fields.size() < 8) {
            fields.push_back("");
        }

        return CubeVersionFull{.version_full_ = line,
                               .version_ = std::move(fields[0]),
                               .branch_ = std::move(fields[1]),
                               .commit_hash_ = std::move(fields[2]),
                               .commit_info_ = std::move(fields[3]),
                               .build_date_ = std::move(fields[4]),
                               .build_user_ = std::move(fields[5]),
                               .build_host_ = std::move(fields[6]),
                               .md5_ = std::move(fields[7])};
    } catch (std::exception& e) {
        CUBE_LOG_WARN("CubeVersionFull parse failed, catch exception:%s, line:%s", e.what(), line.c_str());
    }

    return CubeVersionFull{};
}

void CubeVersionFull::Print() const {
    /*
    printf("================================================\n");
    printf("cube_node version: %s\n", version_.c_str());
    printf("git branch: %s\n", branch_.c_str());
    printf("git commit info: %s\n", commit_info_.c_str());
    printf("git commit hash: %s\n", commit_hash_.c_str());
    printf("build date: %s\n", build_date_.c_str());
    printf("build user: %s\n", build_user_.c_str());
    printf("build host: %s\n", build_host_.c_str());
    printf("MD5: %s\n", md5_.c_str());
    printf("================================================\n");
    */
    CUBE_LOG_INFO("CubeVersionFull print:%s", version_full_.c_str());
}


void NodeInfo::SetVersion(const std::string& version) {
    // such as 2.6.16;feature_fix_waiting_connect_circle_happen_cmid;af3902189b9998e5a44fd370ccb9a8d4009a99b2;af39021 add CUBE_ prefix in printversion;2025-12-09 08:14:54;root;egumomng-0-006001198203;3c47e469b587796705e4136653c323e7;
    std::unique_lock<std::mutex> lock(m_);
    version_ = version;

    try {
        version_full_ = CubeVersionFull::Parse(version_);
    } catch (const std::exception& e) {
        CUBE_LOG_WARN("CubeVersionFull parse failed, catch exception:%s, line:%s", e.what(), version_.c_str());
    }
}

CubeVersionFull NodeInfo::GetVersionFull() const {
    std::unique_lock<std::mutex> lock(m_);
    return version_full_;
}

std::string NodeInfo::GetVersion() const {
    std::unique_lock<std::mutex> lock(m_);
    return version_;
}

}  // namespace cubenet
