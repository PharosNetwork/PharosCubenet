// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/admin/cube_alarm.h"

#include <algorithm>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

AlarmInfoItem::AlarmInfoItem() {
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    timestamp_ = std::chrono::duration_cast<std::chrono::seconds>(duration).count();
}

AlarmInfoItem::AlarmInfoItem(const std::string& action, const std::string& alarm_info)
    : action_(action), alarm_info_(alarm_info) {
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    timestamp_ = std::chrono::duration_cast<std::chrono::seconds>(duration).count();
}

bool CubeAlarmCenter::AddAlarm(const std::string& host_xid, const std::string& action,
                               const std::string& alarm_info) {
    std::unique_lock<std::mutex> lock(alarm_map_mutex_);
    if (action != "add_node" && action != "remove_node" && action != "query_next_route") {
        return false;
    }

    AlarmInfoItem alarm_item(action, alarm_info);
    auto real_action = action;
    if (action == "add_node" || action == "remove_node") {
        real_action = "node_change";
    }
    auto ifind = alarm_map_.find(host_xid);
    if (ifind == alarm_map_.end()) {
        // the first time add alarm
        std::deque<AlarmInfoItem> dq;
        dq.push_back(alarm_item);
        std::map<std::string, std::deque<AlarmInfoItem>> m;
        m.insert(std::make_pair(real_action, dq));
        alarm_map_.insert(std::make_pair(host_xid, m));
    } else {
        // append alarm, dq keep most latest 200 size
        auto& m = ifind->second;
        auto ifind2 = m.find(real_action);
        if (ifind2 == m.end()) {
            // the first new action
            std::deque<AlarmInfoItem> dq;
            dq.push_back(alarm_item);
            m.insert(std::make_pair(real_action, dq));
        } else {
            // append exist action
            while (ifind2->second.size() > 200) {
                ifind2->second.pop_front();
            }
            ifind2->second.push_back(alarm_item);
        }
    }
    CUBE_LOG_INFO("alarm add alarm: action:%s alarm_info:%s", action.c_str(), alarm_info.c_str());
    return true;
}

bool CubeAlarmCenter::GetAlarm(bp::ptree& res) {
    bp::ptree info_root;

    std::unique_lock<std::mutex> lock(alarm_map_mutex_);
    for (const auto& item : alarm_map_) {
        auto host_xid = item.first;
        auto& m = item.second;

        bp::ptree xid_root;
        for (const auto& item2 : m) {
            auto action = item2.first;
            auto& dq = item2.second;

            bp::ptree action_root;
            for (const auto& dq_item : dq) {
                bp::ptree dq_item_root;
                dq_item_root.put("timestamp", dq_item.timestamp_);
                dq_item_root.put("action", dq_item.action_);
                dq_item_root.put("alarm_info", dq_item.alarm_info_);

                action_root.push_back(std::make_pair("", dq_item_root));
            }
            xid_root.put_child(action, action_root);
        }

        auto hex_host_xid = HexEncode(host_xid);
        info_root.put_child(hex_host_xid, xid_root);
    }

    bp::ptree response_root;
    response_root.put("status", "ok");
    response_root.put_child("info", info_root);
    res.put_child("response", response_root);
    return true;
}

}  // namespace cubenet
