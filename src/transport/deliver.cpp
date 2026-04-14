// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/transport/deliver.h"

#include "generated/version.h"
#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/noise/common/crypto/crypto_provider/crypto_provider_impl.hpp"
#include "include/cubenet/noise/common/crypto/ecdsa_provider/ecdsa_provider_impl.hpp"
#include "include/cubenet/noise/common/crypto/ed25519_provider/ed25519_provider_impl.hpp"
#include "include/cubenet/noise/common/crypto/hmac_provider/hmac_provider_impl.hpp"
#include "include/cubenet/noise/common/crypto/key_validator/key_validator_impl.hpp"
#include "include/cubenet/noise/common/crypto/random_generator/boost_generator.hpp"
#include "include/cubenet/noise/common/crypto/rsa_provider/rsa_provider_impl.hpp"
#include "include/cubenet/noise/common/crypto/secp256k1_provider/secp256k1_provider_impl.hpp"
#include "include/cubenet/noise/handshake.h"
#include "include/cubenet/noise/handshake_message_marshaller_impl.h"
#include "include/cubenet/transport/connection_manager.h"
#include "include/cubenet/transport/node_session.h"
#include "include/cubenet/transport/transport_impl.h"
#include "pamir/cetina/cetina.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

std::shared_ptr<Deliver> Deliver::CreateInstance(std::shared_ptr<Transport> transport) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport);
    if (!transport_impl) {
        // just do something check
        CUBE_LOG_WARN("deliver CreateInstance failed, invalid transport");
        return nullptr;
    }
    auto d = std::shared_ptr<Deliver>(new Deliver(transport));
    d->SetMemoryStat(transport_impl->GetMemoryStat());
    return d;
}

Deliver::Deliver(std::shared_ptr<Transport> transport) : transport_{transport} {
    deliver_create_counter_.fetch_add(1);
    CUBE_LOG_INFO("msg3003 construct deliver_create_counter_=%llu deliver_delete_counter_=%llu diff=%llu",
        deliver_create_counter_.load(), deliver_delete_counter_.load(),
        deliver_create_counter_.load() - deliver_delete_counter_.load());

    { // metrics
        CETINA_COUNTER_INC(K_CUBENET_DELIVER_CREATE_NUM);
        CETINA_GAUGE_SET(K_CUBENET_DELIVER_EXIST_NUM, deliver_create_counter_.load() - deliver_delete_counter_.load());
    }
    CUBE_LOG_INFO("Deliver deliver:%p created", fmt::ptr(this));
}

Deliver::~Deliver() {
    // Destroy();

    deliver_delete_counter_.fetch_add(1);
    CUBE_LOG_INFO("msg3004 distruct deliver_create_counter_=%llu deliver_delete_counter_=%llu diff=%llu",
        deliver_create_counter_.load(), deliver_delete_counter_.load(),
        deliver_create_counter_.load() - deliver_delete_counter_.load());

    { // metrics
        CETINA_COUNTER_INC(K_CUBENET_DELIVER_DELETE_NUM);
        CETINA_GAUGE_SET(K_CUBENET_DELIVER_EXIST_NUM, deliver_create_counter_.load() - deliver_delete_counter_.load());
    }
    CUBE_LOG_INFO("~Deliver deliver:%p deleted", fmt::ptr(this));
}

bool Deliver::AddSession(std::shared_ptr<DeliverSession> session) {
    auto self = shared_from_base<Deliver>();
    session->SetDeliver(self);
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    auto nid = node_session->GetNodeId();
    auto type = session->GetNetworkType();
    auto priority = session->GetPriority();
    std::string role = (session->GetChannel()->type() == Channel::Type::CLIENT) ? "client" : "server";

    {
        std::unique_lock<std::mutex> lock(session_list_mutex_);
        uint32_t count = 0;
        uint32_t scount = 0;
        if (role == "client") {
            for (auto& s : client_session_list_) {
                if ((s->GetNetworkType() == type) && (s->GetPriority() == priority)) {
                    ++count;
                }
            }
        } else {
            for (auto& s : server_session_list_) {
                if ((s->GetNetworkType() == type) && (s->GetPriority() == priority)) {
                    ++count;
                    ++scount;
                }
            }
        }

        auto connection_max_factor = transport_impl->connection_options_.max_connection_factor_;
        auto max_size = connection_max_factor *
            (transport_impl->connection_options_.max_client_connection_size_ + transport_impl->connection_options_.max_server_connection_size_);

        if ((scount >= transport_impl->connection_options_.max_server_connection_size_) || (count > max_size)) {
            CUBE_LOG_INFO_TABLE(
                HexSubstr(transport_impl->global_host_->GetNid()),
                "deliver:%p deliver AddSession failed because beyond max_size, nid:%s, direction:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                "protocol:%u priority:%u session_list_size:%zu client_session_list_size:%zu server_session_list_size:%zu",
                fmt::ptr(this), HexEncode(nid).c_str(), role.c_str(),
                session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                session->GetChannel()->GetLocalAddr().port(),
                session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                session->GetChannel()->GetRemoteAddr().port(),
                session->GetNetworkType(), session->GetPriority(),
                session_list_.size(), client_session_list_.size(), server_session_list_.size());
            return false;
        }

        session_list_.push_back(session);
        if (role == "client") {
            client_session_list_.push_back(session);
        } else {
            server_session_list_.push_back(session);
        }

        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "deliver:%p deliver AddSession ok, nid:%s, direction:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
            "protocol:%u priority:%u session_list_size:%zu client_session_list_size:%zu server_session_list_size:%zu",
            fmt::ptr(this), HexEncode(nid).c_str(), role.c_str(),
            session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            session->GetChannel()->GetLocalAddr().port(),
            session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            session->GetChannel()->GetRemoteAddr().port(),
            session->GetNetworkType(), session->GetPriority(),
            session_list_.size(), client_session_list_.size(), server_session_list_.size());
    } // end lock

    return true;
}

void Deliver::RemoveSession(std::shared_ptr<DeliverSession> session, bool destroy) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    auto nid = node_session->GetNodeId();
    {
        std::unique_lock<std::mutex> lock(session_list_mutex_);
        for (auto it = session_list_.begin(); it != session_list_.end();) {
            if ((*it)->GetSessionId() == session->GetSessionId()) {
                it = session_list_.erase(it);

                CUBE_LOG_INFO_TABLE(
                    HexSubstr(transport_impl->global_host_->GetNid()),
                    "deliver:%p deliver RemoveSession ok, nid:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                    "protocol:%u priority:%u session_list_size:%zu",
                    fmt::ptr(this), HexEncode(nid).c_str(), session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                    session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                    session->GetChannel()->GetLocalAddr().port(),
                    session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                    session->GetChannel()->GetRemoteAddr().port(),
                    session->GetNetworkType(), session->GetPriority(), session_list_.size());
                break;
            } else {
                ++it;
            }
        } // end for (auto it

        for (auto it = client_session_list_.begin(); it != client_session_list_.end();) {
            if ((*it)->GetSessionId() == session->GetSessionId()) {
                it = client_session_list_.erase(it);

                CUBE_LOG_INFO_TABLE(
                    HexSubstr(transport_impl->global_host_->GetNid()),
                    "deliver:%p deliver RemoveSession ok, nid:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                    "protocol:%u priority:%u client_session_list_size:%zu",
                    fmt::ptr(this), HexEncode(nid).c_str(), session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                    session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                    session->GetChannel()->GetLocalAddr().port(),
                    session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                    session->GetChannel()->GetRemoteAddr().port(),
                    session->GetNetworkType(), session->GetPriority(), client_session_list_.size());
                break;
            } else {
                ++it;
            }
        } // end for (auto it

        for (auto it = server_session_list_.begin(); it != server_session_list_.end();) {
            if ((*it)->GetSessionId() == session->GetSessionId()) {
                it = server_session_list_.erase(it);

                CUBE_LOG_INFO_TABLE(
                    HexSubstr(transport_impl->global_host_->GetNid()),
                    "deliver:%p deliver RemoveSession ok, nid:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                    "protocol:%u priority:%u server_session_list_size:%zu",
                    fmt::ptr(this), HexEncode(nid).c_str(), session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                    session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                    session->GetChannel()->GetLocalAddr().port(),
                    session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                    session->GetChannel()->GetRemoteAddr().port(),
                    session->GetNetworkType(), session->GetPriority(), server_session_list_.size());
                break;
            } else {
                ++it;
            }
        } // end for (auto it



    } // end lock

    if (destroy) {
        session->Destroy();
    }
}

