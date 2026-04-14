// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_TRANSPORT_TRANSPORT_H_
#define CUBENET_INCLUDE_TRANSPORT_TRANSPORT_H_

#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <boost/asio.hpp>
#include <boost/serialization/singleton.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/network/net_event_handler.h"
#include "include/cubenet/node_info/node_info.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/transport/deliver.h"
#include "include/cubenet/utils/enable_shared_from_base.h"
#include "include/cubenet/utils/memory_stat.h"
#include "src/crypto/mycrypto.h"

namespace bp = boost::property_tree;

namespace cubenet {

// when session goes error, call offline callback to remove nodes from neighbor table
using OfflineCallback = std::function<void(const std::string& nid)>;
using OnVerifyNetworkAccessCallback = std::function<bool(const std::string&, const std::string&, uint32_t)>;
using SessionDownCallback = std::function<void(const std::string& nid, NetworkType type, NetworkPriority priority)>;
using CheckFullMeshExistCallback = std::function<bool()>;
using HandshakeNidMismatchCallback = std::function<void(const std::string& nid)>;
using OnAddNodeAfterConnectedCallback = std::function<void(uint32_t lower_spec_version, const std::string& nid, const std::string& pubkey)>;

class TransportMsgId : public boost::serialization::singleton<TransportMsgId> {
public:
    TransportMsgId() = default;
    ~TransportMsgId() = default;

    uint32_t Id() {
        if (s_id == std::numeric_limits<uint32_t>::max()) {
            s_id.store(0);
        }
        return ++s_id;
    }

private:
    std::atomic<uint32_t> s_id{0};
};

#define TransportMsgIdIns TransportMsgId::get_mutable_instance()

class Transport : public NetAcceptEventHandler {
public:
    Transport() = default;
    virtual ~Transport() = default;

public:
    virtual bool Initialize(const CubenetOptions& cubenet_options) = 0;
    virtual bool Startup() = 0;
    virtual bool Shutdown() = 0;
    virtual DeliverPtr GetDeliver(const std::string& nid) = 0;
    virtual void DestroyDeliver(const std::string& nid) = 0;
    virtual void RegisterSessionDownCallback(const std::string& name, SessionDownCallback cb) = 0;
    virtual void RegisterCheckFullMeshExistCallback(CheckFullMeshExistCallback cb) = 0;
    virtual void RegisterHeartbeatFailedCallback(const std::string& name, OfflineCallback cb) = 0;
    virtual void RegisterVerifyNetworkAccessCallback(OnVerifyNetworkAccessCallback cb) = 0;
    virtual void RegisterHandshakeNidMismatchCallback(const std::string& name, HandshakeNidMismatchCallback cb) = 0;
    virtual void RegisterAddNodeAfterConnectedCallback(const std::string& name, OnAddNodeAfterConnectedCallback cb) = 0;
    virtual std::vector<NodeEndPoint> GetNodeEndPoints() const = 0;
    virtual std::map<std::string, DeliverPtr> GetAllDelivers() = 0;
    virtual bool ModifyConfig(const std::map<std::string, std::string>& new_config_map) = 0;
    virtual bool SetMemoryStat(const MemoryStatPtr& mem_stat) = 0;
    virtual MemoryStatPtr GetMemoryStat() const = 0;
    virtual std::map<std::string, std::vector<std::string>> GetAliveCheckInfo() = 0;
    virtual bp::ptree GetAllSessions() = 0;
    virtual mycrypto::Keypair GetKeypair() const = 0;


public:
    static std::shared_ptr<Deliver> CreateDeliverInstance(std::shared_ptr<Transport> transport) {
        return Deliver::CreateInstance(transport);
    }

private:
};
using TransportPtr = std::shared_ptr<Transport>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_TRANSPORT_TRANSPORT_H_
