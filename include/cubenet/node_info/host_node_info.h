// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_NODE_INFO_HOST_NODE_INFO_H_
#define CUBENET_INCLUDE_NODE_INFO_HOST_NODE_INFO_H_

#include <cassert>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "include/cubenet/utils/p2p_utils.h"

namespace cubenet {

class GlobalHost;

class HostNodeInfo {
public:
    HostNodeInfo();
    ~HostNodeInfo();

    bool Init(const std::string& local_ip, uint16_t local_port, KadKeyPtr kad_key);
    bool Init(const std::vector<NodeEndPoint>& endpoints, KadKeyPtr kad_key);
    void SetKadKey(KadKeyPtr kad_key);
    void SetPubKey(const std::string& pubkey);
    void Reset();

    std::string Xid() const;
    std::string GetKadKeyPrefix() const;
    std::string GetNid() const;
    KadKeyPtr KadKey() const;
    std::vector<NodeEndPoint> GetNodeEndPoints() const;
    void UpdateNodeEndPoints(const std::vector<NodeEndPoint>& endpoints);

private:
    mutable std::mutex kad_key_mutex_;
    KadKeyPtr kad_key_{nullptr};
    std::vector<NodeEndPoint> endpoints_;
    std::string pubkey_;
    // just cache for better performance
    std::string kadkey_prefix_;
    std::string nid_;
    std::string xid_;
};

using HostNodeInfoPtr = std::shared_ptr<HostNodeInfo>;

class GlobalHost {
public:
    GlobalHost();
    ~GlobalHost();

    void SetKadKey(KadKeyPtr kad_key);
    void SetNetworkId(uint64_t network_id);
    uint64_t GetNetworkId() const;
    void SetVerificationInfo(const std::string& verification_info);
    std::string GetVerificationInfo() const;
    KadKeyPtr KadKey() const;
    std::string GetNid() const;
    std::string GetKadKeyPrefix() const;
    std::string Xid() const;
    std::vector<NodeEndPoint> GetNodeEndPoints() const;

private:
    mutable std::mutex m_;
    HostNodeInfoPtr host_node_;
    std::string private_key_file_;
    std::string key_passwd_;
    uint64_t network_id_{0};
    std::string verification_info_;
};

using GlobalHostPtr = std::shared_ptr<GlobalHost>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_NODE_INFO_HOST_NODE_INFO_H_
