// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <memory>
#include <map>

#include <boost/multiprecision/cpp_int.hpp>

namespace cubenet {

using ReturnCodesMap =  std::map<std::string, uint32_t>;
using ReturnCodesMapPtr =  std::shared_ptr<ReturnCodesMap>;

enum CubeErrorCode {
    kSuccess = 0,

    kThrowException,

    kInvalidKadKeyPrefix,
    kInvalidAddress,

    // unicast
    kSendToSelf,
    kSszError,
    kRouteNotFound,
    kDeliverNotFound,
    kSessionNotFound,
    kSessionPriorityNotFound,
    kSessionNotOk,
    kBadMessage,
    kBadMessageEmpty,
    kBadMessageTooLarge,
    kNotEnoughWriteMemory,

    // broadcast
    kInvalidGossip,
    kInvalidNetworkManager,
    kInvalidGossipType,
    kRouteTreeBranchNotFound,

    kError,
};

enum XnetworkId { kDefaultNetwork = 0, kInvalidNetwork = 127 };

enum XgroupId {
    kDefaultGroup = 0,
    kInvalidGroup = 31,
};

enum XroleId {
    kDefaultRole = 0,
    kInvalidRole = 15,
};

// Asia AS, Europe EU, North America NA
// South America SA, Africa AF, Oceania OC
enum XContinentId {
    kAsia = 0,
    kEurope,
    kNorthAmerica,
    kSouthAmerica,
    kAfrica,
    kOceannia,
};

// Temporarily only list a limited number of countries
enum XCountryId {
    kChina = 0,
    kHongkong,

    kSingapore,
    kJapan,
    kIndia,

    kAmerica,
    kBrazil,

    kRussia,
    kEngland,
    kGermany,
    kFrance,
    kItaly,

    kAustralia,

    // max 127
};

enum XProvinceId {
    kDefaultProv = 0,
    kInvalidProv = 63,
};

enum XCityId {
    kDefaultCity = 0,
    kInvalidCity = 15,
};

enum XOperatorId {
    kDefaultOp = 0,
    kInvalidOp = 15,
};

const uint32_t NID_SIZE = 32;
struct __attribute__((packed)) KadKeyNid {
    uint8_t nid_[NID_SIZE] = {0};
};

struct __attribute__((packed)) KadKeyPrefix {
    inline KadKeyPrefix() {
        xnetwork_id_ = kDefaultNetwork;
        xgroup_id_ = kDefaultGroup;
        xrole_id_ = kDefaultRole;
        xcontinent_id_ = kAsia;
        xcountry_id_ = kChina;
        xprovince_id_ = kDefaultProv;
        xcity_id_ = kDefaultCity;
        xoperator_id_ = kDefaultOp;
    }
    uint8_t xnetwork_id_ : 7;
    uint8_t xgroup_id_ : 5;
    uint8_t xrole_id_ : 4;
    uint8_t xcontinent_id_ : 3;
    uint8_t xcountry_id_ : 7;
    uint8_t xprovince_id_ : 6;
    uint8_t xcity_id_ : 4;
    uint8_t xoperator_id_ : 4;
    uint8_t xreserved_[3] = {0};
};
#define KADKEYPREFIX_SIZE (((7 + 5 + 4 + 3 + 7 + 6 + 4 + 4) / 8) + 3)

struct KadKey {
public:
    KadKey() = default;
    ~KadKey() = default;

    KadKey(const KadKey& other) {
        std::memcpy(&xprefix_, &other.xprefix_, KADKEYPREFIX_SIZE);
        std::memcpy(&nid_, &other.nid_, sizeof(nid_));
    }

    KadKey& operator=(const KadKey& other) {
        if (this != &other) {
            std::memcpy(&xprefix_, &other.xprefix_, KADKEYPREFIX_SIZE);
            std::memcpy(&nid_, &other.nid_, sizeof(nid_));
        }
        return *this;
    }

    std::string Get();
    std::string GetKadKeyPrefix();
    std::string GetNid();
    std::string ToString(bool update = false);
    bool FromString(const std::string& xid);
    bool IsBroadcastAddr() const;

public:
    KadKeyPrefix xprefix_;
    KadKeyNid nid_;

private:
    std::string xid_;
};
using KadKeyPtr = std::shared_ptr<KadKey>;
const KadKeyNid BroadcastNodeId = KadKeyNid{};
const KadKeyPrefix DefaultKadKeyPrefix = KadKeyPrefix{};

enum NetworkType : uint32_t {
    kTCP = 0,
    kTLS = 1,
    kLTP = 2, // do not delete, although ltp protocol not supported
    kKCP = 3,
    kHTTP = 4,
    kHTTPS = 5,
    kNOISETCP = 6,
    kWEBSOCKET = 7,
    kUNKNOW = 10,
};

enum NetworkPriority : uint32_t {
    kLEVEL0 = 0,
    kLEVEL1,
    kLEVEL2,
    kLEVEL3,
};

enum AddressType : uint32_t {
    kIPV4 = 0,
    kIPV6 = 1,
    kDOMAIN = 2,
};

enum NpFlag: uint32_t {
    kDefault = 0,
    kINNERDEBUG = 1,
    kOUTSERVICE = 2,
};

struct NodeEndPoint {
    NodeEndPoint() = default;
    // Most common construction method
    NodeEndPoint(const std::string& ip, uint16_t port,
                          uint32_t protocol = NetworkType::kTLS,
                          uint32_t address_type = AddressType::kIPV4,
                          uint32_t np_flag = NpFlag::kDefault)
        : ip_(ip),
          port_(port),
          protocol_(protocol),
          address_type_(address_type),
          np_flag_(np_flag) {}

