// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/p2p_network/p2p_network.h"

#include "include/cubenet/log/logging.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"

namespace cubenet {

P2pNetwork::P2pNetwork() { p2p_network_impl_ = std::make_shared<P2pNetworkImpl>(); }

P2pNetwork::~P2pNetwork() {}

bool P2pNetwork::RegisterMessageHandler(MessageHandlerFunc handler) {
    CUBE_LOG_INFO("API called: RegisterMessageHandler: %p", (void*)&handler);
    try {
        // throw std::runtime_error("Error000");
        return p2p_network_impl_->RegisterMessageHandler(handler);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("API RegisterMessageHandler failed: exception occured: %s, stacktrace: %s",
                       e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::RegisterMessageHandler", e.what());
        return false;
    }
}

bool P2pNetwork::Initialize(const std::string& config_file, uint64_t network_id, const std::string& verification_info,
                            const std::string& private_key_file, const std::string& private_key_content,
                            const std::string& key_passwd, const std::string& nid, uint16_t tcp_port) {
    CUBE_LOG_INFO("API called: Initialize: %s, nid: %s, tcp_port: %u", config_file.c_str(), HexEncode(nid).c_str(), tcp_port);
    // exception will be handled inside
    return p2p_network_impl_->Initialize(config_file, network_id, verification_info, private_key_file, private_key_content, key_passwd, nid, tcp_port);
}

bool P2pNetwork::InitializeWithContent(const std::string& config_str, uint64_t network_id, const std::string& verification_info,
                                       const std::string& private_key_file, const std::string& private_key_content, const std::string& key_passwd,
                                       const std::string& nid, uint16_t tcp_port) {
    CUBE_LOG_INFO("API called: InitializeWithContent: %s , nid: %s, tcp_port: %u", config_str.c_str(), HexEncode(nid).c_str(), tcp_port);
    // exception will be handled inside
    return p2p_network_impl_->InitializeWithContent(config_str, network_id, verification_info, private_key_file, private_key_content, key_passwd, nid, tcp_port);
}

bool P2pNetwork::Startup() {
    CUBE_LOG_INFO("API called: Startup");
    // exception will be catch inside
    return p2p_network_impl_->Startup();
}

bool P2pNetwork::Shutdown() {
    CUBE_LOG_INFO("API called: Shutdown");
    try {
        return p2p_network_impl_->Shutdown();
    } catch (std::exception& e) {
        std::cerr << "API P2pNetwork::Shutdown() failed, exception: " << e.what() << std::endl;
        CUBE_LOG_ERROR("API P2pNetwork::Shutdown() failed: exception occured: %s, stacktrace: %s",
                       e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::Shutdown", e.what());
        return false;
    }
}

bool P2pNetwork::AddNodeList(const std::vector<NodeDetail>& add_nodes, KadKeyPrefix kad_prefix) {
    CUBE_LOG_INFO("API called: AddNodeList for kad_prefix %s",
                  HexEncode(KadKeyPrefixToString(kad_prefix)).c_str());
    try {
        return p2p_network_impl_->AddNodeList(add_nodes, kad_prefix);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::AddNodeList() failed: exception occured: %s, stacktrace: %s", e.what(),
            "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::AddNodeList", e.what());
        return false;
    }
}

CubenetOptions P2pNetwork::GetCubenetOptions() {
    CubenetOptions cubenet_options = p2p_network_impl_->GetCubenetOptions();
    return cubenet_options;
}

bp::ptree P2pNetwork::GetBpCubenetOptions() {
    bp::ptree cubenet_options = p2p_network_impl_->GetBpCubenetOptions();
    return cubenet_options;
}

bool P2pNetwork::RemoveNodeList(const std::vector<NodeDetail>& remove_nodes,
                                KadKeyPrefix kad_prefix) {
    CUBE_LOG_INFO("API called: RemoveNodeList for kad_prefix %s",
                  HexEncode(KadKeyPrefixToString(kad_prefix)).c_str());
    try {
        return p2p_network_impl_->RemoveNodeList(remove_nodes, kad_prefix);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::RemoveNodeList() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::RemoveNodeList", e.what());
        return false;
    }
}

// truncated
bool P2pNetwork::UpdateNodeList(const std::vector<NodeDetail>& add_nodes,
                                const std::vector<NodeDetail>& remove_nodes,
                                KadKeyPrefix kad_prefix) {
    CUBE_LOG_INFO("API called: UpdateNodeList for kad_prefix %s",
                  HexEncode(KadKeyPrefixToString(kad_prefix)).c_str());
    try {
        return p2p_network_impl_->UpdateNodeList(add_nodes, remove_nodes, kad_prefix);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::UpdateNodeList() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::UpdateNodeList", e.what());
        return false;
    }
}

bool P2pNetwork::AddNetwork(KadKeyPrefix kad_key, const std::vector<NodeDetail>& seeds) {
    CUBE_LOG_INFO("API called: AddNetwork for kad_prefix %s",
                  HexEncode(KadKeyPrefixToString(kad_key)).c_str());
    try {
        return p2p_network_impl_->AddNetwork(kad_key, seeds);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("API P2pNetwork::AddNetwork() failed: exception occured: %s, stacktrace: %s",
                       e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::AddNetwork", e.what());
        return false;
    }
}

bool P2pNetwork::AddNetwork(KadKeyPrefix kad_prefix, const std::vector<NodeDetail>& seeds,
                            const SubNetworkRoutingOptions& subnet_routing_options) {
    CUBE_LOG_INFO("API called: AddNetwork with routing options for kad_prefix %s",
                  HexEncode(KadKeyPrefixToString(kad_prefix)).c_str());
    try {
        return p2p_network_impl_->AddNetwork(kad_prefix, seeds, subnet_routing_options);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::AddNetwork() with routing failed: exception occured: %s, stacktrace: "
            "%s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::AddNetwork with routing", e.what());
        return false;
    }
}

bool P2pNetwork::RemoveNetwork(KadKeyPrefix kad_key) {
    CUBE_LOG_INFO("API called: RemoveNetwork for kad_prefix %s",
                  HexEncode(KadKeyPrefixToString(kad_key)).c_str());
    try {
        return p2p_network_impl_->RemoveNetwork(kad_key);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::RemoveNetwork() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::RemoveNetwork", e.what());
        return false;
    }
}

uint32_t P2pNetwork::BroadcastMessage(const KadKeyPrefix& dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t priority, const std::vector<bytes>& address_list, P2pContext ctx, const ReturnCodesMapPtr& return_codes_map) {
    // CUBE_LOG_DEBUG("API called: BroadcastMessage for kad_prefix %s",
    // HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
    try {
        return p2p_network_impl_->BroadcastMessage(dest_prefix, msg, priority, address_list, kCubeNetMsg, ctx, return_codes_map);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::BroadcastMessage() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::BroadcastMessage", e.what());
        return CubeErrorCode::kThrowException;
    }
}

uint32_t P2pNetwork::MulticastMessage(const KadKeyPrefix& dest_prefix, std::shared_ptr<bytes> msg,
                                  uint32_t priority, const std::vector<bytes>& address_list, P2pContext ctx, const ReturnCodesMapPtr& return_codes_map) {
    // CUBE_LOG_DEBUG("API called: BroadcastMessage for kad_prefix %s",
    // HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
    try {
        return p2p_network_impl_->MulticastMessage(dest_prefix, msg, priority, address_list, kCubeNetMsg, ctx, return_codes_map);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::MulticastMessage() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::MulticastMessage", e.what());
        return CubeErrorCode::kThrowException;
    }
}

uint32_t P2pNetwork::SendMessage(const KadKeyPrefix& dest_prefix, const bytes& address,
                             std::shared_ptr<bytes> msg, uint32_t priority, P2pContext ctx) {
    // CUBE_LOG_DEBUG("API called: SendcastMessage for kad_prefix %s",
    // HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
    try {
        return p2p_network_impl_->SendMessage(dest_prefix, address, msg, priority, kCubeNetMsg,  ctx);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::SendMessage() failed: exception occured: %s, stacktrace: %s", e.what(),
            "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::SendMessage", e.what());
        return CubeErrorCode::kThrowException;
    }
}

uint32_t P2pNetwork::SendDirectMessage(const KadKeyPrefix& dest_prefix, const bytes& address,
                                   std::shared_ptr<bytes> msg, uint32_t priority, P2pContext ctx) {
    // CUBE_LOG_DEBUG("API called: SendDirectMessage for kad_prefix %s",
    // HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
    try {
        return p2p_network_impl_->SendDirectMessage(dest_prefix, address, msg, priority, kCubeNetMsg,  ctx);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::SendDirectMessage() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::SendDirectMessage", e.what());
        return CubeErrorCode::kThrowException;
    }
}

bool P2pNetwork::QueryNetworkInfo(CubeInfo& cube_info) {
    CUBE_LOG_INFO("API called: QueryNetworkInfo cube_info=%p", (void*)&cube_info);
    try {
        return p2p_network_impl_->QueryNetworkInfo(cube_info);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::QueryNetworkInfo() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::QueryNetworkInfo", e.what());
        return false;
    }
}

bool P2pNetwork::QueryNeighborsInfo(CubeInfo& cube_info) {
    CUBE_LOG_INFO("API called: QueryNeighborsInfo cube_info=%p", (void*)&cube_info);
    try {
        return p2p_network_impl_->QueryNeighborsInfo(cube_info);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::QueryNeighborsInfo() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::QueryNeighborsInfo", e.what());
        return false;
    }
}

#ifdef CUBE_ENABLE_UT_MODE
std::map<std::string, std::vector<std::shared_ptr<DeliverSession>>> P2pNetwork::QueryNeighborsSessionInfo() {
    CUBE_LOG_INFO("API called: QueryNeighborsSessionInfo");
    try {
        return p2p_network_impl_->QueryNeighborsSessionInfo();
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::QueryNeighborsSessionInfo() failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::QueryNeighborsInfo", e.what());
        return {};
    }
}
#endif

bool P2pNetwork::CheckNodeExistAndReachable(const std::string& nid) const {
    // CUBE_LOG_INFO("API called: CheckNodeExistAndReachable inid=%s", nid.c_str());
    try {
        return p2p_network_impl_->CheckNodeExistAndReachable(nid);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "API P2pNetwork::CheckNodeExistAndReachable() failed: exception occured: %s, "
            "stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetwork::CheckNodeExistAndReachable",
                        e.what());
        return false;
    }
}

}  // namespace cubenet
