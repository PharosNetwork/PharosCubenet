// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/admin/cube_firewall.h"

#include <algorithm>

#include "include/cubenet/log/logging.h"

namespace cubenet {

bool CubeFirewall::AddNodeTables(const std::string& nid, const NidTablesPtr& nid_tables) {
    std::unique_lock<std::mutex> lock(nid_tables_map_mutex_);
    auto ifind = nid_tables_map_.find(nid);
    if (ifind != nid_tables_map_.end()) {
        CUBE_LOG_WARN("addnodetables failed of nid:%s, already exist", nid.c_str());
        return false;
    }

    nid_tables_map_[nid] = nid_tables;

    CUBE_LOG_INFO("addnodetables ok of nid:%s", nid.c_str());
    return true;
}

bool CubeFirewall::RemoveTables(const std::string& nid) {
    std::unique_lock<std::mutex> lock(nid_tables_map_mutex_);
    auto ifind = nid_tables_map_.find(nid);
    if (ifind == nid_tables_map_.end()) {
        CUBE_LOG_WARN("removenodetabels failed of nid:%s, not exist", nid.c_str());
        return false;
    }

    nid_tables_map_.erase(ifind);
    CUBE_LOG_INFO("removenodetables ok of nid:%s", nid.c_str());
    return true;
}

NidTablesPtr CubeFirewall::QueryNodeTables(const std::string& nid) const {
    std::unique_lock<std::mutex> lock(nid_tables_map_mutex_);
    auto ifind = nid_tables_map_.find(nid);
    if (ifind == nid_tables_map_.end()) {
        return nullptr;
    }

    return ifind->second;
}

}  // namespace cubenet
