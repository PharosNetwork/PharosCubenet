// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "include/cubenet/transport/connection_manager_wrapper.h"

#include <unordered_map>

#include "include/cubenet/metrics/metrics.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/transport/transport_impl.h"
#include "include/cubenet/log/logging.h"
#include "pamir/cetina/cetina.h"
#include "src/schema/cubenet.ssz.h"
#include "include/cubenet/utils/enable_shared_from_base.h"

namespace cubenet {

ConnectionManagerWrapper::ConnectionManagerWrapper(const std::shared_ptr<MessageHandlerManager>& message_handler,
                                                   const std::shared_ptr<GlobalHost>& global_host, const CubeAdminPtr& cube_admin) {
    message_handler_ = message_handler;
    global_host_ = global_host;
    transport_ = std::make_shared<TransportImpl>(message_handler_, global_host_, cube_admin);
    connection_thread_group_ = std::make_shared<IoCtxThreadGroup>();
    cube_admin_ = cube_admin;
}

ConnectionManagerWrapper::~ConnectionManagerWrapper() {
}

bool ConnectionManagerWrapper::Initialize(const CubenetOptions& cubenet_options, const std::vector<NodeDetail>& boot_seeds) {
    cubenet_options_ = cubenet_options;
    boot_seeds_ = boot_seeds;

    if (!connection_thread_group_->Initialize("cube_conwpr", 1)) {
        CUBE_LOG_ERROR("initialize failed bcz thread group init failed.");
        return false;
    }
    auto io_ctx = connection_thread_group_->GetIoContext();
    if (!io_ctx) {
        CUBE_LOG_ERROR("GetIoContext failed");
        return false;
    }
    metric_network_interval_ = std::chrono::milliseconds(cubenet_options_.connection_options_.metirc_network_interval_);

    dump_networks_timer_.reset(new Timer(*io_ctx));
    metric_network_timer_.reset(new Timer(*io_ctx));
    AddInnerHandler();
    transport_->Initialize(cubenet_options_);

    transport_->RegisterCheckFullMeshExistCallback(
        std::bind(&ConnectionManagerWrapper::OnCheckFullMeshExist,
                  shared_from_this()));

    transport_->RegisterVerifyNetworkAccessCallback(
        std::bind(&ConnectionManagerWrapper::OnVerifyNetworkAccess,
                  shared_from_this(), std::placeholders::_1, std::placeholders::_2,
                  std::placeholders::_3));
    return true;
}

bool ConnectionManagerWrapper::StartUp() {
    CUBE_LOG_INFO("StartUp >>>");
    if (!connection_thread_group_->Startup()) {
        CUBE_LOG_ERROR("startup io thread group failed.");
        return false;
    }
    if (!transport_->Startup()) {
        CUBE_LOG_WARN("transport_ start failed");
        return false;
    }
    std::map<std::string, std::shared_ptr<ConnectionManager>> conn_mgr_tmp;
    {
        std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
        conn_mgr_tmp = conn_mgr_;
    }

    for (auto& cm : conn_mgr_tmp) {
        CUBE_LOG_INFO("--- start conn_mgr %s", HexEncode(cm.first).c_str());
        cm.second->StartUp();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        CUBE_LOG_INFO("--- start conn_mgr %s finish", HexEncode(cm.first).c_str());
    }
    started_.store(true);
    CUBE_LOG_INFO("StartUp finished <<<");

    MetricNetwork();
    DumpNetworks();
    return true;
}

bool ConnectionManagerWrapper::ShutDown() {
    CUBE_LOG_INFO("ShutDown >>>");
    started_.store(false);
    if (dump_networks_timer_) {
        // maybe return befor init finished, so timer_ maybe nullptr
        dump_networks_timer_->Cancel();
    }
    if (metric_network_timer_) {
        // maybe return befor init finished, so timer_ maybe nullptr
        metric_network_timer_->Cancel();
    }
    if (transport_) {
        transport_->Shutdown();  // transport must shutdown before connection_manager
    }
    std::map<std::string, std::shared_ptr<ConnectionManager>> conn_mgr_tmp;
    {
        std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
        conn_mgr_tmp = conn_mgr_;
    }

    for (auto& cm : conn_mgr_tmp) {
        cm.second->ShutDown();
    }
    if (connection_thread_group_) {
        connection_thread_group_->Shutdown();
    }
    CUBE_LOG_INFO("ShutDown finished <<<");
    return true;
}

bool ConnectionManagerWrapper::AddNetwork(const KadKeyPrefix& kadkey_prefix,
                                          const HostNodeInfoPtr& host_node_info,
                                          const std::vector<NodeDetail>& net_seeds,
                                          RoutingOptions routing_options) {
    CUBE_LOG_INFO("will add nework of kadkey prefix %s",
                  HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
    std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
    auto it = conn_mgr_.find(KadKeyPrefixToString(kadkey_prefix));
    if (it != conn_mgr_.end()) {
        CUBE_LOG_WARN("network kadkey_prefix %s exist", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
        return false;
    }
    // create new ConnectionManager object
    std::vector<NodeDetail> seeds;
    if (KadKeyPrefixToString(kadkey_prefix) == global_host_->GetKadKeyPrefix()) {
        seeds = boot_seeds_;
    } else {
        seeds = net_seeds;
    }
    auto connection_manager = std::make_shared<ConnectionManager>(message_handler_,
                                                                  global_host_,
                                                                  host_node_info,
                                                                  transport_,
                                                                  cube_admin_,
                                                                  shared_from_this());
    if (!connection_manager->Initialize(cubenet_options_, seeds, routing_options)) {
        CUBE_LOG_ERROR("connection_manager initialize failed");
        return false;
    }
    conn_mgr_.insert(std::make_pair(KadKeyPrefixToString(kadkey_prefix), connection_manager));
    connection_manager->SetMemoryStat(mem_stat_);
    // if (started_.load()) {
    //     connection_manager->StartUp();
    // }
    CUBE_LOG_DEBUG("--- add network success");
    return true;
}

bool ConnectionManagerWrapper::RemoveNetwork(const KadKeyPrefix& kadkey_prefix) {
    CUBE_LOG_INFO("will remove nework of kadkey prefix %s", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
    ConnectionManagerPtr cm = nullptr;
    {
        std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
        auto it = conn_mgr_.find(KadKeyPrefixToString(kadkey_prefix));
        if (it == conn_mgr_.end()) {
            CUBE_LOG_WARN("network kadkey_prefix %s not exist", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
            return true;
        }
        cm = it->second;
        conn_mgr_.erase(it);
    }
    // shutdown connection manager for this kadkey
    cm->ShutDown();
    return true;
}

bool ConnectionManagerWrapper::OnCheckFullMeshExist() {
    std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
    for (const auto& mg : conn_mgr_) {
        if (mg.second->GetMeshType() == P2pMeshType::kFullMesh) {
            return true;
        }
    }

    return false;
}

bool ConnectionManagerWrapper::AddNodeList(const KadKeyPrefix& kadkey_prefix, const std::vector<NodeDetail>& add_nodes) {
    CUBE_LOG_INFO("will add node list of kadkey prefix %s", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
    ConnectionManagerPtr cm = nullptr;
    {
        std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
        auto it = conn_mgr_.find(KadKeyPrefixToString(kadkey_prefix));
        if (it == conn_mgr_.end()) {
            CUBE_LOG_WARN("network kadkey_prefix %s not exist", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
            return false;
        }
        cm = it->second;
    }

    if (cubenet_options_.connection_options_.ignore_seeds_ == IgnoreSeeds::kIgnoreSeedsFromApp) {
        CUBE_LOG_WARN("network kadkey_prefix %s ignore AddNodelist because connection_options.ignore_seeds:%u",
                      HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str(), cubenet_options_.connection_options_.ignore_seeds_);
        return false;
    }
    return cm->UpdateNodeList(add_nodes, {});
}

bool ConnectionManagerWrapper::RemoveNodeList(const KadKeyPrefix& kadkey_prefix, const std::vector<NodeDetail>& remove_nodes) {
    CUBE_LOG_INFO("will remove node list of kadkey prefix %s", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
    ConnectionManagerPtr cm = nullptr;
    {
        std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
        auto it = conn_mgr_.find(KadKeyPrefixToString(kadkey_prefix));
        if (it == conn_mgr_.end()) {
            CUBE_LOG_WARN("network kadkey_prefix %s not exist", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
            return false;
        }
        cm = it->second;
    }
    return cm->UpdateNodeList({}, remove_nodes);
}

bool ConnectionManagerWrapper::UpdateNodeList(const KadKeyPrefix& kadkey_prefix,
                                              const std::vector<NodeDetail>& add_nodes,
                                              const std::vector<NodeDetail>& remove_nodes) {
    CUBE_LOG_INFO("will update node list of kadkey prefix %s", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
    ConnectionManagerPtr cm = nullptr;
    {
        std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
        auto it = conn_mgr_.find(KadKeyPrefixToString(kadkey_prefix));
        if (it == conn_mgr_.end()) {
            CUBE_LOG_WARN("network kadkey_prefix %s not exist", HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str());
            return false;
        }
        cm = it->second;
    }

    if (cubenet_options_.connection_options_.ignore_seeds_ == IgnoreSeeds::kIgnoreSeedsFromApp) {
        CUBE_LOG_WARN("network kadkey_prefix %s ignore UpdateNodeList because connection_options.ignore_seeds:%u",
                      HexEncode(KadKeyPrefixToString(kadkey_prefix)).c_str(), cubenet_options_.connection_options_.ignore_seeds_);
        return false;
    }

    return cm->UpdateNodeList(add_nodes, remove_nodes);
}

bool ConnectionManagerWrapper::OnVerifyNetworkAccess(const std::string& nid, const std::string& pubkey, uint32_t priority) {
    // found one cm return true is enough
    auto cm_vec = GetAllConnectionManager();
    for (const auto& cm : cm_vec) {
        if (cm->VerifyNetworkAccess(nid, pubkey, priority)) {
            return true;
        }
    }
    CUBE_LOG_WARN("VerifyNetworkAccess not allowed of nid:%s pubkey:%s priority:%u", HexEncode(nid).c_str(), "..."/*HexEncode(pubkey)*/, priority);
    return false;
}

void ConnectionManagerWrapper::RegisterAddNodeCallback(const AddNodeCallback& cb, const std::string& kadkey_prefix) {
    std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
    auto it = conn_mgr_.find(kadkey_prefix);
    if (it == conn_mgr_.end()) {
        CUBE_LOG_WARN("network kadkey_prefix %s not exist", HexEncode(kadkey_prefix).c_str());
        return;
    }
    conn_mgr_[kadkey_prefix]->RegisterAddNodeCallback(cb);
}

void ConnectionManagerWrapper::RegisterRemoveNodeCallback(const RemoveNodeCallback& cb, const std::string& kadkey_prefix) {
    std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
    auto it = conn_mgr_.find(kadkey_prefix);
    if (it == conn_mgr_.end()) {
        CUBE_LOG_WARN("network kadkey_prefix %s not exist", HexEncode(kadkey_prefix).c_str());
        return;
    }
    conn_mgr_[kadkey_prefix]->RegisterRemoveNodeCallback(cb);
}

void ConnectionManagerWrapper::RegisterUpdateSRtt(const UpdateSRttCallback& cb, const std::string& kadkey_prefix) {
    std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
    auto it = conn_mgr_.find(kadkey_prefix);
    if (it == conn_mgr_.end()) {
        CUBE_LOG_WARN("network kadkey_prefix %s not exist", HexEncode(kadkey_prefix).c_str());
        return;
    }
    conn_mgr_[kadkey_prefix]->RegisterUpdateSRtt(cb);
}

uint32_t ConnectionManagerWrapper::GetLowerSpecversionFromNodeInfo(const NodeInfoPtr& node_info,
                                                                   uint32_t priority) {
    auto deliver = transport_->GetDeliver(node_info->GetNid());
    if (!deliver) {
        CUBE_LOG_WARN("GetDeliver failed. dest_node:%s", HexSubstr(node_info->GetNid()).c_str());
        return 0;
    }
    auto session = deliver->GetSession(NetworkPriority(priority), true);
    if (!session) {
        CUBE_LOG_WARN("GetSession failed. dest_node:%s", HexSubstr(node_info->GetNid()).c_str());
        return 0;
    }
    return session->GetLowerSpecversion();
}

bool ConnectionManagerWrapper::DisconnectNode(const NodeInfoPtr& node_info,
                                               const std::set<NetworkPriority>& priority_list) {
    std::lock_guard<std::mutex> lock(conn_mgr_mutex_);
    for (auto& pair : conn_mgr_) {
        if (pair.second) {
            return pair.second->DisconnectNode(node_info, priority_list);
        }
    }
    CUBE_LOG_WARN("DisconnectNode: no connection manager found");
    return false;
}

uint32_t ConnectionManagerWrapper::SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message,
                                                    const NodeInfoPtr& node_info, uint32_t most_specversion,
                                                    const std::shared_ptr<bytes>& bytes_msg_ptr) {
  auto deliver = transport_->GetDeliver(node_info->GetNid());
  if (!deliver) {
    CUBE_LOG_WARN("GetDeliver failed. dest_node:%s", HexSubstr(node_info->GetNid()).c_str());
    return CubeErrorCode::kDeliverNotFound;
  }
  // auto session = deliver->GetSession(NetworkPriority(message->priority), true);
  auto session = deliver->GetSession(NetworkPriority(message->priority), true);
  if (!session) {
    CUBE_LOG_WARN("GetSession failed. dest_node:%s", HexSubstr(node_info->GetNid()).c_str());
    if (message->priority != NetworkPriority::kLEVEL0) {
        return CubeErrorCode::kSessionPriorityNotFound;
    }

    return CubeErrorCode::kSessionNotFound;
  }

  auto new_bytes_msg_ptr = bytes_msg_ptr;
  if (session->GetLowerSpecversion() != most_specversion) {
    size_t pack_size =
        ssz::SSZObjectView<types::TransportMessage>::PackedSize(*message, session->GetLowerSpecversion());
    std::vector<uint8_t> bytes_msg(pack_size);
    ssz::SSZObjectView<types::TransportMessage> view{ssz::Buffer{bytes_msg.data(), bytes_msg.size()}};
    auto error = view.Pack(*message, session->GetLowerSpecversion());
    // using bool MessageLite::SerializeToArray(void* data, int size) const
    if (error != ssz::SSZError::OK) {
      CUBE_LOG_WARN("TransportMessage SerializeToString failed");
      return CubeErrorCode::kSszError;
    }

    new_bytes_msg_ptr = std::make_shared<bytes>(bytes_msg);
  }

  uint32_t status = session->WriteMessage(new_bytes_msg_ptr, message->msg_type, message->msg_id);
  std::string dest_node_str;
  if (message->dest_node.Size() > 0) {
    dest_node_str = message->dest_node.Acquire<std::string>();
  }

  CUBE_LOG_DEBUG(
      "write message status:%u to node:%s msg_type:%u msg_id:%u "
      "hop_num:%u size:%u",
      status, HexSubstr(dest_node_str).c_str(), message->msg_type, message->msg_id, message->hop_num,
      new_bytes_msg_ptr->size());
  if (status == CubeErrorCode::kSuccess) {
    // metrics
    auto label = std::make_pair("msg_type", std::to_string(message->msg_type));
    CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_OUTBOUND_RAW_PKG_SIZE, message->msg.Size(), label);
  }
  return status;
}

uint32_t ConnectionManagerWrapper::SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message,
                                                    const KadKeyPtr& kadkey, uint32_t most_specversion,
                                                    const std::shared_ptr<bytes>& bytes_msg_ptr) {
  auto deliver = transport_->GetDeliver(kadkey->GetNid());
  if (!deliver) {
    CUBE_LOG_WARN("GetDeliver failed. dest_node:%s", HexSubstr(kadkey->GetNid()).c_str());
    return CubeErrorCode::kDeliverNotFound;
  }
  // auto session = deliver->GetSession(NetworkPriority(message->priority), true);
  auto session = deliver->GetSession(NetworkPriority(message->priority), true);
  if (!session) {
    CUBE_LOG_WARN("GetSession failed. dest_node:%s", HexSubstr(kadkey->GetNid()).c_str());

    if (message->priority != NetworkPriority::kLEVEL0) {
        return CubeErrorCode::kSessionPriorityNotFound;
    }
    return CubeErrorCode::kSessionNotFound;
  }

  auto new_bytes_msg_ptr = bytes_msg_ptr;
  if (session->GetLowerSpecversion() != most_specversion) {
    size_t pack_size =
        ssz::SSZObjectView<types::TransportMessage>::PackedSize(*message, session->GetLowerSpecversion());
    std::vector<uint8_t> bytes_msg(pack_size);
    ssz::SSZObjectView<types::TransportMessage> view{ssz::Buffer{bytes_msg.data(), bytes_msg.size()}};
    auto error = view.Pack(*message, session->GetLowerSpecversion());
    // using bool MessageLite::SerializeToArray(void* data, int size) const
    if (error != ssz::SSZError::OK) {
      CUBE_LOG_WARN("TransportMessage SerializeToString failed");
      return CubeErrorCode::kSszError;
    }

    new_bytes_msg_ptr = std::make_shared<bytes>(bytes_msg);
  }

  uint32_t status = session->WriteMessage(new_bytes_msg_ptr, message->msg_type, message->msg_id);
  std::string dest_node_str;
  if (message->dest_node.Size() > 0) {
    dest_node_str = message->dest_node.Acquire<std::string>();
  }

  CUBE_LOG_DEBUG(
      "write message status:%u to node:%s msg_type:%u msg_id:%u "
      "hop_num:%u size:%u",
      status, HexSubstr(dest_node_str).c_str(), message->msg_type, message->msg_id, message->hop_num,
      new_bytes_msg_ptr->size());
  if (status == CubeErrorCode::kSuccess) {
    // metrics
    auto label = std::make_pair("msg_type", std::to_string(message->msg_type));
    CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_OUTBOUND_RAW_PKG_SIZE, message->msg.Size(), label);
  }
  return status;
}

uint32_t ConnectionManagerWrapper::SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message, const NodeInfoPtr& node_info) {
    auto deliver = transport_->GetDeliver(node_info->GetNid());
    if (!deliver) {
        CUBE_LOG_WARN("GetDeliver failed. dest_node:%s", HexSubstr(node_info->GetNid()).c_str());
        return CubeErrorCode::kDeliverNotFound;
    }
    // auto session = deliver->GetSession(NetworkPriority(message->priority), true);
    auto session = deliver->GetSession(NetworkPriority(message->priority), true);
    if (!session) {
        CUBE_LOG_WARN("GetSession failed. dest_node:%s", HexSubstr(node_info->GetNid()).c_str());
        if (message->priority != NetworkPriority::kLEVEL0) {
            return CubeErrorCode::kSessionPriorityNotFound;
        }
        return CubeErrorCode::kSessionNotFound;
    }
    return SendTransportMessage(session, message);
}

uint32_t ConnectionManagerWrapper::SendTransportMessage(const std::shared_ptr<types::TransportMessage>& message, const KadKeyPtr& kadkey) {
    auto deliver = transport_->GetDeliver(kadkey->GetNid());
    if (!deliver) {
        CUBE_LOG_WARN("GetDeliver failed. dest_node:%s", HexSubstr(kadkey->GetNid()).c_str());
        return CubeErrorCode::kDeliverNotFound;
    }
    // using default kTLS
    auto session = deliver->GetSession(NetworkPriority(message->priority), true);
    if (!session) {
        CUBE_LOG_WARN("GetSession failed. dest_node:%s", HexSubstr(kadkey->GetNid()).c_str());
        return CubeErrorCode::kSessionNotFound;
    }
    return SendTransportMessage(session, message);
}

// send message direct to node_info, maybe message.dest_node not equal node_info
uint32_t ConnectionManagerWrapper::SendTransportMessage(
    std::shared_ptr<DeliverSession> session,
    const std::shared_ptr<types::TransportMessage>& message) {
    if (message->msg_id == 0) {
        message->msg_id = TransportMsgIdIns.Id();
    }
    size_t pack_size = ssz::SSZObjectView<types::TransportMessage>::PackedSize(
        *message, session->GetLowerSpecversion());
    std::vector<uint8_t> bytes_msg(pack_size);
    ssz::SSZObjectView<types::TransportMessage> view{
        ssz::Buffer{bytes_msg.data(), bytes_msg.size()}};
    auto error = view.Pack(*message, session->GetLowerSpecversion());
    // using bool MessageLite::SerializeToArray(void* data, int size) const
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_WARN("TransportMessage SerializeToString failed");
        return CubeErrorCode::kSszError;
    }

    auto bytes_msg_ptr = std::make_shared<bytes>(bytes_msg);

    uint32_t status = session->WriteMessage(bytes_msg_ptr, message->msg_type, message->msg_id);
    std::string dest_node_str;
    if (message->dest_node.Size() > 0) {
        dest_node_str = message->dest_node.Acquire<std::string>();
    }

    CUBE_LOG_DEBUG("write message status:%u to node:%s msg_type:%u msg_id:%u hop_num:%u size:%u",
                   status, HexSubstr(dest_node_str).c_str(), message->msg_type, message->msg_id,
                   message->hop_num, bytes_msg_ptr->size());
    if (status == CubeErrorCode::kSuccess) {
        // metrics
        auto label = std::make_pair("msg_type", std::to_string(message->msg_type));
        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_OUTBOUND_RAW_PKG_SIZE, message->msg.Size(), label);
    }
    return status;
}

std::vector<NodeEndPoint> ConnectionManagerWrapper::GetNodeEndPoints() const {
    return transport_->GetNodeEndPoints();
}

TransportPtr ConnectionManagerWrapper::GetTransport() const {
    return transport_;
}

void ConnectionManagerWrapper::AddInnerHandler() {
    std::shared_ptr<ConnectionManagerWrapper> self(shared_from_this());

    message_handler_->RegisterMessageHandler(
        kBootstrapJoinReq,
        [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleBootstrapJoinRequest(session, message);
        }
    );
    message_handler_->RegisterMessageHandler(
        kBootstrapJoinRes,
        [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleBootstrapJoinResponse(session, message);
        }
    );
    message_handler_->RegisterMessageHandler(
        kFindNodeReq,
        [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleFindNodeRequest(session, message);
        }
    );
    message_handler_->RegisterMessageHandler(
        kFindNodeRes,
        [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleFindNodeResponse(session, message);
        }
    );
    message_handler_->RegisterMessageHandler(
        kPingNode, [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandlePingNode(session, message);
        }
    );
    message_handler_->RegisterMessageHandler(
        kPongNode,
        [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandlePongNode(session, message);
        }
    );
    message_handler_->RegisterMessageHandler(
        kNeighborCheckReq, [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleNeighborCheckRequest(session, message);
        }
    );
    message_handler_->RegisterMessageHandler(
        kNeighborCheckRes,
        [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleNeighborCheckResponse(session, message);
        }
    );
    message_handler_->RegisterMessageHandler(
        kDropNode, [self](const std::shared_ptr<DeliverSession>& session,
            const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleDropNode(session, message);
        }
    );
}

void ConnectionManagerWrapper::HandleBootstrapJoinRequest(const std::shared_ptr<DeliverSession>& session,
                                                          const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandleBootstrapJoinRequest(session, message);
    }
}

void ConnectionManagerWrapper::HandleBootstrapJoinResponse(const std::shared_ptr<DeliverSession>& session,
                                                           const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandleBootstrapJoinResponse(session, message);
    }
}

void ConnectionManagerWrapper::HandleFindNodeRequest(const std::shared_ptr<DeliverSession>& session,
                                                     const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandleFindNodeRequest(session, message);
    }
}