void Deliver::RemoveSession(const std::set<NetworkPriority>& priority_list, bool destroy) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    std::vector<std::shared_ptr<DeliverSession>> tmp_s;
    {
        std::unique_lock<std::mutex> lock(session_list_mutex_);
        for (auto it = session_list_.begin(); it != session_list_.end();) {
            auto priority = (*it)->GetPriority();
            if (std::find(priority_list.begin(), priority_list.end(), priority) !=
                priority_list.end()) {
                auto session = *it;
                auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
                auto nid = node_session->GetNodeId();
                tmp_s.push_back(session);
                it = session_list_.erase(it);

                CUBE_LOG_INFO_TABLE(
                    HexSubstr(transport_impl->global_host_->GetNid()),
                    "deliver:%p deliver RemoveSession ok, nid:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                    "protocol:%u priority:%u session_list_size:%zu",
                    fmt::ptr(this), HexEncode(nid).c_str(),
                    session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                    session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                    session->GetChannel()->GetLocalAddr().port(),
                    session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                    session->GetChannel()->GetRemoteAddr().port(),
                    session->GetNetworkType(), session->GetPriority(), session_list_.size());
            } else {
                ++it;
            }
        } // end for (auto it = session_list_.begin(); it != session_list_.end();)

        for (auto it = client_session_list_.begin(); it != client_session_list_.end();) {
            auto priority = (*it)->GetPriority();
            if (std::find(priority_list.begin(), priority_list.end(), priority) !=
                priority_list.end()) {
                auto session = *it;
                auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
                auto nid = node_session->GetNodeId();
                it = client_session_list_.erase(it);

                CUBE_LOG_INFO_TABLE(
                    HexSubstr(transport_impl->global_host_->GetNid()),
                    "deliver:%p deliver RemoveSession ok, nid:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                    "protocol:%u priority:%u client_session_list_size:%zu",
                    fmt::ptr(this), HexEncode(nid).c_str(),
                    session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                    session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                    session->GetChannel()->GetLocalAddr().port(),
                    session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                    session->GetChannel()->GetRemoteAddr().port(),
                    session->GetNetworkType(), session->GetPriority(), client_session_list_.size());
            } else {
                ++it;
            }
        } // end for (auto it = client_session_list_.begin(); it != client_session_list_.end();)

        for (auto it = server_session_list_.begin(); it != server_session_list_.end();) {
            auto priority = (*it)->GetPriority();
            if (std::find(priority_list.begin(), priority_list.end(), priority) !=
                priority_list.end()) {
                auto session = *it;
                auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
                auto nid = node_session->GetNodeId();
                it = server_session_list_.erase(it);

                CUBE_LOG_INFO_TABLE(
                    HexSubstr(transport_impl->global_host_->GetNid()),
                    "deliver:%p deliver RemoveSession ok, nid:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                    "protocol:%u priority:%u server_session_list_size:%zu",
                    fmt::ptr(this), HexEncode(nid).c_str(),
                    session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                    session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                    session->GetChannel()->GetLocalAddr().port(),
                    session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                    session->GetChannel()->GetRemoteAddr().port(),
                    session->GetNetworkType(), session->GetPriority(), server_session_list_.size());
            } else {
                ++it;
            }
        } // end for (auto it = server_session_list_.begin(); it != server_session_list_.end();)

    } // end lock

    if (destroy) {
        for (const auto& s : tmp_s) {
            s->Destroy();
        }
    }
}

std::set<NetworkPriority> Deliver::CheckFullSession(const std::set<NetworkPriority>& priority_list) {
    std::set<NetworkPriority> priority_list_not_exist;
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    if (nullptr == transport_impl) {
        CUBE_LOG_ERROR("get transport_impl ptr failed");
        return priority_list;
    }

    for (const auto& priority : priority_list) {
        if (!GetSession(priority)) {
            priority_list_not_exist.insert(priority);
        }
    }

    for (const auto& priority : priority_list_not_exist) {
        CUBE_LOG_WARN("deliver:%p deliver CheckFullSession priority:%u not exist, priority_list_not_exist size:%zu",
                      fmt::ptr(this), priority, priority_list_not_exist.size());
    }

    return priority_list_not_exist;
}

std::shared_ptr<DeliverSession> Deliver::GetSession(const NodeInfoPtr& node) {
    for (const auto& np : node->GetEndpoints()) {
        // find the first protocol session
        auto session = GetSession(NetworkType(np.protocol_));
        if (session) {
            return session;
        }
    }

    return nullptr;
}

std::shared_ptr<DeliverSession> Deliver::GetSession(NetworkType type) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    {
        std::unique_lock<std::mutex> lock(session_list_mutex_);
        std::vector<uint32_t> client_index_vec;
        for (uint32_t i = 0; i < client_session_list_.size(); ++i) {
            auto& s = client_session_list_[i];
            if (s->GetNetworkType() == type) {
                client_index_vec.push_back(i);
            }
        }
        if (client_index_vec.size() > 0) {
            auto index = client_session_index_.load(std::memory_order_relaxed) % client_index_vec.size();
            auto real_index = client_index_vec[index];
            ++client_session_index_;
            return client_session_list_[real_index];
        }

        std::vector<uint32_t> index_vec;
        for (uint32_t i = 0; i < session_list_.size(); ++i) {
            auto& s = session_list_[i];
            if (s->GetNetworkType() == type) {
                index_vec.push_back(i);
            }
        }
        if (index_vec.size() > 0) {
            auto index = session_index_.load(std::memory_order_relaxed) % index_vec.size();
            auto real_index = index_vec[index];
            ++session_index_;
            return session_list_[real_index];
        }

        CUBE_LOG_WARN_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                            "GetSession failed, protocol:%u client_session_list_size:%zu session_list_size:%zu",
            type, client_session_list_.size(), session_list_.size());
    }
    PrintAllSession();
    return nullptr;
}

std::shared_ptr<DeliverSession> Deliver::GetSession(NetworkPriority priority, bool fail_over) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    auto self = shared_from_base<Deliver>();
    auto get_session_callback = [self, this, transport_impl](NetworkPriority priority) -> std::shared_ptr<DeliverSession> {
        {
            std::unique_lock<std::mutex> lock(session_list_mutex_);
            std::vector<uint32_t> client_index_vec;
            for (uint32_t i = 0; i < client_session_list_.size(); ++i) {
                auto& s = client_session_list_[i];
                if (s->GetPriority() == priority) {
                    client_index_vec.push_back(i);
                }
            }
            if (client_index_vec.size() > 0) {
                auto index = client_session_index_.load(std::memory_order_relaxed) % client_index_vec.size();
                auto real_index = client_index_vec[index];
                ++client_session_index_;
                return client_session_list_[real_index];
            }

            std::vector<uint32_t> index_vec;
            for (uint32_t i = 0; i < session_list_.size(); ++i) {
                auto& s = session_list_[i];
                if (s->GetPriority() == priority) {
                    index_vec.push_back(i);
                }
            }
            if (index_vec.size() > 0) {
                auto index = session_index_.load(std::memory_order_relaxed) % index_vec.size();
                auto real_index = index_vec[index];
                ++session_index_;
                return session_list_[real_index];
            }

            CUBE_LOG_WARN_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                                "GetSession failed, priority:%u client_session_list_size:%zu session_list_size:%zu",
                priority, client_session_list_.size(), session_list_.size());
        }
        // attention: with lock inside
        PrintAllSession();
        return nullptr;
    };


    if (priority == NetworkPriority::kLEVEL0) {
        // ignore fail_over
        return get_session_callback(priority);
    }

    auto session = get_session_callback(priority);
    if (session) {
        return session;
    }

    if (fail_over) {
        int32_t next_priority = static_cast<int32_t>(priority) - 1;
        while (next_priority >= 0) {
            session = get_session_callback(NetworkPriority(next_priority));
            if (session) {
                return session;
            }
            --next_priority;
        }
    }

    CUBE_LOG_WARN_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                        "GetSession failed, priority:%u fail_over:%u",
                        priority, fail_over);
    return nullptr;
}

std::shared_ptr<DeliverSession> Deliver::GetSession(NetworkType type, NetworkPriority priority) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    {
        std::unique_lock<std::mutex> lock(session_list_mutex_);

        std::vector<uint32_t> client_index_vec;
        for (uint32_t i = 0; i < client_session_list_.size(); ++i) {
            auto& s = client_session_list_[i];
            if ((s->GetNetworkType() == type) && (s->GetPriority() == priority)) {
                client_index_vec.push_back(i);
            }
        }
        if (client_index_vec.size() > 0) {
            auto index = client_session_index_.load(std::memory_order_relaxed) % client_index_vec.size();
            auto real_index = client_index_vec[index];
            ++client_session_index_;
            return client_session_list_[real_index];
        }

        std::vector<uint32_t> index_vec;
        for (uint32_t i = 0; i < session_list_.size(); ++i) {
            auto& s = session_list_[i];
            if ((s->GetNetworkType() == type) && (s->GetPriority() == priority)) {
                index_vec.push_back(i);
            }
        }
        if (index_vec.size() > 0) {
            auto index = session_index_.load(std::memory_order_relaxed) % index_vec.size();
            auto real_index = index_vec[index];
            ++session_index_;
            return session_list_[real_index];
        }


        CUBE_LOG_WARN_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                            "GetSession failed, protocol:%u priority:%u", type, priority);
    }
    PrintAllSession();
    return nullptr;
}


