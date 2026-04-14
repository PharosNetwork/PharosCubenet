// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_NODE_INFO_NODE_INFO_H_
#define CUBENET_INCLUDE_NODE_INFO_NODE_INFO_H_

#include <atomic>

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/common/struct_define.h"

namespace cubenet {

struct NodeInfo {
public:
    NodeInfo() = default;
    NodeInfo(const NodeInfo& other)
          : state_(other.state_),
          ping_cnt_(other.ping_cnt_.load()),
          score_(other.score_),
          srtt_(other.srtt_),
          rtt_(other.rtt_),
          sync_srtt_(other.sync_srtt_),
          version_(other.version_),
          lower_specversion_(other.lower_specversion_),
          connect_count_(other.connect_count_.load()),
          xid_(other.xid_),
          pubkey_(other.pubkey_),
          endpoints_(other.endpoints_) {
        kad_key_ptr_ = std::make_shared<KadKey>();
        kad_key_ptr_->FromString(xid_);
    }

    NodeInfo& operator=(const NodeInfo& other) {
        if (this != &other) {
            state_ = other.state_;
            ping_cnt_.store(other.ping_cnt_.load());
            score_ = other.score_;
            srtt_ = other.srtt_;
            rtt_ = other.rtt_;
            sync_srtt_ = other.sync_srtt_;
            version_ = other.version_;
            lower_specversion_ = other.lower_specversion_;
            connect_count_.store(other.connect_count_.load());
            xid_ = other.xid_;
            pubkey_ = other.pubkey_;
            kad_key_ptr_ = std::make_shared<KadKey>();
            kad_key_ptr_->FromString(xid_);
            endpoints_ = other.endpoints_;
        }
        return *this;
    }

    ~NodeInfo() = default;

    bool operator<(const NodeInfo& other) const { return xid_ < other.xid_; }

public:
    void SetEndpoints(const std::vector<NodeEndPoint>& endpoints) {
        std::unique_lock<std::mutex> lock(m_);
        endpoints_ = endpoints;
    }

    std::string GetNid() {
        std::unique_lock<std::mutex> lock(m_);
        if (!kad_key_ptr_) {
            kad_key_ptr_ = std::make_shared<KadKey>();
            kad_key_ptr_->FromString(xid_);
        }

        return kad_key_ptr_->GetNid();
    }

    std::string GetHexNid() {
        return HexEncode(GetNid());
    }

    std::string GetHexShortNid() {
        return HexSubstr(GetNid());
    }

    void SetKadKey(const KadKeyPtr& kad_key) {
        std::unique_lock<std::mutex> lock(m_);
        kad_key_ptr_ = kad_key;
        if (xid_.empty()) {
            xid_ = kad_key_ptr_->ToString();
        }
    }

    KadKeyPtr GetKadKey() {
        std::unique_lock<std::mutex> lock(m_);
        if (kad_key_ptr_) {
            return kad_key_ptr_;
        }

        kad_key_ptr_ = std::make_shared<KadKey>();
        kad_key_ptr_->FromString(xid_);
        return kad_key_ptr_;
    }

    std::string GetKadKeyPrefix() {
        std::unique_lock<std::mutex> lock(m_);
        if (!kad_key_ptr_) {
            kad_key_ptr_ = std::make_shared<KadKey>();
            kad_key_ptr_->FromString(xid_);
        }

        return kad_key_ptr_->GetKadKeyPrefix();
    }

    void SetNodeConnectionState(NodeConnectionState s) { state_ = s; }

    bool IsConnected() const {
        if (state_ == NodeConnectionState::Connected) {
            return true;
        }
        return false;
    }

    std::string ToPrintString() const {
        std::unique_lock<std::mutex> lock(m_);
        std::string print_str = std::string("node_info: xid:") + HexSubstr(xid_);
        for (const auto& np : endpoints_) {
            // ip:2a03:b0c0:0:1010::23:1001 port:60000 protocol:0 address_type:1
            char buf[128];
            bzero(buf, sizeof(buf));
            snprintf(buf, sizeof(buf), " ip:%s port:%u protocol:%u address_type:%u", np.ip_.c_str(),
                    np.port_, np.protocol_, np.address_type_);
            print_str += std::string(buf, strlen(buf));
        }

        return print_str;
    }

    std::string ToPrintStringShort() const {
        std::unique_lock<std::mutex> lock(m_);
        std::string print_str = HexSubstr(xid_);
        for (const auto& np : endpoints_) {
            // 2a03:b0c0:0:1010::23:1001:60000
            // 127.0.0.1:9000
            char buf[128];
            bzero(buf, sizeof(buf));
            snprintf(buf, sizeof(buf), " %s:%u", np.ip_.c_str(), np.port_);
            print_str += std::string(buf, strlen(buf));
        }

        return print_str;
    }

    inline float GetSRtt() const {
        return srtt_;
    }

    inline float GetRtt() const {
        return rtt_;
    }

    inline void SetXid(const std::string& xid) {
        std::unique_lock<std::mutex> lock(m_);
        xid_ = xid;

        if (!kad_key_ptr_) {
            kad_key_ptr_ = std::make_shared<KadKey>();
            kad_key_ptr_->FromString(xid_);
        }
    }

    inline std::string Xid() const {
        std::unique_lock<std::mutex> lock(m_);
        return xid_;
    }

    inline void SetPubkey(const std::string& pubkey) {
        std::unique_lock<std::mutex> lock(m_);
        pubkey_ = pubkey;
    }

    inline std::string GetPubkey() const {
        std::unique_lock<std::mutex> lock(m_);
        return pubkey_;
    }

    std::vector<NodeEndPoint> GetEndpoints() const {
        std::unique_lock<std::mutex> lock(m_);
        return endpoints_;
    }

    void SetVersion(const std::string& version);
    CubeVersionFull GetVersionFull() const;
    std::string GetVersion() const;

public:
    NodeConnectionState state_{NodeConnectionState::Pending};
    std::atomic<uint32_t> ping_cnt_{0};
    // same with weight
    float score_{DEFAULT_SRTT};
    float srtt_{DEFAULT_SRTT};
    float rtt_{DEFAULT_RTT};
    bool sync_srtt_{false};
    std::string version_;
    // std::min(local_vinfo.specversion, node.specversion)
    uint32_t lower_specversion_;
    std::atomic<uint32_t> connect_count_{0};

  private:
    std::string xid_;
    KadKeyPtr kad_key_ptr_{nullptr};
    std::string pubkey_;
    mutable std::mutex m_;
    std::vector<NodeEndPoint> endpoints_;
    CubeVersionFull version_full_;
};

typedef std::shared_ptr<NodeInfo> NodeInfoPtr;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_NODE_INFO_NODE_INFO_H_
