// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_MESSAGE_HANDLER_MESSAGE_HANDLER_H_
#define CUBENET_INCLUDE_MESSAGE_HANDLER_MESSAGE_HANDLER_H_

#include <functional>
#include <memory>

#include "include/cubenet/network/packet.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/common/struct_define.h"
#include "src/schema/cubenet.ssz.h"


namespace cubenet {

class DeliverSession;

using HandlerProc = std::function<void(const std::shared_ptr<DeliverSession>& session, const std::shared_ptr<types::TransportMessage>&)>;

class MessageHandlerManager {
public:
    MessageHandlerManager();
    virtual ~MessageHandlerManager();

    virtual bool RegisterMessageHandler(uint32_t message_type, HandlerProc callback);
    virtual bool UnRegisterMessageHandler(uint32_t message_type);
    virtual bool UnRegisterAllMessageHandler();
    virtual void HandleMessage(const std::shared_ptr<DeliverSession>& session, const std::shared_ptr<types::TransportMessage>& message);
    virtual inline void SetMaxHopNum(uint32_t max_hop_num) { max_hop_num_ = max_hop_num; }

public:
    uint32_t max_hop_num_{MAX_HOP_NUM};

private:
    HandlerProc msg_handlers_[MessageType::kMaxType];
};

using MessageHandlerManagerPtr = std::shared_ptr<MessageHandlerManager>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_TRANSPORT_MESSAGE_HANDLER_H_