std::shared_ptr<DeliverSession> Deliver::GetSession() {
    // default return kLEVEL0 session
    return GetSession(NetworkPriority::kLEVEL0);
}

uint32_t Deliver::GetSessionSize() const {
    std::unique_lock<std::mutex> lock(session_list_mutex_);
    return session_list_.size();
}

uint32_t Deliver::GetSessionSize(NetworkPriority priority) const {
    uint32_t count = 0;
    std::unique_lock<std::mutex> lock(session_list_mutex_);
    for (auto& s : session_list_) {
        if (s->GetPriority() == priority) {
            ++count;
        }
    }
    return count;
}

uint32_t Deliver::GetSessionSize(NetworkType type, NetworkPriority priority, const std::string& role) const {
    uint32_t count = 0;
    std::unique_lock<std::mutex> lock(session_list_mutex_);
    if (role == "client") {
        for (auto& s : client_session_list_) {
            if ((s->GetNetworkType() == type) && (s->GetPriority() == priority)) {
                ++count;
            }
        }
        return count;
    }
    if (role == "server") {
        for (auto& s : server_session_list_) {
            if ((s->GetNetworkType() == type) && (s->GetPriority() == priority)) {
                ++count;
            }
        }
        return count;
    }
    for (auto& s : session_list_) {
        if ((s->GetNetworkType() == type) && (s->GetPriority() == priority)) {
            ++count;
        }
    }
    return count;
}

std::vector<std::shared_ptr<DeliverSession>> Deliver::GetAllSession() const {
    std::unique_lock<std::mutex> lock(session_list_mutex_);
    return session_list_;
}

void Deliver::PrintAllSession() const {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    std::unique_lock<std::mutex> lock(session_list_mutex_);
    for (const auto& session : session_list_) {
        CUBE_LOG_WARN_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "print all sessions in session_list, protocol:%u priority:%u nid:%s",
            session->GetNetworkType(),
            session->GetPriority(),
            HexSubstr(session->GetNodeId()).c_str());
    }

    for (const auto& session : client_session_list_) {
        CUBE_LOG_WARN_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "print all sessions in client_session_list, protocol:%u priority:%u nid:%s",
            session->GetNetworkType(),
            session->GetPriority(),
            HexSubstr(session->GetNodeId()).c_str());
    }

    for (const auto& session : server_session_list_) {
        CUBE_LOG_WARN_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "print all sessions in server_session_list, protocol:%u priority:%u nid:%s",
            session->GetNetworkType(),
            session->GetPriority(),
            HexSubstr(session->GetNodeId()).c_str());
    }
}

void Deliver::Connect(const NodeInfoPtr& remote_node) {
    std::set<NetworkPriority> priority_list = {NetworkPriority::kLEVEL0};
    Connect(remote_node, priority_list);
}

void Deliver::Connect(const NodeInfoPtr& remote_node,
                      const std::set<NetworkPriority>& priority_list) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    if (nullptr == transport_impl) {
        CUBE_LOG_ERROR("get transport_impl ptr failed");
        return;
    }

    auto host_nid = transport_impl->global_host_->GetNid();
    if (host_nid == remote_node->GetNid()) {
        return;
    }
    if (remote_node->GetEndpoints().empty()) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                             "deliver connect failed of xid:%s, empty endpoints",
                             HexSubstr(remote_node->Xid()).c_str());
        return;
    }

    for (const auto& np : remote_node->GetEndpoints()) {
        // auto& np = remote_node->GetEndpoints()[0];
        NodeEndPoint np_tmp = np;
        auto server = transport_impl->GetServer(NetworkType(np_tmp.protocol_));
        if (!server) {
            CUBE_LOG_ERROR_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                                 "deliver:%p connect failed of protocol:%u xid:%s, not found server",
                                 fmt::ptr(this), np_tmp.protocol_, HexSubstr(remote_node->Xid()).c_str());
            // return;
            continue;
        }

        if (isIPv6(np_tmp.ip_)) {
            np_tmp.address_type_ = AddressType::kIPV6;
        } else if (isIPv4(np_tmp.ip_)) {
            np_tmp.address_type_ = AddressType::kIPV4;
        } else {
            np_tmp.address_type_ = AddressType::kDOMAIN;
        }

        if (np_tmp.address_type_ == kIPV6) {
            CUBE_LOG_INFO_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                                "deliver:%p ignore connect ipv6 node:%s ip:%s port:%d",
                                fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(), np_tmp.ip_.c_str(), np_tmp.port_);
            // return;
            continue;
        } else if (np_tmp.address_type_ == kDOMAIN) {
            auto domain_ip = resolveDomainIPv4(np_tmp.ip_);
            if ( std::string("") == domain_ip ) {
                CUBE_LOG_ERROR_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                                     "resolve domain fail, domain: %s, ip:%s, port:%d",
                                     np_tmp.ip_.c_str(), domain_ip.c_str(), np_tmp.port_);
                // return;
                continue;
            }
            CUBE_LOG_INFO_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                                "resolve domain success, domain: %s, ip:%s, port:%d",
                                np_tmp.ip_.c_str(), domain_ip.c_str(), np_tmp.port_);
            np_tmp.ip_ = domain_ip;
            np_tmp.address_type_ = kIPV4;
        }


        std::string role("client");
        for (const auto& priority : priority_list) {
            bool conn_flag = true;
            do {
                if (priority > NetworkPriority::kLEVEL3) {
                  CUBE_LOG_ERROR_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                                       "deliver:%p connect error, invalid priority of domain "
                                       "node:%s ip:%s port:%d, "
                                       "protocol:%d, priority:%d, just return",
                                       fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(),
                                       np_tmp.ip_.c_str(), np_tmp.port_, np_tmp.protocol_,
                                       priority);
                  conn_flag = false;
                  break;
                }

                if (transport_impl->QueryPendingChannel(
                        role, remote_node->GetNid(), NetworkType(np_tmp.protocol_), NetworkPriority(priority), np.ip_, np.port_)) {
                    // last connect operation not timeout
                    CUBE_LOG_INFO_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                                        "deliver:%p connect found pending channel of domain node:%s ip:%s port:%d, "
                                        "protocol:%d priority:%d",
                                        fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(), np_tmp.ip_.c_str(), np_tmp.port_, np_tmp.protocol_,
                                        priority);
                    conn_flag = false;
                    break;
                }

                auto check_deliver = transport_impl->GetDeliver(remote_node->GetNid());
                if (!check_deliver) {
                    // no deliver found, just connect
                    conn_flag = true;
                    break;
                }

                auto check_session = check_deliver->GetSession(NetworkType(np_tmp.protocol_), priority);
                if (check_session) {
                    auto node_session = std::dynamic_pointer_cast<NodeSession>(check_session);
                    if (node_session->old_app_version_exist_) {
                        // found old app version and already exist at least one session
                        CUBE_LOG_INFO_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                                            "deliver:%p connect old_app_version_exist true, found session of domain node:%s ip:%s port:%d, "
                                            "protocol:%d, priority:%d, just return",
                                            fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(), np_tmp.ip_.c_str(), np_tmp.port_,
                                            np_tmp.protocol_, priority);
                        conn_flag = false;
                        break;
                    } else {
                        // two sides are all new app version
                        auto check_session_size = check_deliver->GetSessionSize(NetworkType(np_tmp.protocol_), priority, "client");
                        if (check_session_size >= transport_impl->connection_options_.max_client_connection_size_) {
                          CUBE_LOG_INFO_TABLE(
                              HexSubstr(transport_impl->global_host_->GetNid()),
                              "deliver:%p connect old_app_version_exist false, found session of domain node:%s "
                              "ip:%s port:%d, protocol:%d, priority:%d, check_session_size:%u >= max_client_connection_size:%u, just return",
                              fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(),
                              np_tmp.ip_.c_str(), np_tmp.port_, np_tmp.protocol_, priority,
                              check_session_size,
                              transport_impl->connection_options_.max_client_connection_size_);
                          conn_flag = false;
                          break;
                        }
                    }
                } // end if (check_session)

            } while (0); // end do while

            if (!conn_flag) {
                // do not connect
                continue;
            }

            // check_deliver not exist or protocol-priority-session not exist, try to connect

            boost::asio::ip::tcp::endpoint dest_ep(boost::asio::ip::address::from_string(np_tmp.ip_),
                                                   np_tmp.port_);
            // async connect
            CUBE_LOG_INFO_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                          "deliver:%p client try to connect node:%s ip:%s port:%d protocol:%u priority:%d",
                          fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(), dest_ep.address().to_string().c_str(),
                          dest_ep.port(), np_tmp.protocol_, priority);
            std::shared_ptr<Channel> channel = server->CreateChannel(
                dest_ep, transport_impl->handler_thread_group_->GetIoContext());
            transport_impl->AddPendingChannel(role, remote_node->GetNid(), channel,
                                              NetworkType(np_tmp.protocol_), priority, np.ip_, np.port_);

            auto self = shared_from_base<Deliver>();
            {
                std::map<std::string, std::string> label_map;
                // label_map["target"] = np_tmp.ip_ + std::to_string(np_tmp.port_);
                label_map["target"] = HexEncode(remote_node->GetNid());
                label_map["priority"] = std::to_string(priority);
                CETINA_COUNTER_INC_WITH_LABELS(K_CUBENET_ALL_CONNECTION_NUM, label_map);
            }
            uint32_t max_find_node_ip_cnt = transport_impl->GetConnectionOptions().max_find_node_ip_cnt_;
            // std::this_thread::sleep_for(std::chrono::milliseconds(300));
            channel->Connect([this, self, channel, remote_node, np, np_tmp, transport_impl, priority, role, max_find_node_ip_cnt](
                                 const boost::system::error_code& error,
                                 const std::shared_ptr<Channel>& chan) {
                if (error) {
                    transport_impl->RemovePendingChannel(role, remote_node->GetNid(),
                                                         NetworkType(np_tmp.protocol_), priority, np.ip_, np.port_);
                    std::map<std::string, std::string> label_map;
                    // label_map["target"] = np_tmp.ip_ + std::to_string(np_tmp.port_);
                    label_map["target"] = HexEncode(remote_node->GetNid());
                    label_map["priority"] = std::to_string(priority);
                    CETINA_COUNTER_INC_WITH_LABELS(K_CUBENET_FAIL_CONNECTION_NUM, label_map);

                    std::vector<NodeEndPoint> total_np = remote_node->GetEndpoints();
                    auto reorder_to_end_np_callback = [](const std::vector<NodeEndPoint>& total_np, const std::string& ip, uint16_t port, uint32_t max_find_node_ip_cnt) -> std::vector<NodeEndPoint> {
                        std::vector<NodeEndPoint> total_np_tmp = total_np;
                        NodeEndPoint found_ep;
                        uint32_t total_ip_list_size = total_np.size();
                        for (auto it = total_np_tmp.begin(); it != total_np_tmp.end();) {
                            auto ep_item = *it;
                            if ((ep_item.ip_ == ip) && (ep_item.port_ == port)) {
                                found_ep = ep_item;
                                total_np_tmp.erase(it);
                                break;
                            }
                            ++it;
                        }

                        if (found_ep.ip_.empty()) {
                            // not found, usually not happen
                            return total_np_tmp;
                        }
                        if (total_ip_list_size >= max_find_node_ip_cnt) {
                            // remove this NodeEndpoint which can not connect
                            return total_np_tmp;
                        }

                        // move to end
                        total_np_tmp.push_back(found_ep);
                        return total_np_tmp;
                    };

                    auto total_np_tmp = reorder_to_end_np_callback(total_np, np.ip_, np.port_, max_find_node_ip_cnt);
                    remote_node->SetEndpoints(total_np_tmp);

                    std::string log_str;
                    if (total_np_tmp.size() < total_np.size()) {
                        // remove ip:port
                        log_str = " and remove ip:" + np.ip_ + " port:" + std::to_string(np.port_);
                    }

                    try {
                        CUBE_LOG_ERROR_TABLE(
                            HexSubstr(transport_impl->global_host_->GetNid()),
                            "deliver:%p client: deliver connect node:%s (%s:%u) failed, channelid:%lu, "
                            "error_code:%d, msg:%s reorder endpoints%s",
                            fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(), np_tmp.ip_.c_str(),
                            np_tmp.port_, chan->GetId(), error.value(), error.message().c_str(), log_str.c_str());
                    } catch (std::exception& e) {
                        CUBE_LOG_ERROR_TABLE(
                            HexSubstr(transport_impl->global_host_->GetNid()),
                            "deliver:%p client: deliver connect node:%s (%s:%u) failed, channelid:%lu, "
                            "error_code:%d, msg: reorder endpoints%s",
                            fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(), np_tmp.ip_.c_str(),
                            np_tmp.port_, chan->GetId(), error.value(), log_str.c_str());
                    }
                } else {
                    CUBE_LOG_INFO_TABLE(
                        HexSubstr(transport_impl->global_host_->GetNid()),
                        "deliver:%p client: deliver connect node:%s (%s:%u) success, "
                        "channelid:%lu, call onconnect",
                        fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(), np_tmp.ip_.c_str(),
                        np_tmp.port_, chan->GetId());
                    self->OnConnect(chan, NetworkType(np_tmp.protocol_), remote_node, priority);
                }
            });

        }  // end for (const auto& priority : priority_list) {

        CUBE_LOG_INFO_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                            "deliver:%p client connect finish node:%s ip:%s port:%d protocol:%d",
                            fmt::ptr(this), HexSubstr(remote_node->Xid()).c_str(), np_tmp.ip_.c_str(), np_tmp.port_, np_tmp.protocol_);
    } // end for (const auto& np...)

}

