// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_ADMIN_NID_TABLES_H_
#define CUBENET_INCLUDE_ADMIN_NID_TABLES_H_

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <boost/serialization/singleton.hpp>

namespace cubenet {

enum NidTablesDirection : uint16_t {
    kINPUT = 0,
    kOUTPUT,
};

enum NidTablesAction : uint16_t {
    kACCEPT = 0,
    kREJECT,
};

struct NidTablesRule {
    // priority, smaller is high priority
    uint32_t line_num_{0};
    std::string src_ip_;   // --sip
    std::string src_nid_;  // --sid, nid
    uint16_t src_port_{0};
    std::string dst_ip_;   // --dip
    std::string dst_nid_;  // --did, nid
    uint16_t dst_port_{0};
    uint16_t direction_{kINPUT};
    uint16_t action_{kACCEPT};
};

// copy from iptables
class NidTables {
public:
    NidTables() = default;
    ~NidTables() = default;

public:
    // append to last
    bool AddRule(NidTablesRule& rule);
    // insert at index position
    bool InsertRule(NidTablesRule& rule, uint32_t index);
    // replace rule at index postion
    bool UpdateRule(NidTablesRule& rule, uint32_t index);
    bool RemoveRule(uint32_t index);
    // remove all rules
    bool ClearRules();
    void PrintRules() const;

    // query rule, specially for INPUT data
    bool MatchInputRule(NidTablesRule& match_rule, const std::string& rule_src_nid) const;
    // query rule, specially for INPUT data
    bool MatchInputRule(NidTablesRule& match_rule, const std::string& rule_src_ip,
                        uint16_t rule_src_port) const;
    // query rule, specially for INPUT data
    bool MatchInputRule(NidTablesRule& match_rule, const std::string& rule_src_ip,
                        uint16_t rule_src_port, const std::string& rule_src_nid) const;

    // query rule, specially for OUTPUT data
    bool MatchOutputRule(NidTablesRule& match_rule, const std::string& rule_dst_nid) const;
    // query rule, specially for OUTPUT data
    bool MatchOutputRule(NidTablesRule& match_rule, const std::string& rule_dst_ip,
                         uint16_t rule_dst_port) const;
    // query rule, specially for OUTPUT data
    bool MatchOutputRule(NidTablesRule& match_rule, const std::string& rule_dst_ip,
                         uint16_t rule_dst_port, const std::string& rule_dst_nid) const;

    // query rule, normal case
    bool MatchRule(NidTablesRule& match_rule, const std::string& rule_src_ip,
                   const std::string& rule_src_nid, uint16_t rule_src_port,
                   const std::string& rule_dst_ip, const std::string& rule_dst_nid,
                   uint16_t rule_dst_port, uint16_t rule_direction) const;

private:
    // index same as line_num_, smaller is high priority
    std::vector<NidTablesRule> rules_;
    mutable std::mutex rules_mutex_;
};
using NidTablesPtr = std::shared_ptr<NidTables>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_NID_TABLES_H_
