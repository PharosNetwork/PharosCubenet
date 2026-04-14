// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/admin/nid_tables.h"

#include <algorithm>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

bool NidTables::AddRule(NidTablesRule& rule) {
    std::unique_lock<std::mutex> lock(rules_mutex_);

    auto exist_check = [&rule](const NidTablesRule& r) -> bool {
        if ((rule.src_ip_ == r.src_ip_) && (rule.src_nid_ == r.src_nid_)
            && (rule.src_port_ == r.src_port_) && (rule.dst_ip_ == r.dst_ip_)
            && (rule.dst_nid_ == r.dst_nid_) && (rule.dst_port_ == r.dst_port_)
            && (rule.direction_ == r.direction_) && (rule.action_ == r.action_)) {
            return true;
        }

        return false;
    };

    auto ifind = std::find_if(rules_.begin(), rules_.end(), exist_check);
    if (ifind != rules_.end()) {
        CUBE_LOG_WARN("addrule failed, found exactlly same rule in nidtables");
        return false;
    }

    rule.line_num_ = rules_.size();

    rules_.push_back(rule);
    CUBE_LOG_INFO(
        "addrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
        "dst_port:%u direction:%s "
        "action:%s, total size:%u",
        rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(), rule.src_port_,
        rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(), rule.dst_port_,
        (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
        (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
    return true;
}

bool NidTables::InsertRule(NidTablesRule& rule, uint32_t index) {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    if (index >= rules_.size()) {
        CUBE_LOG_WARN("insertrule failed of index:%u, total size:%u", index, rules_.size());
        return false;
    }

    rule.line_num_ = index;
    auto it = rules_.begin();
    std::advance(it, index);
    rules_.insert(it, rule);

    for (uint32_t i = index + 1; i < rules_.size(); ++i) {
        rules_[i].line_num_ = i;
    }

    CUBE_LOG_INFO(
        "addrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
        "dst_port:%u direction:%s "
        "action:%s, total size:%u",
        rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(), rule.src_port_,
        rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(), rule.dst_port_,
        (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
        (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());

    return true;
}

bool NidTables::UpdateRule(NidTablesRule& rule, uint32_t index) {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    if (index >= rules_.size()) {
        CUBE_LOG_WARN("updaterule failed of index:%u, total size:%u", index, rules_.size());
        return false;
    }

    rule.line_num_ = index;
    rules_[index] = rule;

    CUBE_LOG_INFO(
        "addrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
        "dst_port:%u direction:%s "
        "action:%s, total size:%u",
        rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(), rule.src_port_,
        rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(), rule.dst_port_,
        (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
        (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());

    return true;
}

bool NidTables::RemoveRule(uint32_t index) {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    if (index >= rules_.size()) {
        CUBE_LOG_WARN("removerule failed of index:%u, total size:%u", index, rules_.size());
        return false;
    }

    auto it = rules_.begin();
    std::advance(it, index);

    auto rule = rules_[index];
    rules_.erase(it);

    CUBE_LOG_INFO(
        "addrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
        "dst_port:%u direction:%s "
        "action:%s, total size:%u",
        rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(), rule.src_port_,
        rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(), rule.dst_port_,
        (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
        (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());

    return true;
}

bool NidTables::ClearRules() {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    auto size = rules_.size();
    rules_.clear();

    CUBE_LOG_INFO("clearrules ok of %u rules", size);

    return true;
}

void NidTables::PrintRules() const {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    for (const auto& rule : rules_) {
        CUBE_LOG_INFO(
            "printrule, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
            "dst_port:%u direction:%s "
            "action:%s, total size:%u",
            rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(), rule.src_port_,
            rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(), rule.dst_port_,
            (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
            (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
    }
}

bool NidTables::MatchInputRule(NidTablesRule& match_rule, const std::string& rule_src_nid) const {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    auto rule_direction = kINPUT;

    // for 0 to size -1, from high priority to low priority
    for (const auto& rule : rules_) {
        if ((rule.src_nid_ == rule_src_nid) && (rule.direction_ == rule_direction)) {
            match_rule = rule;

            CUBE_LOG_INFO(
                "matchrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
                "dst_port:%u direction:%s "
                "action:%s, total size:%u",
                rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(),
                rule.src_port_, rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(),
                rule.dst_port_, (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
                (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
            return true;
        }
    }
    return false;
}

bool NidTables::MatchInputRule(NidTablesRule& match_rule, const std::string& rule_src_ip,
                               uint16_t rule_src_port) const {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    auto rule_direction = kINPUT;

    // for 0 to size -1, from high priority to low priority
    for (const auto& rule : rules_) {
        if ((rule.src_ip_ == rule_src_ip) && (rule.src_port_ == rule_src_port)
            && (rule.direction_ == rule_direction)) {
            match_rule = rule;

            CUBE_LOG_INFO(
                "matchrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
                "dst_port:%u direction:%s "
                "action:%s, total size:%u",
                rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(),
                rule.src_port_, rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(),
                rule.dst_port_, (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
                (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
            return true;
        }
    }
    return false;
}

bool NidTables::MatchInputRule(NidTablesRule& match_rule, const std::string& rule_src_ip,
                               uint16_t rule_src_port, const std::string& rule_src_nid) const {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    auto rule_direction = kINPUT;

    // for 0 to size -1, from high priority to low priority
    for (const auto& rule : rules_) {
        if ((rule.src_ip_ == rule_src_ip) && (rule.src_nid_ == rule_src_nid)
            && (rule.src_port_ == rule_src_port) && (rule.direction_ == rule_direction)) {
            match_rule = rule;

            CUBE_LOG_INFO(
                "matchrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
                "dst_port:%u direction:%s "
                "action:%s, total size:%u",
                rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(),
                rule.src_port_, rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(),
                rule.dst_port_, (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
                (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
            return true;
        }
    }
    return false;
}

bool NidTables::MatchOutputRule(NidTablesRule& match_rule, const std::string& rule_dst_nid) const {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    auto rule_direction = kOUTPUT;

    // for 0 to size -1, from high priority to low priority
    for (const auto& rule : rules_) {
        if ((rule.dst_nid_ == rule_dst_nid) && (rule.direction_ == rule_direction)) {
            match_rule = rule;

            CUBE_LOG_INFO(
                "matchrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
                "dst_port:%u direction:%s "
                "action:%s, total size:%u",
                rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(),
                rule.src_port_, rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(),
                rule.dst_port_, (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
                (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
            return true;
        }
    }
    return false;
}

bool NidTables::MatchOutputRule(NidTablesRule& match_rule, const std::string& rule_dst_ip,
                                uint16_t rule_dst_port) const {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    auto rule_direction = kOUTPUT;

    // for 0 to size -1, from high priority to low priority
    for (const auto& rule : rules_) {
        if ((rule.dst_ip_ == rule_dst_ip)
            && (rule.dst_port_ == rule_dst_port)
            && (rule.direction_ == rule_direction)) {
            match_rule = rule;

            CUBE_LOG_INFO(
                "matchrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
                "dst_port:%u direction:%s "
                "action:%s, total size:%u",
                rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(),
                rule.src_port_, rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(),
                rule.dst_port_, (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
                (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
            return true;
        }
    }
    return false;
}

bool NidTables::MatchOutputRule(NidTablesRule& match_rule, const std::string& rule_dst_ip,
                                uint16_t rule_dst_port, const std::string& rule_dst_nid) const {
    std::unique_lock<std::mutex> lock(rules_mutex_);
    auto rule_direction = kOUTPUT;

    // for 0 to size -1, from high priority to low priority
    for (const auto& rule : rules_) {
        if ((rule.dst_ip_ == rule_dst_ip) && (rule.dst_nid_ == rule_dst_nid)
            && (rule.dst_port_ == rule_dst_port) && (rule.direction_ == rule_direction)) {
            match_rule = rule;

            CUBE_LOG_INFO(
                "matchrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
                "dst_port:%u direction:%s "
                "action:%s, total size:%u",
                rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(),
                rule.src_port_, rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(),
                rule.dst_port_, (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
                (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
            return true;
        }
    }
    return false;
}

// query
bool NidTables::MatchRule(NidTablesRule& match_rule, const std::string& rule_src_ip,
                          const std::string& rule_src_nid, uint16_t rule_src_port,
                          const std::string& rule_dst_ip, const std::string& rule_dst_nid,
                          uint16_t rule_dst_port, uint16_t rule_direction) const {
    std::unique_lock<std::mutex> lock(rules_mutex_);

    // for 0 to size -1, from high priority to low priority
    for (const auto& rule : rules_) {
        if ((rule.src_ip_ == rule_src_ip) && (rule.src_nid_ == rule_src_nid)
            && (rule.src_port_ == rule_src_port) && (rule.dst_ip_ == rule_dst_ip)
            && (rule.dst_nid_ == rule_dst_nid) && (rule.dst_port_ == rule_dst_port)
            && (rule.direction_ == rule_direction)) {
            match_rule = rule;

            CUBE_LOG_INFO(
                "matchrule ok, line_num:%u src_ip:%s src_nid:%s src_port:%u dst_ip:%s dst_nid:%s "
                "dst_port:%u direction:%s "
                "action:%s, total size:%u",
                rule.line_num_, rule.src_ip_.c_str(), HexSubstr(rule.src_nid_).c_str(),
                rule.src_port_, rule.dst_ip_.c_str(), HexSubstr(rule.dst_nid_).c_str(),
                rule.dst_port_, (rule.direction_ == kINPUT) ? "INPUT" : "OUTPUT",
                (rule.action_ == kACCEPT) ? "ACCEPT" : "REJECT", rules_.size());
            return true;
        }
    }
    return false;
}

}  // namespace cubenet