std::shared_ptr<Session> Deliver::OnConnect(std::shared_ptr<Channel> channel, NetworkType type,
                                            const NodeInfoPtr& remote_node, uint32_t priority) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());

    auto self = shared_from_base<Deliver>();
    channel->SetMemoryStat(GetMemoryStat());
    mycrypto::Keypair keypair = transport_impl->keypair_;
    auto session = NodeSession::CreateInstance(self, channel, type, keypair, transport_impl->extra_options_.pubkey_nid_verify_);
    transport_impl->AddStatSession(session);
    session->SetMemoryStat(GetMemoryStat());
    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    bool is_client_side = remote_node ? true : false;
    node_session->SetNetworkId(transport_impl->global_host_->GetNetworkId());
    node_session->SetTimeout(transport_impl->heartbeat_interval_ * transport_impl->heartbeat_lost_count_);
    if (is_client_side) {
        node_session->UpdateDegree(kOutDegree);
        node_session->local_vinfo_ = transport_impl->connection_options_.version_info_;
        // only for clientside, priority will be set when handshake at serverside
        node_session->SetPriority(NetworkPriority(priority));
        node_session->SetNodeId(remote_node->GetNid());
    } else {
        node_session->UpdateDegree(kInDegree);
        node_session->local_vinfo_ = transport_impl->connection_options_.version_info_;
    }
    CUBE_LOG_INFO_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                        "msg11 OnConnect client_side=%d, is_noise=%d, type=%d, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u)",
                        is_client_side, type == NetworkType::kNOISETCP ? 1 : 0, type,
                        session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                        session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                        session->GetChannel()->GetLocalAddr().port(),
                        session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                        session->GetChannel()->GetRemoteAddr().port());

    if (!is_client_side) {
        // this is server side
        node_session->PreHandShake(self);
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "deliver:%p server: deliver on connect, create sessionid:%s, tcp_four_tuple:(%s:%u, %s:%u) "
            "channelid:%lu local version_info app_version:%s spec_version:%u reserved1:%s",
            fmt::ptr(this), session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            session->GetChannel()->GetLocalAddr().port(),
            session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            session->GetChannel()->GetRemoteAddr().port(),
            channel->GetId(), node_session->local_vinfo_.app_version_, node_session->local_vinfo_.spec_version_,
            node_session->local_vinfo_.reserved1_.empty() ? "" : HexEncode(node_session->local_vinfo_.reserved1_));
        return node_session;
    }

    // this is client side

    // create handshake message and send it to peer
    types::PreHandshakePayload msg;
    msg.app_version = transport_impl->connection_options_.version_info_.app_version_;
    // Force spec_version=1 for app_version == 2.6.20
    msg.spec_version = (transport_impl->connection_options_.version_info_.app_version_ == "2.6.20") ? 1 : 
                       transport_impl->connection_options_.version_info_.spec_version_;
    std::string pre_hand_reserved1 = transport_impl->connection_options_.version_info_.reserved1_;
    msg.reserved1 = std::move(pre_hand_reserved1);

    CUBE_LOG_INFO_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "deliver:%p client: deliver on connect from nid:%s, create sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
        "channelid:%lu local version_info app_version:%s spec_version:%u reserved1:%s",
        fmt::ptr(this), HexEncode(remote_node->GetNid()).c_str(),
        session->GetSessionId().value_.hex().substr(0, 8).c_str(),
        session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
        session->GetChannel()->GetLocalAddr().port(),
        session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
        session->GetChannel()->GetRemoteAddr().port(),
        channel->GetId(),
        node_session->local_vinfo_.app_version_, node_session->local_vinfo_.spec_version_,
        node_session->local_vinfo_.reserved1_.empty() ? "" : HexEncode(node_session->local_vinfo_.reserved1_));

    // attention: always using version = 0 to pack/unpack for PreHandshakePayload
    size_t pack_size = ssz::SSZObjectView<types::PreHandshakePayload>::PackedSize(msg, 0);
    std::string pro_msg(pack_size, '\0');
    auto view = ssz::SSZObjectView<types::PreHandshakePayload>(
        ssz::Buffer{reinterpret_cast<uint8_t*>(&pro_msg[0]), pro_msg.size()});

    auto error = view.Pack(msg, 0);
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                             "PreHandshakePayload SerializeToString failed, sessionid:%s", session->GetSessionId().value_.hex().substr(0, 8).c_str());
        return nullptr;
    }

    auto prehandshake_msg = std::make_shared<bytes>(pro_msg.begin(), pro_msg.end());

    session->PreHandShake(prehandshake_msg, self);

    return session;
}

