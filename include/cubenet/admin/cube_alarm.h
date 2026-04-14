// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_ADMIN_CUBE_ALARM_CENTER_H_
#define CUBENET_INCLUDE_ADMIN_CUBE_ALARM_CENTER_H_

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/test_utils.h"

namespace bp = boost::property_tree;

namespace cubenet {

struct AlarmInfoItem {
public:
    AlarmInfoItem();
    AlarmInfoItem(const std::string& action, const std::string& alarm_info);
    ~AlarmInfoItem() = default;

    std::string action_;
    std::string alarm_info_;
    uint64_t timestamp_;
};

class CubeAlarmCenter {
public:
    CubeAlarmCenter() = default;
    ~CubeAlarmCenter() = default;

public:
    bool AddAlarm(const std::string& host_xid, const std::string& method,
                  const std::string& alarm_info);

public:
    bool GetAlarm(bp::ptree& res);

private:
    mutable std::mutex alarm_map_mutex_;
    // key is xid(maybe exist multi-subnet)
    std::map<std::string /*xid*/, std::map<std::string /*action*/, std::deque<AlarmInfoItem>>>
        alarm_map_;
};
using CubeAlarmCenterPtr = std::shared_ptr<CubeAlarmCenter>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_CUBE_ALARM_CENTER_H_