void ConnectionManagerWrapper::HandleFindNodeResponse(const std::shared_ptr<DeliverSession>& session,
                                                      const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandleFindNodeResponse(session, message);
    }
}

void ConnectionManagerWrapper::HandlePingNode(const std::shared_ptr<DeliverSession>& session,
                                              const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandlePingNode(session, message);
    }
}

void ConnectionManagerWrapper::HandlePongNode(const std::shared_ptr<DeliverSession>& session,
                                              const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandlePongNode(session, message);
    }
}

void ConnectionManagerWrapper::HandleNeighborCheckRequest(const std::shared_ptr<DeliverSession>& session,
                                                          const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandleNeighborCheckRequest(session, message);
    }
}

void ConnectionManagerWrapper::HandleNeighborCheckResponse(const std::shared_ptr<DeliverSession>& session,
                                                           const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandleNeighborCheckResponse(session, message);
    }
}

void ConnectionManagerWrapper::HandleDropNode(const std::shared_ptr<DeliverSession>& session,
                                              const std::shared_ptr<types::TransportMessage>& message) {
    auto connection_manager = GetConnectionManager(message->kadkey_prefix.Acquire<std::string>());
    if (connection_manager != nullptr) {
        connection_manager->HandleDropNode(session, message);
    }
}

void ConnectionManagerWrapper::MetricNetwork() {
    static uint64_t counter = 0;
    ++counter;
    auto begin = std::chrono::steady_clock::now();
    CUBE_LOG_INFO("zzy01 network metric thread start, metric_network_interval_=%lld counter=%" PRIu64 "",
        static_cast<uint64_t>(metric_network_interval_.count()), counter);
    if (metric_network_interval_ == std::chrono::milliseconds(0)) {
        CUBE_LOG_INFO("network metric is disabled");
        return;
    }

    do {
        network_metric_info obj;
        auto ret = analyze_tcp_connections(obj);
        if (0 != ret) {
            CUBE_LOG_ERROR("analyze tcp connection error ret=%d", ret);
            break;
        }
        CUBE_LOG_INFO("TCP: total connection %d tx_queue %d rx_queue %d retrnsmt %d",
            obj.total_connections_, obj.total_tx_size_, obj.total_rx_size_, obj.total_retrnsmt_);
        auto label = std::make_pair("msg", "");
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_TCP_TX_QUEUE_NUM,   obj.total_tx_size_,     label);
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_TCP_RX_QUEUE_NUM,   obj.total_rx_size_,     label);
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_TCP_RETRANS_NUM,    obj.total_retrnsmt_,    label);
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_TCP_CONNECTION_NUM, obj.total_connections_, label);

        for (const auto& [state, count] : obj.state_counts_) {
            CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_TCP_HEADER + state, count, label);
            CUBE_LOG_INFO("TCP: %s : %d", state, count);
        }
        auto duration = Metrics::GetDurationMS(begin);
        CUBE_LOG_INFO("zzy02 network metric thread end, metric_network_interval_=%lld counter=%" PRIu64 " duration=%lf ms",
            static_cast<uint64_t>(metric_network_interval_.count()), counter, duration);
    } while (0);

    metric_network_timer_->ExpiresAfter(metric_network_interval_);
    metric_network_timer_->AsyncWait(
        std::bind(&ConnectionManagerWrapper::MetricNetwork, this));
}