std::shared_ptr<Session> Deliver::OnPreHandShake(std::shared_ptr<Session> session,
                                                 const Packet& packet) {
    std::shared_ptr<Channel> channel = session->GetChannel();
    std::string role = (channel->type() == Channel::Type::CLIENT) ? "client" : "server";
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    bool is_client_side = (channel->type() == Channel::Type::CLIENT) ? true : false;
    auto type = session->GetNetworkType();

    CUBE_LOG_INFO_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "zzy01 deliver:%p %s: deliver on prehandshake from sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) channelid:%lu",
        fmt::ptr(this), role.c_str(),
        node_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
        node_session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
        node_session->GetChannel()->GetLocalAddr().port(),
        node_session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
        node_session->GetChannel()->GetRemoteAddr().port(),
        channel->GetId());

    // server completes the connection
    if (!is_client_side) {
        types::PreHandshakePayload msg;
        msg.app_version = transport_impl->connection_options_.version_info_.app_version_;
        // Force spec_version=1 for app_version >= 2.6.20
        msg.spec_version = (transport_impl->connection_options_.version_info_.app_version_ >= "2.6.20") ? 1 : 
                           transport_impl->connection_options_.version_info_.spec_version_;
        std::string pre_hand_reserved1 = transport_impl->connection_options_.version_info_.reserved1_;
        msg.reserved1 = std::move(pre_hand_reserved1);

        // attention: always using version = 0 to pack/unpack for PreHandshakePayload
        size_t pack_size = ssz::SSZObjectView<types::PreHandshakePayload>::PackedSize(msg, 0);
        auto msg_data = std::make_shared<bytes>();
        msg_data->resize(pack_size);
        auto view = ssz::SSZObjectView<types::PreHandshakePayload>(
            ssz::Buffer{msg_data->data(), msg_data->size()});
        auto error = view.Pack(msg, 0);
        if (error != ssz::SSZError::OK) {
            CUBE_LOG_ERROR("PreHandshakePayload SerializeToString failed, sessionid:%s", session->GetSessionId().value_.hex().substr(0, 8).c_str());
        }

        node_session->WriteMessage(msg_data, kTransportPreHandshake);
    }  // end if (role == "server")

    // now two sides know specversion of each other

    CUBE_LOG_INFO_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "msg1101 OnPreHandShake client_side=%d, is_noise=%d, type=%d, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u)",
        is_client_side, type == NetworkType::kNOISETCP ? 1 : 0, type,
        session->GetSessionId().value_.hex().substr(0, 8).c_str(),
        session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
        session->GetChannel()->GetLocalAddr().port(),
        session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
        session->GetChannel()->GetRemoteAddr().port());

    if (type == NetworkType::kNOISETCP) {
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "msg02 noise run prepare client_side=%d, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u)",
            is_client_side,
            session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            session->GetChannel()->GetLocalAddr().port(),
            session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            session->GetChannel()->GetRemoteAddr().port());

      mycrypto::Keypair keypair = transport_impl->keypair_;
      const auto& channel_option = transport_impl->GetChannelOption();

      auto marshaller = std::make_unique<
          cubelibp2p::security::noise::HandshakeMessageMarshallerImpl>();
      auto signer = std::make_unique<cubelibp2p::basic::MySigner>(keypair);
      auto hs = std::make_shared<cubelibp2p::security::noise::Handshake>(
          std::move(signer), std::move(marshaller), node_session,
          is_client_side, shared_from_base<Deliver>(),
          channel_option.noise_cipher_suite_);

      // 8 bytes node_id
      std::array<uint8_t, 32> nid;
      auto host_nid = transport_impl->global_host_->GetNid();
      const auto& network_id = transport_impl->global_host_->GetNetworkId();
      const auto& verification_info =
          transport_impl->global_host_->GetVerificationInfo();
      std::copy(host_nid.begin(), host_nid.begin() + nid.size(), nid.data());
      auto ret = hs->Run(nid, network_id, verification_info);
      CUBE_LOG_INFO_TABLE(HexSubstr(transport_impl->global_host_->GetNid()),
                          "msg03 noise run post client_side=%d, ret=%d, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u)",
                          is_client_side, ret ? 0 : 1,
                          session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                          session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                          session->GetChannel()->GetLocalAddr().port(),
                          session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                          session->GetChannel()->GetRemoteAddr().port());
      if (ret) {
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "deliver:%p on prehandshake from sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
            "channelid:%lu, network_id:%" PRIu64 " verification_info:%s, noise handshake run. client_side=%d",
            fmt::ptr(this),
            session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            session->GetChannel()->GetLocalAddr().port(),
            session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            session->GetChannel()->GetRemoteAddr().port(),
            channel->GetId(), network_id, HexEncode(verification_info).c_str(),
            is_client_side);
      }

        return node_session;
    }  // end if (type == NetworkType::kNOISETCP) {

    // normal case exclude noise

    if (!is_client_side) {
        // this is server side
        node_session->HandShake(shared_from_base<Deliver>());
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "deliver:%p server: deliver on prehandshake from sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) channelid:%lu",
            fmt::ptr(this), session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            session->GetChannel()->GetLocalAddr().port(),
            session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            session->GetChannel()->GetRemoteAddr().port(),
            channel->GetId());
        return node_session;
    }

    CUBE_LOG_INFO_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "deliver:%p client: deliver on prehandshake from sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) channelid:%lu",
        fmt::ptr(this), session->GetSessionId().value_.hex().substr(0, 8).c_str(),
        session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
        session->GetChannel()->GetLocalAddr().port(),
        session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
        session->GetChannel()->GetRemoteAddr().port(),
        channel->GetId());

    // this is client side

    // create handshake message and send it to peer
    types::TransportHandshake msg;
    msg.nid = transport_impl->global_host_->GetNid();
    msg.priority = node_session->GetPriority();
    msg.network_id = transport_impl->global_host_->GetNetworkId();

    size_t pack_size = ssz::SSZObjectView<types::TransportHandshake>::PackedSize(msg, node_session->GetLowerSpecversion());

    std::string pro_msg(pack_size, '\0');

    auto view = ssz::SSZObjectView<types::TransportHandshake>(
        ssz::Buffer{reinterpret_cast<uint8_t*>(&pro_msg[0]), pro_msg.size()});

    auto error = view.Pack(msg, node_session->GetLowerSpecversion());
    if (error != ssz::SSZError::OK) {
        CUBE_LOG_ERROR_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "TransportHandshake SerializeToString failed, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u)",
            session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            session->GetChannel()->GetLocalAddr().port(),
            session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            session->GetChannel()->GetRemoteAddr().port());
        return nullptr;
    }

    auto handshake_msg = std::make_shared<bytes>(pro_msg.begin(), pro_msg.end());

    session->HandShake(handshake_msg, shared_from_base<Deliver>());

    return session;
}

void Deliver::OnHandShake(std::shared_ptr<Session> session, const Packet& packet) {
    std::shared_ptr<Channel> channel = session->GetChannel();
    std::string role = (channel->type() == Channel::Type::CLIENT) ? "client" : "server";
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    auto nid = node_session->GetNodeId();
    auto pubkey = node_session->GetPubKey();
    auto rsid = node_session->GetRemoteSid();
    auto host_id = transport_impl->global_host_->GetNid();

    // local_vinfo is ready and remote_vinfo is ready, It's ready to recalculate session degree
    node_session->UpdateDegree();

    CUBE_LOG_INFO_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "zzy01 deliver:%p role:%s: deliver on handshake from nid:%s, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
        "remote sessionid:%s, channelid:%lu degree:%s real_degree:%s",
        fmt::ptr(this), role.c_str(), HexEncode(nid).c_str(),
        node_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
        session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
        session->GetChannel()->GetLocalAddr().port(),
        session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
        session->GetChannel()->GetRemoteAddr().port(),
        rsid.c_str(), channel->GetId(),
        (node_session->Degree() == InOutDegree::kOutDegree) ? "out" : "in",
        (node_session->RealDegree() == InOutDegree::kOutDegree) ? "out" : "in");


    bool check_fullmesh_exist_status = false;
    if (auto cb = transport_impl->check_fullmesh_exist_callback_) {
        check_fullmesh_exist_status = cb();
    }

    // why need a lock? because GetDeliver() and AddDeliver() must be atomic
    // std::unique_lock<std::mutex> lock(transport_impl->connect_mutex_);
    // std::unique_lock<std::recursive_mutex> lock(transport_impl->connect_mutex_);

