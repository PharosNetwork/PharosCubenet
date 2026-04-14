// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/p2p_utils.h"

namespace cubenet {

std::string KadKey::Get() { return ToString(); }

std::string KadKey::GetKadKeyPrefix() {
    if (xid_.empty()) {
        ToString();
    }
    // [prefixnid]
    return xid_.substr(0, KADKEYPREFIX_SIZE);
}

std::string KadKey::GetNid() {
    if (xid_.empty()) {
        ToString();
    }
    // [prefixnid]
    return xid_.substr(KADKEYPREFIX_SIZE);
}

std::string KadKey::ToString(bool update) {
    if (update || xid_.empty()) {
        xid_ = KadKeyPrefixToString(xprefix_);
        xid_ += KadKeyNidToString(nid_);
    }
    return xid_;
}

bool KadKey::FromString(const std::string& xid) {
    if (xid.size() != (KADKEYPREFIX_SIZE + NID_SIZE)) {
        return false;
    }

    std::memcpy(&xprefix_, xid.c_str(), KADKEYPREFIX_SIZE);
    std::memcpy(&nid_, xid.c_str() + KADKEYPREFIX_SIZE, NID_SIZE);
    return true;
}

bool KadKey::IsBroadcastAddr() const {
    static std::string broadcast_nodeid_str = KadKeyNidToString(BroadcastNodeId);
    if (broadcast_nodeid_str == KadKeyNidToString(nid_)) {
        return true;
    }
    return false;
}

void NGNode::FromJson(boost::property_tree::ptree& root) {
    id_ = root.get<std::string>("id");
    addr_ = root.get<std::string>("title");
    out_degree_ = root.get<uint16_t>("mainStat");
    in_degree_ = root.get<uint16_t>("secondaryStat");
}

void NGNode::ToJson(boost::property_tree::ptree& root) {
    root.put("id", id_);
    root.put("title", addr_);
    root.put("mainStat", out_degree_);
    root.put("secondaryStat", in_degree_);
    root.put("arc__passed", 0.9);
    root.put("arc__failed", 0.1);
    root.put("subTitle",id_);
    root.put("detail__zone", "load");
}

std::string NGNode::ToJsonString() {
    boost::property_tree::ptree root;
    this->ToJson(root);

    std::ostringstream os;
    boost::property_tree::write_json(os, root, false);
    return os.str();
}

void NGEdge::FromJson(boost::property_tree::ptree& root) {
    id_ = root.get<std::string>("id");
    src_ = root.get<std::string>("source");
    dst_ = root.get<std::string>("target");
    srtt_ = root.get<float>("mainStat");
}

void NGEdge::ToJson(boost::property_tree::ptree& root) {
    root.put("id", id_);
    root.put("source", src_);
    root.put("target", dst_);
    root.put("mainStat", srtt_);  // same as srtt
}

std::string NGEdge::ToJsonString() {
    boost::property_tree::ptree root;
    this->ToJson(root);

    std::ostringstream os;
    boost::property_tree::write_json(os, root, false);
    return os.str();
}

}  // namespace cubenet