void ConnectionManagerWrapper::DumpNetworks() {
    {
        std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
        std::string out;
        for (const auto& cm : conn_mgr_) {
            out += HexEncode(cm.first);
            out += ",";
        }
        CUBE_LOG_INFO("w--- network list: %s", out.c_str());
    }

    dump_networks_timer_->ExpiresAfter(std::chrono::milliseconds(std::chrono::milliseconds(23000)));
    dump_networks_timer_->AsyncWait(std::bind(&ConnectionManagerWrapper::DumpNetworks, this));
}

std::shared_ptr<ConnectionManager> ConnectionManagerWrapper::GetConnectionManager(const std::string& kadkey_prefix) {
    std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
    auto it = conn_mgr_.find(kadkey_prefix);
    if (it != conn_mgr_.end()) {
        return it->second;
    } else {
        CUBE_LOG_WARN("not get connection_manager of kadkeyprefix:%s", HexEncode(kadkey_prefix).c_str());
        return nullptr;
    }
}

std::vector<std::shared_ptr<ConnectionManager>> ConnectionManagerWrapper::GetAllConnectionManager() const {
    std::vector<std::shared_ptr<ConnectionManager>> cm_vec;
    std::lock_guard<std::mutex> lk(conn_mgr_mutex_);
    for (const auto& item : conn_mgr_) {
        cm_vec.push_back(item.second);
    }
    return cm_vec;
}

bool ConnectionManagerWrapper::SetMemoryStat(const MemoryStatPtr& mem_stat) {
    if (mem_stat_) {
        CUBE_LOG_WARN("ConnectionManagerWrapper set mem_stat failed, already setted");
        return false;
    }

    mem_stat_ = mem_stat;
    transport_->SetMemoryStat(mem_stat);
    return true;
}

}  // namespace cubenet