#ifdef CUBE_ENABLE_UT_MODE
    // std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_onerror_after_onhandshake")) {
        std::cerr << "get cube_ut_force_onerror_after_onhandshake, set cube_ut_after_handshake_flag 1" << std::endl;
        putenv(const_cast<char*>("cube_ut_after_handshake_flag=1"));
    }
#endif

    node_session->SetHandshaked(true);
    auto self_deliver = shared_from_base<Deliver>();
    bool ok_flag = false;

    do {
        if (!transport_impl->OnVerifyNetworkAccess(nid, {pubkey.begin(), pubkey.end()}, node_session->GetPriority())) {
            CUBE_LOG_ERROR_TABLE(
                HexSubstr(transport_impl->global_host_->GetNid()),
                "deliver OnHandShake verify network access failed of nid:%s sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) channelid:%lu",
                HexEncode(nid).c_str(), node_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                node_session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                node_session->GetChannel()->GetLocalAddr().port(),
                node_session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                node_session->GetChannel()->GetRemoteAddr().port(),
                channel->GetId());
            ok_flag = false;
            break;
      }

        // check if this node is in full-mesh network
        if ((node_session->GetPriority() != NetworkPriority::kLEVEL0) && !check_fullmesh_exist_status) {
            CUBE_LOG_ERROR_TABLE(
                HexSubstr(transport_impl->global_host_->GetNid()),
                "deliver OnHandShake check fullmesh exist failed of nid:%s "
                "sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) channelid:%lu priority:%u",
                HexEncode(nid).c_str(),
                node_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                node_session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                node_session->GetChannel()->GetLocalAddr().port(),
                node_session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                node_session->GetChannel()->GetRemoteAddr().port(),
                channel->GetId(), node_session->GetPriority());
            ok_flag = false;
            break;
        } // end if (node_session->GetPriority() != NetworkPriority::kLEVEL0)


        auto add_result = transport_impl->AddDeliver(nid, self_deliver);
        if (add_result.first) {
            // the first time add deliver of nid
            if (!AddSession(node_session)) {
                ok_flag = false;
                break;
            }

            CUBE_LOG_INFO_TABLE(
                HexSubstr(transport_impl->global_host_->GetNid()),
                "deliver:%p role:%s: deliver:%p AddSession ok, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                "remote nid:%s remote sessionid:%s protocol:%u degree:%u priority:%u",
                fmt::ptr(this), role.c_str(), fmt::ptr(this),
                node_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                node_session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                node_session->GetChannel()->GetLocalAddr().port(),
                node_session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                node_session->GetChannel()->GetRemoteAddr().port(),
                HexSubstr(nid).c_str(), rsid.c_str(), node_session->GetNetworkType(), node_session->Degree(),
                node_session->GetPriority());

            node_session->AsyncWaitMessage(self_deliver);
            node_session->AsyncWaitError(self_deliver);
            ok_flag = true;
            break;
        } else {
            // already exist a old_deliver, then AddSession to this old_deliver
            auto old_deliver = add_result.second;
            // attention: reset deliver
            node_session->SetDeliver(old_deliver);
            if (!old_deliver->AddSession(node_session)) {
                ok_flag = false;
                break;
            }

            CUBE_LOG_INFO_TABLE(
                HexSubstr(transport_impl->global_host_->GetNid()),
                "deliver:%p role:%s: old_deliver:%p AddSession ok, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
                "remote nid:%s remote sessionid:%s protocol:%u degree:%u priority:%u",
                fmt::ptr(this), role.c_str(), fmt::ptr(old_deliver.get()),
                node_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
                node_session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
                node_session->GetChannel()->GetLocalAddr().port(),
                node_session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
                node_session->GetChannel()->GetRemoteAddr().port(),
                HexSubstr(nid).c_str(), rsid, node_session->GetNetworkType(), node_session->Degree(),
                node_session->GetPriority());

            // attention: using old_deliver as handler
            node_session->AsyncWaitMessage(old_deliver);
            node_session->AsyncWaitError(old_deliver);
            ok_flag = true;
            break;
        } // end if (add_result.first)

    } while (0);

    // channel add to pendingchannel map when connect, now it's time to erase channel from
    // pendingchannel map when onhandshake called
    transport_impl->RemovePendingChannel(session->GetChannel());

    if (ok_flag) {
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "deliver:%p role:%s: AddSession success, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
            "remote nid:%s remote sessionid:%s protocol:%u degree:%u priority:%u",
            fmt::ptr(this), role.c_str(),
            node_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            node_session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            node_session->GetChannel()->GetLocalAddr().port(),
            node_session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            node_session->GetChannel()->GetRemoteAddr().port(),
            HexSubstr(nid).c_str(), rsid,
            node_session->GetNetworkType(), node_session->Degree(), node_session->GetPriority());

        for (const auto& cb : transport_impl->addnode_after_conn_callback_vec_) {
            cb(session->GetLowerSpecversion(), nid, pubkey);
        }

        return;
    }

    CUBE_LOG_INFO_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "deliver:%p role:%s: AddSession ignore, will destroy this sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
        "remote nid:%s remote sessionid:%s protocol:%u degree:%u priority:%u",
        fmt::ptr(this), role.c_str(),
        node_session->GetSessionId().value_.hex().substr(0, 8).c_str(),
        node_session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
        node_session->GetChannel()->GetLocalAddr().port(),
        node_session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
        node_session->GetChannel()->GetRemoteAddr().port(),
        HexSubstr(nid).c_str(), rsid,
        node_session->GetNetworkType(), node_session->Degree(), node_session->GetPriority());

    node_session->Destroy();
    return;
}

void Deliver::Destroy() {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    auto self = shared_from_base<Deliver>();
    CUBE_LOG_INFO_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "deliver:%p destroy, use_count:%ld, will clean all sessions", fmt::ptr(this), self.use_count());
    std::vector<std::shared_ptr<DeliverSession>> session_list;
    {
        std::unique_lock<std::mutex> lock(session_list_mutex_);
        session_list = session_list_;
    }

    for (auto& session : session_list) {
        auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
        auto nid = node_session->GetNodeId();
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "deliver:%p Destroy sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) protocol:%u for nid:%s", fmt::ptr(this),
            session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            session->GetChannel()->GetLocalAddr().port(),
            session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            session->GetChannel()->GetRemoteAddr().port(),
            session->GetNetworkType(), HexEncode(nid).c_str());

        session->Destroy();
    }
}

void Deliver::HandleEvent(const DeliverEventInfo& event_info) {
    auto conn_manager_ctx = std::dynamic_pointer_cast<TransportImpl>(transport_.lock())
                              ->connect_manager_thread_group_->GetIoContext();
    if (!conn_manager_ctx) {
        CUBE_LOG_ERROR("connection_manager thread group invalid, handleevent failed");
        return;
    }

    auto self = shared_from_base<Deliver>();
    if (!conn_manager_ctx->get_executor().running_in_this_thread()) {
        conn_manager_ctx->post([self, this, event_info]() {
            HandleEvent(event_info);
        });
        return;
    }

    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());

    auto& is_handshake = event_info.is_handshake_;
    auto& nid_mismatch = event_info.nid_mismatch_;
    auto& network_type = event_info.network_type_;
    auto& network_priority = event_info.network_priority_;
    auto& session_id = event_info.session_id_;
    auto& nid = event_info.nid_;

    if (nid_mismatch) {
        // nid not matched when handshake
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "OnError found nid mismatch error. deliver:%p sessionid:%s remote nid:%s protocol:%u is_handshake:%u priority:%u ",
            fmt::ptr(this), session_id.value_.hex().substr(0, 8).c_str(), HexSubstr(nid).c_str(),
            network_type, is_handshake, network_priority);
        for (const auto& cb : transport_impl->handshakenidmismatch_callback_vec_) {
            cb(nid);
        }
    } // end if (nid_mismatch)

    if (!is_handshake) {
        // not handshaked, then do not callback(heartbeatfailed/onsessiondown)
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "OnError is_handshake false. deliver:%p sessionid:%s remote nid:%s protocol:%u is_handshake:%u priority:%u ",
            fmt::ptr(this), session_id.value_.hex().substr(0, 8).c_str(), HexSubstr(nid).c_str(),
            network_type, is_handshake, network_priority);
        return;
    }

    if (network_priority != NetworkPriority::kLEVEL0) {
        CUBE_LOG_INFO_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "msg016 reconnect immediatelly for none-0 priority. deliver:%p sessionid:%s remote nid:%s protocol:%u is_handshake:%u priority:%u ",
            fmt::ptr(this), session_id.value_.hex().substr(0, 8).c_str(), HexSubstr(nid).c_str(),
            network_type, is_handshake, network_priority);
        for (const auto& cb : transport_impl->sessiondown_callback_vec_) {
            cb(nid, network_type, network_priority);
        }
    } else {
        CUBE_LOG_WARN_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "msg013 call heart failed callbak. deliver:%p sessionid:%s remote nid:%s protocol:%u is_handshake:%u priority:%u ",
            fmt::ptr(this), session_id.value_.hex().substr(0, 8).c_str(), HexSubstr(nid).c_str(),
            network_type, is_handshake, network_priority);
        // call heartbeat failed callback: remove from neighbor table
        for (const auto& cb : transport_impl->heartbeat_callback_vec_) {
            cb(nid);
        }
    }

}

