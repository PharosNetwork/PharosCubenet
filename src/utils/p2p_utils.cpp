// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/p2p_utils.h"

#include <sstream>

#include "include/cubenet/utils/utils.h"

namespace cubenet {

std::string KadKeyPrefixToString(const KadKeyPrefix& kadkey_prefix) {
    /*
    std::string kp;
    kp.resize(KADKEYPREFIX_SIZE);
    std::memcpy((void*)kp.data(), &kadkey_prefix, KADKEYPREFIX_SIZE);   // NOLINT
    return kp;
    */
    std::string str(reinterpret_cast<const char*>(&kadkey_prefix), KADKEYPREFIX_SIZE);
    return str;

}

std::string KadKeyNidToString(const KadKeyNid& kadkey_nid) {
    /*
    std::string nid;
    nid.resize(NID_SIZE);
    std::memcpy((void*)nid.data(), &kadkey_nid, NID_SIZE);   // NOLINT
    return nid;
    */
    std::string str(reinterpret_cast<const char*>(&kadkey_nid), NID_SIZE);
    return str;
}

std::string GetNidFromXid(const std::string& xid) {
    auto kad_key_ptr_ = std::make_shared<KadKey>();
    kad_key_ptr_->FromString(xid);
    return kad_key_ptr_->GetNid();
}

bool IsBroadcastAddr(const std::string& xid) {
    if (xid.size() != (KADKEYPREFIX_SIZE + NID_SIZE)) {
        return false;
    }

    static std::string broadcast_nodeid_str = KadKeyNidToString(BroadcastNodeId);
    if (broadcast_nodeid_str == xid.substr(KADKEYPREFIX_SIZE)) {
        return true;
    }
    return false;
}

KadKey CreateBroadcastAddr(const KadKey& other) {
    KadKey broad_kad_key;
    std::memcpy(&broad_kad_key.xprefix_, &other.xprefix_, KADKEYPREFIX_SIZE);
    return broad_kad_key;
}

}  // namespace cubenet
