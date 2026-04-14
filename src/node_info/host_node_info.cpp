// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/node_info/host_node_info.h"

#include <limits>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

HostNodeInfo::HostNodeInfo() {}

HostNodeInfo::~HostNodeInfo() {}

bool HostNodeInfo::Init(const std::string& local_ip, uint16_t local_port, KadKeyPtr kad_key) {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    // for host_node_info, just set local_ip and local_port
    // different from seeds
    NodeEndPoint np{local_ip, local_port};
    endpoints_.push_back(np);
    kad_key_ = kad_key;

    kadkey_prefix_ = kad_key_->GetKadKeyPrefix();
    nid_ = kad_key_->GetNid();
    xid_ = kad_key_->Get();

    CUBE_LOG_INFO("host_node_info init local_ip:%s local_port:%u kad_key:%s", local_ip.c_str(),
                  local_port, HexEncode(kad_key->Get()).c_str());
    return true;
}

bool HostNodeInfo::Init(const std::vector<NodeEndPoint>& endpoints, KadKeyPtr kad_key) {
    if (endpoints.empty()) {
        CUBE_LOG_WARN("host_node_info init failed, empty endpoints");
        return false;
    }

    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    // for host_node_info, just set local_ip and local_port
    // different from seeds
    endpoints_ = endpoints;
    kad_key_ = kad_key;

    kadkey_prefix_ = kad_key_->GetKadKeyPrefix();
    nid_ = kad_key_->GetNid();
    xid_ = kad_key_->Get();

    for (const auto& np : endpoints_) {
        CUBE_LOG_INFO(
            "host_node_info init local_ip:%s local_port:%u protocol:%u address_type:%u kad_key:%s",
            np.ip_.c_str(), np.port_, np.protocol_, np.address_type_,
            HexEncode(kad_key->Get()).c_str());
    }
    return true;
}

void HostNodeInfo::Reset() {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    kad_key_ = nullptr;
    endpoints_.clear();
    kadkey_prefix_ = "";
    nid_ = "";
    xid_ = "";
    pubkey_ = "";
}

std::string HostNodeInfo::Xid() const {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    return xid_;
}

KadKeyPtr HostNodeInfo::KadKey() const {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    return kad_key_;
}

void HostNodeInfo::SetKadKey(KadKeyPtr kad_key) {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    kad_key_ = kad_key;

    kadkey_prefix_ = kad_key_->GetKadKeyPrefix();
    nid_ = kad_key_->GetNid();
    xid_ = kad_key_->Get();
}

void HostNodeInfo::SetPubKey(const std::string& pubkey) {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    pubkey_ = pubkey;
}

std::string HostNodeInfo::GetKadKeyPrefix() const {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    return kadkey_prefix_;
}

std::string HostNodeInfo::GetNid() const {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    return nid_;
}

std::vector<NodeEndPoint> HostNodeInfo::GetNodeEndPoints() const {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    return endpoints_;
}

void HostNodeInfo::UpdateNodeEndPoints(const std::vector<NodeEndPoint>& endpoints) {
    std::lock_guard<std::mutex> lock(kad_key_mutex_);
    endpoints_ = endpoints;
}



GlobalHost::GlobalHost() {
    host_node_ = std::make_shared<HostNodeInfo>();
}

GlobalHost::~GlobalHost() {}

void GlobalHost::SetKadKey(KadKeyPtr kad_key) {
    std::unique_lock<std::mutex> lock(m_);
    host_node_->SetKadKey(kad_key);
}

void GlobalHost::SetNetworkId(uint64_t network_id) {
    std::unique_lock<std::mutex> lock(m_);
    network_id_ = network_id;
}

uint64_t GlobalHost::GetNetworkId() const {
    std::unique_lock<std::mutex> lock(m_);
    return network_id_;
}

void GlobalHost::SetVerificationInfo(const std::string& verification_info) {
    std::unique_lock<std::mutex> lock(m_);
    verification_info_ = verification_info;
}

std::string GlobalHost::GetVerificationInfo() const {
    std::unique_lock<std::mutex> lock(m_);
    return verification_info_;
}

KadKeyPtr GlobalHost::KadKey() const {
    std::unique_lock<std::mutex> lock(m_);
    return host_node_->KadKey();
}

std::string GlobalHost::GetNid() const {
    std::unique_lock<std::mutex> lock(m_);
    return host_node_->GetNid();
}

std::string GlobalHost::GetKadKeyPrefix() const {
    std::unique_lock<std::mutex> lock(m_);
    return host_node_->GetKadKeyPrefix();
}

std::string GlobalHost::Xid() const {
    std::unique_lock<std::mutex> lock(m_);
    return host_node_->Xid();
}

std::vector<NodeEndPoint> GlobalHost::GetNodeEndPoints() const {
    std::unique_lock<std::mutex> lock(m_);
    return host_node_->GetNodeEndPoints();
}

}  // namespace cubenet
