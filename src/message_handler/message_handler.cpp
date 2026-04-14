// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include <nlohmann/json.hpp>
#include "include/cubenet/message_handler/message_handler.h"

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"
#include "src/schema/cubenet.ssz.h"
#include "include/cubenet/network/session.h"

namespace cubenet {

MessageHandlerManager::MessageHandlerManager() { memset(msg_handlers_, 0, sizeof(msg_handlers_)); }

MessageHandlerManager::~MessageHandlerManager() { UnRegisterAllMessageHandler(); }

bool MessageHandlerManager::RegisterMessageHandler(uint32_t message_type, HandlerProc callback) {
    if (message_type > MessageType::kMaxType) {
        CUBE_LOG_ERROR("registermessagehandler failed, invalid message type %d", message_type);
        return false;
    }

    auto old_handler = msg_handlers_[message_type];
    if (old_handler) {
        CUBE_LOG_WARN("registermessagehandler warning, message type %d already registered",
                 message_type);
        return false;
    }

    msg_handlers_[message_type] = callback;
    CUBE_LOG_INFO("registermessagehandler for message type %d", message_type);
    return true;
}

bool MessageHandlerManager::UnRegisterMessageHandler(uint32_t message_type) {
    if (message_type > MessageType::kMaxType) {
        CUBE_LOG_ERROR("unregistermessagehandler failed, invalid message type %d", message_type);
        return false;
    }

    msg_handlers_[message_type] = nullptr;
    return true;
}

bool MessageHandlerManager::UnRegisterAllMessageHandler() {
    memset(msg_handlers_, 0, sizeof(msg_handlers_));
    CUBE_LOG_WARN("unregister all message handler");
    return true;
}

void MessageHandlerManager::HandleMessage(const std::shared_ptr<DeliverSession>& session,
    const std::shared_ptr<types::TransportMessage>& message) {
    auto& handler = msg_handlers_[message->msg_type];

    if (nullptr == handler) {
        CUBE_LOG_WARN("handlemessage failed, empty handler for message type %d", message->msg_type);
        return;
    }

    try {
        handler(session, message);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR(
            "MessageHandlerManager::HandleMessage failed: exception occured: %s, stacktrace: %s",
            e.what(), "");
        DUMP_CALL_STACK(true, "%s exception:%s", "MessageHandlerManager::HandleMessage", e.what());
    }
}

}  // namespace cubenet
