// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/routing/neighbor_table_manager.h"

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

NeighborTableManager::NeighborTableManager(
    const std::shared_ptr<MessageHandlerManager>& message_handler) {
    message_handler_ = message_handler;
}

NeighborTableManager::~NeighborTableManager() {
    // RemoveAllNeighborTable();
}

void NeighborTableManager::AddInnerHandler() {
    CUBE_LOG_DEBUG("begin add inner handler");
    auto self = shared_from_base<NeighborTableManager>();
    message_handler_->RegisterMessageHandler(
        kRoutingExchangeAddMessage,
        [self](const std::shared_ptr<DeliverSession>& session,
               const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleRoutingExchangeMessage(session, message);
        });
    message_handler_->RegisterMessageHandler(
        kRoutingExchangeDelMessage,
        [self](const std::shared_ptr<DeliverSession>& session,
               const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleRoutingExchangeMessage(session, message);
        });
    message_handler_->RegisterMessageHandler(
        kRoutingExchangeSyncMessage,
        [self](const std::shared_ptr<DeliverSession>& session,
               const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleRoutingExchangeMessage(session, message);
        });
    message_handler_->RegisterMessageHandler(
        kRoutingExchangeHashReqMessage,
        [self](const std::shared_ptr<DeliverSession>& session,
               const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleRoutingExchangeMessage(session, message);
        });
    message_handler_->RegisterMessageHandler(
        kRoutingExchangeHashRspMessage,
        [self](const std::shared_ptr<DeliverSession>& session,
               const std::shared_ptr<types::TransportMessage>& message) {
            self->HandleRoutingExchangeMessage(session, message);
        });
}

bool NeighborTableManager::RegisterMessageHandler(uint32_t message_type, HandlerProc callback) {
    return message_handler_->RegisterMessageHandler(message_type, callback);
}

bool NeighborTableManager::AddNeighborTable(
    const std::string& kadkey_prefix, const std::shared_ptr<NeighborTableImpl>& neighbor_table) {
    std::unique_lock<std::mutex> lock(neighbor_table_map_mutex_);
    auto ifind = neighbor_table_map_.find(kadkey_prefix);
    if (ifind != neighbor_table_map_.end()) {
        CUBE_LOG_WARN("AddNeighborTable failed, kadkey_prefix:%s already exist",
                 HexEncode(kadkey_prefix).c_str());
        return false;
    }

    neighbor_table_map_[kadkey_prefix] = neighbor_table;
    CUBE_LOG_INFO("AddNeighborTable kadkey_prefix:%s", HexEncode(kadkey_prefix).c_str());
    return true;
}

bool NeighborTableManager::RemoveNeighborTable(const std::string& kadkey_prefix) {
    std::shared_ptr<NeighborTableImpl> neighbor_table = nullptr;
    {
        std::unique_lock<std::mutex> lock(neighbor_table_map_mutex_);
        auto ifind = neighbor_table_map_.find(kadkey_prefix);
        if (ifind == neighbor_table_map_.end()) {
            CUBE_LOG_WARN("RemoveNeighborTable failed, kadkey_prefix:%s not exist",
                     HexEncode(kadkey_prefix).c_str());
            return false;
        }

        neighbor_table = ifind->second;
        neighbor_table_map_.erase(ifind);
    }

    neighbor_table->Shutdown();
    CUBE_LOG_INFO("RemoveNeighborTable kadkey_prefix:%s", HexEncode(kadkey_prefix).c_str());
    return true;
}

bool NeighborTableManager::RemoveAllNeighborTable() {
    std::map<std::string, std::shared_ptr<NeighborTableImpl>> neighbor_table_map;
    {
        std::unique_lock<std::mutex> lock(neighbor_table_map_mutex_);
        CUBE_LOG_WARN("RemoveAllNeighborTable, size:%u", neighbor_table_map_.size());
        neighbor_table_map = neighbor_table_map_;
        neighbor_table_map_.clear();
    }

    for (const auto& item : neighbor_table_map) {
        item.second->Shutdown();
    }
    return true;
}

std::shared_ptr<NeighborTableImpl> NeighborTableManager::GetNeighborTable(
    const std::string& kadkey_prefix) const {
    std::unique_lock<std::mutex> lock(neighbor_table_map_mutex_);

    auto ifind = neighbor_table_map_.find(kadkey_prefix);
    if (ifind == neighbor_table_map_.end()) {
        CUBE_LOG_WARN("GetNeighborTable failed, kadkey_prefix:%s not exist",
                 HexEncode(kadkey_prefix).c_str());
        return nullptr;
    }

    return ifind->second;
}

std::vector<std::shared_ptr<NeighborTableImpl>> NeighborTableManager::GetAllNeighborTable() const {
    std::vector<std::shared_ptr<NeighborTableImpl>> rt_vec;
    std::unique_lock<std::mutex> lock(neighbor_table_map_mutex_);
    for (const auto& item : neighbor_table_map_) {
        rt_vec.push_back(item.second);
    }
    return rt_vec;
}

std::map<std::string, uint32_t> NeighborTableManager::GetAllNeighborTableSize() const {
    std::map<std::string, uint32_t> rt;
    std::unique_lock<std::mutex> lock(neighbor_table_map_mutex_);
    for (const auto& item : neighbor_table_map_) {
        rt[item.first] = item.second->GetNeighborSize();
    }
    return rt;
}

void NeighborTableManager::HandleRoutingExchangeMessage(
    const std::shared_ptr<DeliverSession>& session,
    const std::shared_ptr<types::TransportMessage>& message) {
    auto neighbor_table = GetNeighborTable(std::string(message->kadkey_prefix.Acquire()));
    if (neighbor_table) {
        neighbor_table->HandleRoutingExchangeMessage(session, message);
    }
}

}  // end namespace cubenet