void Deliver::OnError(std::shared_ptr<Session> session, const boost::system::error_code& error) {
    auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
    // error, disconnect channel, remove session, udpate node state
    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    auto nid = node_session->GetNodeId();
    TcpEndpoint src_endpoint;
    TcpEndpoint dest_endpoint;
    if (auto ch = session->GetChannel()) {
        src_endpoint = ch->GetLocalAddr();
        dest_endpoint = ch->GetRemoteAddr();
    }

    bool is_handshake = session->IsHandshaked();
    auto network_type = session->GetNetworkType();
    auto network_priority = NetworkPriority(session->GetPriority());
    auto session_id = session->GetSessionId();

    DeliverEventInfo event_info;
    event_info.is_handshake_ = is_handshake;
    event_info.network_type_ = network_type;
    event_info.network_priority_ = network_priority;
    event_info.session_id_ = session_id;
    event_info.nid_ = nid;

    CUBE_LOG_WARN_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "OnError called deliver:%p sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
        "remote nid:%s protocol:%u is_handshake:%u priority:%u ",
        fmt::ptr(this), session_id.value_.hex().substr(0, 8).c_str(),
        src_endpoint.address().to_string().c_str(),
        src_endpoint.port(),
        dest_endpoint.address().to_string().c_str(),
        dest_endpoint.port(),
        HexSubstr(nid).c_str(),
        session->GetNetworkType(), is_handshake, network_priority);

    {
        auto label = std::make_pair("priority", std::to_string(network_priority));
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_SESSION_ONERROR_NUM, label);
    }

    transport_impl->RemovePendingChannel(session->GetChannel());

    if (error == boost::system::errc::permission_denied) {
        event_info.nid_mismatch_ = true;
    }

    CUBE_LOG_WARN_TABLE(
        HexSubstr(transport_impl->global_host_->GetNid()),
        "msg010 deliver:%p RemoveSession ok, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
        "remote nid:%s protocol:%u is_handshake:%u priority:%u",
        fmt::ptr(this), session->GetSessionId().value_.hex().substr(0, 8).c_str(),
        src_endpoint.address().to_string().c_str(),
        src_endpoint.port(),
        dest_endpoint.address().to_string().c_str(),
        dest_endpoint.port(),
        HexSubstr(nid).c_str(),
        session->GetNetworkType(), is_handshake, network_priority);
    RemoveSession(node_session, true);

    HandleEvent(event_info);
}

void Deliver::OnMessage(std::shared_ptr<Session> session, std::shared_ptr<Message> msg) {
    // do nothing, only for interface implement
}

void Deliver::OnMessage(std::shared_ptr<Session> session, const Packet& packet) {
    uint32_t size = sizeof(packet) + packet.body_->size();
    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    {  // metrics
        auto label = std::make_pair("msg_type", std::to_string(packet.cmdid_));
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_INBOUND_PKG_NUM, label);
        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_INBOUND_PKG_SIZE, size, label);
    }
    // zzy: this cost so many time in flame graph, delete it and try
    // UpdateActiveTime(session);
    if (MessageType::kTransportHeatBeat == MessageType(packet.cmdid_)) {
        return;
    }
    if ((MessageType::kTransportHeartBeatReq == MessageType(packet.cmdid_))
        || (MessageType::kTransportHeartBeatRsp == MessageType(packet.cmdid_))) {
        OnHeartBeat(session, packet);
        return;
    }

    if (0 != packet.seq_) {
        auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
        CUBE_LOG_DEBUG_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "deliver on message from node:%s msg_type:%u msg_id:%u size:%u",
            HexSubstr(node_session->GetNodeId()).c_str(), packet.cmdid_,
            packet.seq_, size);
    }

    auto self = shared_from_base<Deliver>();
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t now_timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    auto start_timestamp = static_cast<uint32_t>(now_timestamp & 0xFFFFFFFF);
    if (mem_stat_) {
        if (mem_stat_->BeyondMaxReadMemory()) {
            auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
            CETINA_COUNTER_ADD(K_CUBENET_TOTAL_DROP_MEMORY, packet.body_->size());
            CUBE_LOG_WARN_TABLE(
                HexSubstr(transport_impl->global_host_->GetNid()),
                "deliver on message from node:%s msg_type:%u msg_id:%u "
                "size:%u, will drop this message, [memory_limit] "
                "total_read_memory:%lu beyond max_read_memory:%lu",
                HexSubstr(node_session->GetNodeId()).c_str(), packet.cmdid_,
                packet.seq_, size, mem_stat_->GetTotalReadMemory(),
                mem_stat_->max_read_mem_limit_);
            return;
        }

        mem_stat_->IncReadMemory(packet.body_->size());
    }

    if (MessageType(packet.cmdid_) >= kApplicationMsgBegin) {
        auto worker_wrapper = std::dynamic_pointer_cast<TransportImpl>(transport_.lock())
                                  ->worker_thread_group_->GetIoContextWrapper();
        worker_wrapper->IncreaseCount();

        auto label = std::make_pair("thread_id", std::string("worker_0"));
        auto task_num = worker_wrapper->GetCount();
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_WORKER_THREAD_TASKS_NUM, task_num, label);

        worker_wrapper->get_io_ctx()->post(
            [packet, this, self, session, start_timestamp, worker_wrapper]() {
                worker_wrapper->DecreasesCount();
                auto num = worker_wrapper->GetCount();
                // std::ostringstream oss;
                // std::thread::id this_id = std::this_thread::get_id();
                // oss << this_id;
                // std::string thread_id_str = oss.str();
                auto label = std::make_pair("thread_id", std::string("worker_") + getCurrentThreadId());
                CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_WORKER_THREAD_TASKS_NUM, num, label);
                self->HandleMessage(session, packet, start_timestamp);
            });

    } else {
        auto worker_wrapper = std::dynamic_pointer_cast<TransportImpl>(transport_.lock())
                                  ->inner_worker_thread_group_->GetIoContextWrapper();
        worker_wrapper->IncreaseCount();
        auto label = std::make_pair("thread_id", std::string("inner_worker_0"));
        auto task_num = worker_wrapper->GetCount();
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_INNER_WORKER_THREAD_TASKS_NUM, task_num, label);

        worker_wrapper->get_io_ctx()->post(
            [packet, this, self, session, start_timestamp, worker_wrapper]() {
                worker_wrapper->DecreasesCount();
                auto num = worker_wrapper->GetCount();
                // std::ostringstream oss;
                // std::thread::id this_id = std::this_thread::get_id();
                // oss << this_id;
                // std::string thread_id_str = oss.str();
                auto label = std::make_pair("thread_id", std::string("inner_worker_") + getCurrentThreadId());
                CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_INNER_WORKER_THREAD_TASKS_NUM, num, label);
                CUBE_LOG_DEBUG("inner worker count:%u msg_type:%u", num, packet.cmdid_);
                self->HandleMessage(session, packet, start_timestamp);
            });
    }
}

