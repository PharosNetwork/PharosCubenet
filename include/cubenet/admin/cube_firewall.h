// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ADMIN_CUBE_FIREWALL_H_
#define CUBENET_INCLUDE_ADMIN_CUBE_FIREWALL_H_

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "include/cubenet/admin/nid_tables.h"

namespace cubenet {

class CubeFirewall {
public:
    CubeFirewall() = default;
    ~CubeFirewall() = default;

public:
    bool AddNodeTables(const std::string& nid, const NidTablesPtr& node_tables);
    bool RemoveTables(const std::string& nid);
    NidTablesPtr QueryNodeTables(const std::string& nid) const;

private:
    // key is nid, why use map here? the only reason is for convenience of multi-thread test
    std::map<std::string, NidTablesPtr> nid_tables_map_;
    mutable std::mutex nid_tables_map_mutex_;
};
using CubeFirewallPtr = std::shared_ptr<CubeFirewall>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_CUBE_FIREWALL_H_