    // ── Copy/Move ──────────────────────────────────────────
    NodeEndPoint(const NodeEndPoint&) = default;
    NodeEndPoint& operator=(const NodeEndPoint&) = default;

    NodeEndPoint(NodeEndPoint&&) = default;
    NodeEndPoint& operator=(NodeEndPoint&&) = default;

    bool operator<(const NodeEndPoint& other) const {
      if (ip_ != other.ip_) {
        return ip_ < other.ip_;
      }
      if (port_ != other.port_) {
        return port_ < other.port_;
      }
      return protocol_ < other.protocol_;
    }

    std::string ToPrintString() const {
      std::string print_str = std::string("NodeEndPoint: ");
      char buf[128];
      bzero(buf, sizeof(buf));
      snprintf(buf, sizeof(buf),
               "ip:%s port:%u protocol:%u address_type:%u np_flag:%u", ip_.c_str(),
               port_, protocol_, address_type_, np_flag_);
      print_str += std::string(buf, strlen(buf));
      return print_str;
    }

    // ip is ipv4 or ipv6 or domain
    std::string ip_;
    uint16_t port_;
    uint32_t protocol_{NetworkType::kTLS};
    uint32_t address_type_{AddressType::kIPV4};
    uint32_t np_flag_{NpFlag::kDefault};
};

struct NodeDetail {
    NodeDetail() = default;
    NodeDetail(const std::string& nid, const std::string& ip, uint16_t port)
        : nid_(nid), pubkey_("") {
        NodeEndPoint np{ip, port};
        endpoints_.push_back(np);
    }
    NodeDetail(const std::string& nid, const std::string& ip, uint16_t port,
               const std::string& pub_key)
        : nid_(nid), pubkey_(pub_key) {
        NodeEndPoint np{ip, port};
        endpoints_.push_back(np);
    }
    NodeDetail(const std::string& nid, const std::string& ip, uint16_t port, uint32_t protocol)
        : nid_(nid), pubkey_("") {
        NodeEndPoint np{ip, port, protocol};
        endpoints_.push_back(np);
    }
    NodeDetail(const std::string& nid, const std::string& ip, uint16_t port, uint32_t protocol, uint32_t address_type)
        : nid_(nid), pubkey_("") {
        NodeEndPoint np{ip, port, protocol, address_type};
        endpoints_.push_back(np);
    }
    NodeDetail(const std::string& nid, const std::vector<NodeEndPoint>& nps)
        : nid_(nid), endpoints_{nps}, pubkey_("") {}
    NodeDetail(const std::string& nid, const std::vector<NodeEndPoint>& nps,
               const std::string& pub_key)
        : nid_(nid), endpoints_{nps}, pubkey_(pub_key) {}
    NodeDetail(const NodeDetail& nd)
        : nid_(nd.nid_), endpoints_{nd.endpoints_}, pubkey_(nd.pubkey_) {}

    NodeDetail& operator=(const NodeDetail& nd) {
        if (this == &nd) {
            return *this;
        }
        nid_ = nd.nid_;
        endpoints_ = nd.endpoints_;
        pubkey_ = nd.pubkey_;

        return *this;
    }

    std::string nid_;
    std::vector<NodeEndPoint> endpoints_;
    std::string pubkey_;
};
typedef std::shared_ptr<NodeDetail> NodeDetailPtr;

struct P2pNetworkInfo {
    KadKey kad_key_;
    std::vector<NodeDetail> neighbors_;
};

struct CubeInfo {
    std::vector<P2pNetworkInfo> multi_cubeinfo_;
};

struct SubNetworkRoutingOptions {
    // default p2p network is partial-mesh, choices in [partial, full]
    std::string p2p_mesh_type_{"full"};
    uint32_t max_in_degree_nodes_{1000};
    uint32_t max_out_degree_nodes_{1000};
};

struct P2pContext {
    uint64_t trace_id_        = 0;
    uint64_t block_height_    = 0;
    uint64_t consensus_round_ = 0;
    uint32_t priority_        = 0;
    // 1. Expand various chain info here
    // 2. Error handler call back func can be defined here
    // 3. Expand OpenTelemetry span here
};

struct CubeVersionFull {
  // eg.
  // version_full_:2.6.16;feature_fix_waiting_connect_circle_happen_cmid;af3902189b9998e5a44fd370ccb9a8d4009a99b2;af39021
  // add CUBE_ prefix in printversion;2025-12-09 08:14:54;root;egumomng-0-006001198203;3c47e469b587796705e4136653c323e7;
  std::string version_full_;

  std::string version_;
  std::string branch_;
  std::string commit_hash_;
  std::string commit_info_;
  std::string build_date_;
  std::string build_user_;
  std::string build_host_;
  std::string md5_;

  static CubeVersionFull Parse(const std::string& line);
  void Print() const;
};

}  // namespace cubenet