void Deliver::HandleMessage(std::shared_ptr<Session> session, const Packet& packet,
                            uint32_t start_time) {
    if (mem_stat_) {
        mem_stat_->DecReadMemory(packet.body_->size());
    }

    if (0 != packet.seq_) {
        uint32_t size = sizeof(packet) + packet.body_->size();
        auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
        CUBE_LOG_DEBUG_TABLE(
            HexSubstr(transport_impl->global_host_->GetNid()),
            "deliver on message from node:%s msg_type:%u msg_id:%u size:%u",
            HexSubstr(session->GetNodeId()).c_str(), packet.cmdid_,
            packet.seq_, size);
    }

    // validate message size before SSZ deserialization to prevent memory exhaustion
    if (!packet.body_ || packet.body_->data() == nullptr || packet.body_->size() == 0) {
        CUBE_LOG_WARN("deliver HandleMessage: packet body is null or empty, "
            "cmdid=%u seq=%u, dropping message", packet.cmdid_, packet.seq_);
        return;
    }

    auto max_message_size = session->GetChannel()->GetMaxMessageSize() + 10 * 1024 * 1024;
    if (packet.body_->size() > max_message_size) {
        CUBE_LOG_ERROR("transport message size %zu exceeds max_message_size %u, dropping",
                       packet.body_->size(), max_message_size);
        return;
    }

    auto message =  std::make_shared<types::TransportMessage>();
    auto spec_version = session->GetLowerSpecversion();
    auto max_hop_num = std::dynamic_pointer_cast<TransportImpl>(transport_.lock())->message_handler_->max_hop_num_;
    auto error = ssz::SSZObjectView<types::TransportMessage>(
        ssz::Buffer{packet.body_->data(), packet.body_->size()})
        .Unpack(*message, spec_version);
    if (error != ssz::SSZError::OK) {
        std::stringstream ss;
        if (packet.body_->size() < 200) {
            for (auto i : *(packet.body_)) {
                ss << static_cast<int>(i) << " ";
            }
        }
        CUBE_LOG_WARN("msg301 ssz ParseFromString/Array failed size=%d cmdid=%d seq=%d data=[%s]",
            packet.body_->size(), packet.cmdid_, packet.seq_, ss.str().c_str());
        return;
    }
    // CUBE_LOG_DEBUG("msg302 ssz ParseFromString/Array ok size=%d cmdid=%d seq=%d", packet.body_->size(), packet.cmdid_, packet.seq_);
    message->func_queue_end_time = packet.func_queue_end_time_;
    message->send_packet_queue_end_time = packet.send_packet_queue_end_time_;
    message->asio_handler_end_time = packet.asio_handle_end_time_;
    message->hop_num = message->hop_num + 1;
    if (message->hop_num > max_hop_num) {
        bool broadcast_msg_flag  = IsBroadcastAddr(message->dest_node.Acquire<std::string>());
        std::string broadcast_msg_flag_str = broadcast_msg_flag ? "broadcast":"unicast";

        { // metrics
            auto label = std::make_pair("broadcast_or_unicast", broadcast_msg_flag_str);
            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_MAX_HOP_NUM_MSG_NUM, label);
        }

        CUBE_LOG_WARN("hop_num:%u is bigger than max_hop_num:%u, maybe circle happen, stop spread %s message. "
            "msg_id:%u msg_type:%u src_node:%s dest_node:%s, sessionid:%s tcp_four_tuple:(%s:%u, %s:%u) "
            "session_nid:%s session_endpoint:%s:%u",
            message->hop_num, max_hop_num, broadcast_msg_flag_str.c_str(), message->msg_id, message->msg_type,
            HexSubstr(message->src_node.Acquire<std::string>()).c_str(),
            HexSubstr(message->dest_node.Acquire<std::string>()).c_str(),
            session->GetSessionId().value_.hex().substr(0, 8).c_str(),
            session->GetChannel()->GetLocalAddr().address().to_string().c_str(),
            session->GetChannel()->GetLocalAddr().port(),
            session->GetChannel()->GetRemoteAddr().address().to_string().c_str(),
            session->GetChannel()->GetRemoteAddr().port(),
            HexSubstr(session->GetNodeId()).c_str(),
            session->GetChannel()->GetRemoteAddr().address().to_string(),
            session->GetChannel()->GetRemoteAddr().port());
        return;
    }

    std::dynamic_pointer_cast<TransportImpl>(transport_.lock())
        ->message_handler_->HandleMessage(std::dynamic_pointer_cast<DeliverSession>(session), message);
    {
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        uint64_t now_timestamp =
            std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        auto end_timestamp = static_cast<uint32_t>(now_timestamp & 0xFFFFFFFF);

        auto label = std::make_pair("msg_type", std::to_string(packet.cmdid_));
        CUBE_LOG_DEBUG("handle packet queue: msg_id:%u msg_type:%u start_time:%u end_time:%u, own:%u",
                       message->msg_id, packet.cmdid_, start_time, end_timestamp, end_timestamp - start_time);
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_HANDLE_PACKET_QUEUE_OWN, end_timestamp - start_time,
                                    label);
        CETINA_COUNTER_ADD_WITH_LABEL(K_CUBENET_INBOUND_RAW_PKG_SIZE, message->msg.Size(), label);
    }
}

void Deliver::OnHeartBeat(std::shared_ptr<Session> session, const Packet& packet) {
    UpdateHeartbeatTime(session);
    auto node_session = std::dynamic_pointer_cast<NodeSession>(session);
    // CUBE_LOG_DEBUG("recv heartbeat from node:%s msg_type:%u",
    //                node_session->GetHexShortNid().c_str(), packet.cmdid_);
    if (MessageType::kTransportHeartBeatReq == MessageType(packet.cmdid_)) {
        // parse req data
        types::TransportHeartBeatReq req;

        ssz::SSZObjectView<types::TransportHeartBeatReq>(
            ssz::Buffer{packet.body_->data(), packet.body_->size()})
            .Unpack(req, session->GetLowerSpecversion());

        // construct rsp data
        types::TransportHeartBeatRsp rsp;
        rsp.send_time = req.send_time;

        /*
        auto t23 = (packet.asio_handle_end_time_  > packet.send_packet_queue_end_time_)
                       ? (packet.asio_handle_end_time_ - packet.send_packet_queue_end_time_)
                       : (packet.send_packet_queue_end_time_ - packet.asio_handle_end_time_);
        rsp.t23 = t23;
        */

        size_t pack_size = ssz::SSZObjectView<types::TransportHeartBeatRsp>::PackedSize(rsp, node_session->GetLowerSpecversion());
        std::shared_ptr<std::vector<uint8_t>> bytes_msg = std::make_shared<std::vector<uint8_t>>();
        bytes_msg->resize(pack_size);

        auto view = ssz::SSZObjectView<types::TransportHeartBeatRsp>(
            ssz::Buffer{bytes_msg->data(), bytes_msg->size()});
        auto error = view.Pack(rsp, node_session->GetLowerSpecversion());
        if (error != ssz::SSZError::OK) {
            CUBE_LOG_ERROR("TransportMessage SerializeToString failed");
        }

        // send heartbeat rsp
        node_session->WriteMessage(bytes_msg, MessageType::kTransportHeartBeatRsp);
    } else if (MessageType::kTransportHeartBeatRsp == MessageType(packet.cmdid_)) {
        types::TransportHeartBeatRsp rsp;

        ssz::SSZObjectView<types::TransportHeartBeatRsp>(
            ssz::Buffer{packet.body_->data(), packet.body_->size()})
            .Unpack(rsp, node_session->GetLowerSpecversion());

        // calculate rtt
        auto duration = std::chrono::system_clock::now().time_since_epoch();
        uint64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        auto dur = ms - rsp.send_time;

        /*
        auto t23 = (packet.asio_handle_end_time_  > packet.send_packet_queue_end_time_)
                       ? (packet.asio_handle_end_time_ - packet.send_packet_queue_end_time_)
                       : (packet.send_packet_queue_end_time_ - packet.asio_handle_end_time_);
        auto req_t23 = rsp.t23;
        dur = static_cast<uint64_t>(t23 + req_t23);
        */

        // CUBE_LOG_INFO("rtt is %lu", dur);
        if (0 == dur) {
            CUBE_LOG_INFO("rtt is 0, set to 0.99");
            SetRtt(0.99);
        } else {
            // set deliver rtt value
            SetRtt(static_cast<float>(dur));
        }
        // set deliver rtt value
        this->SetRtt(static_cast<float>(dur));
        {
            auto transport_impl = std::dynamic_pointer_cast<TransportImpl>(transport_.lock());
            auto host_nid = transport_impl->global_host_->GetNid();
            std::map<std::string, std::string> own_labels;
            own_labels.insert({"src", HexEncode(node_session->GetNodeId())});
            own_labels.insert({"dst", HexEncode(host_nid)});
            own_labels.insert({"kadkey_prefix", HexEncode(transport_impl->global_host_->GetKadKeyPrefix())});
            // CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_ROUTE_RTT, GetRtt(), own_labels);
        }

    } else {
        CUBE_LOG_WARN("invalid cmd type:%u", packet.cmdid_);
    }
}

void Deliver::UpdateActiveTime(std::shared_ptr<Session> session) {
    std::dynamic_pointer_cast<NodeSession>(session)->UpdateActiveTime();
}

void Deliver::UpdateHeartbeatTime(std::shared_ptr<Session> session) {
    std::dynamic_pointer_cast<NodeSession>(session)->UpdateLastHeartbeatTime();
}

bool Deliver::SendMessage(const NodeInfoPtr& remote_node, std::shared_ptr<bytes> msg, uint32_t type,
                          uint32_t msg_id) {
    // send message outside of deliver
    return true;

    /*
    auto session = GetSession(remote_node);
    if (!session) {
        CUBE_LOG_WARN("sendmessage failed, invalid session found, not connected");
        return false;
    }

    CUBE_LOG_DEBUG("deliver send message to node:%s msg_type:%u msg_id:%u",
                   HexSubstr(remote_node->Xid()).c_str(), type, msg_id);
    auto status = session->WriteMessage(msg, type, msg_id);
    auto ret = status > 0 ? false : true;
    if (ret) {
        // metrics
        auto label = std::make_pair("msg_type", std::to_string(type));
        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_OUTBOUND_RAW_PKG_SIZE, msg->size(), label);
    }
    return ret;
    */
}

bool Deliver::SetMemoryStat(const MemoryStatPtr& mem_stat) {
    if (mem_stat_) {
        CUBE_LOG_WARN("TransportImpl set mem_stat failed, already setted");
        return false;
    }

    mem_stat_ = mem_stat;
    return true;
}

MemoryStatPtr Deliver::GetMemoryStat() const {
    return mem_stat_;
}

}  // namespace cubenet
