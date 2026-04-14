// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/ws_session.h"

#include <unordered_map>
#include <unordered_set>

#include "include/cubenet/lightnet/session_base_manager.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/metrics/metrics.h"
#include "pamir/cetina/cetina.h"

constexpr size_t kMaxMessageLen = 16 * 1024 * 1024;  // 16M

namespace cubenet {

namespace lightnet {

WsSession::WsSession(uint64_t id,
                     std::shared_ptr<lightnet::Socket> socket,
                     lightnet::ProtocolType protocol_type,
                     lightnet::EventLoop* event_loop,
                     lightnet::SessionBaseManager* session_manager)
        : Session(id, event_loop, session_manager),
          read_buffer_(std::make_unique<lightnet::FlatBuffer>(kMaxMessageLen)),
          ws_stream_(std::make_unique<lightnet::WsStream>(std::move(*socket))),
          idle_check_timer_(std::make_unique<lightnet::Timer>(event_loop->GetIOCtx())) {
    ws_stream_->text(true);
    ws_stream_->read_message_max(kMaxMessageLen);
}

WsSession::~WsSession() = default;

void WsSession::Run(uint64_t idle_timeout) {
    StartHandshake();
    idle_check_timer_enable_ = true;
    idle_timeout_ = idle_timeout;
    StartIdleCheckTimer(/*restart*/ false);
}

std::string WsSession::StateStr() const {
    return StateStr(state_);
}

std::string WsSession::StateStr(WsSessionState state) const {
    if (WsSessionState::kInit == state) {
        return "init";
    } else if (WsSessionState::kRead == state) {
        return "read";
    } else if (WsSessionState::kHandshake == state) {
        return "handshake";
    } else if (WsSessionState::kWrite == state) {
        return "write";
    } else {
        return "close";
    }
}

void WsSession::Close() {
    UpdateState(lightnet::WsSessionState::kClose);
    lightnet::ErrorCode error_code;
    ws_stream_->close(boost::beast::websocket::close_code::normal, error_code);

    if (error_code) {
        lightnet::ErrorCode next_layer_close_error_code;
        // close socket fd
        ws_stream_->next_layer().close(next_layer_close_error_code);
        CUBE_LOG_DEBUG("Close failed. close next_layer socket. error=%s, next_layer_close_error_code=%s",
                       error_code.message().c_str(),
                       next_layer_close_error_code.message().c_str());
    } else {
        CUBE_LOG_DEBUG("Close success, session[id=%llu]", id_);
    }
}

void WsSession::UpdateState(WsSessionState state) {
    /** State Change
     * kInit -> kHandshake
     * kHandshake -> kRead, kClose
     * kRead -> kRead, kWrite, kClose
     * kWrite -> kRead, kWrite, kClose
     */
    CUBE_LOG_DEBUG("id=%llu, old_state=%s,new_state=%s", id_, StateStr(state_).c_str(), StateStr(state).c_str());

    if (state_ == WsSessionState::kClose) {
        // METRICS_COUNTER_INC(already_close_state);
        CUBE_LOG_ERROR("error_update,id=%llu, old_state=%s, new_state=%s",
                       id_,
                       StateStr(state_).c_str(),
                       StateStr(state).c_str());
        return;
    }

    // Define a legal state transition table
    static const std::unordered_map<WsSessionState, std::unordered_set<WsSessionState>> kValidTransitions = {
        {WsSessionState::kInit, {WsSessionState::kHandshake}},
        {WsSessionState::kHandshake, {WsSessionState::kRead, WsSessionState::kClose}},
        {WsSessionState::kRead, {WsSessionState::kRead, WsSessionState::kWrite, WsSessionState::kClose}},
        {WsSessionState::kWrite, {WsSessionState::kRead, WsSessionState::kWrite, WsSessionState::kClose}}};

    // Check whether the state transition is valid
    auto it = kValidTransitions.find(state_);
    if (it == kValidTransitions.end() || it->second.find(state) == it->second.end()) {
        CUBE_LOG_ERROR("error_update, id=%llu, old_state=%s, new_state=%s",
                       id_,
                       StateStr(state_).c_str(),
                       StateStr(state).c_str());
        return;
    }

    state_ = state;
}

void WsSession::HappenError(const std::string& func_name, const std::string& error_message) {
    CUBE_LOG_DEBUG("call %s happen error. session[id=%llu,state=%s], err=%s",
                   func_name.c_str(),
                   id_,
                   StateStr().c_str(),
                   error_message.c_str());
    Close();
    if (idle_check_timer_enable_) {
        idle_check_timer_->cancel();
        idle_check_timer_enable_ = false;
    }
    session_manager_->DelSession(id_);
}

void WsSession::StartHandshake() {
    UpdateState(WsSessionState::kHandshake);
    std::shared_ptr<WsSession> self = std::dynamic_pointer_cast<WsSession>(shared_from_this());
    ws_stream_->async_accept([self](const lightnet::ErrorCode& error_code) {
        if (error_code == boost::asio::error::operation_aborted) {
            // operations be cancelled by local
            CUBE_LOG_DEBUG("session[id=%llu,state=%s] async_accept aborted", self->Id(), self->StateStr().c_str());
            return;
        }
        if (error_code) {
            self->HappenError("async_accept", error_code.message());
            return;
        }
        // normal path
        self->StartMessageRead();
    });
}

void WsSession::StartMessageRead() {
    UpdateState(lightnet::WsSessionState::kRead);
    UpdateLastActiveTime();
    std::shared_ptr<WsSession> self = std::dynamic_pointer_cast<WsSession>(shared_from_this());
    ws_stream_->async_read(*read_buffer_, [self](const lightnet::ErrorCode& error_code, size_t length) {
        if (error_code == boost::asio::error::operation_aborted) {
            // operations be cancelled by local
            CUBE_LOG_ERROR("session[id=%llu,state=%s] async_read aborted", self->Id(), self->StateStr().c_str());
            return;
        }
        if (error_code) {
            self->HappenError("async_read", error_code.message());
            return;
        }
        self->is_text_ = self->ws_stream_->got_text();
        self->is_final_ = self->ws_stream_->is_message_done();
        // normal path
        self->OnReadMessage();
        // continue start async read.
        self->StartMessageRead();
    });
}

void WsSession::SendMessage(std::string_view response_message) {
    // NOTE: This function must only be called from the IO thread.
    // The thread safety is guaranteed by the following call chain:
    // 1. Sync response: IO thread → HandleMessage → SendMessage
    // 2. Async response: Worker thread → DispatchOneResponseItem
    //    → event_loop.PostTask() → IO thread → SetJsonRpcRespItem → SendMessage
    // All async write callbacks (OnWriteMessage) also execute in the IO thread.

    {
        total_write_memory_ += static_cast<uint64_t>(response_message.size());
        total_memory_ += static_cast<uint64_t>(response_message.size());
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, total_memory_.load());
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_WRITE_MEMORY, total_write_memory_.load());
    }

    write_messages_.emplace_back(response_message);
    // Check if need to start message write, the first message needs to start
    if (write_messages_.size() == 1) {
        StartMessageWrite();
    }
}

void WsSession::StartMessageWrite() {
    if (write_messages_.empty()) {
        CUBE_LOG_DEBUG("session[id=%llu],write_messages is empty, not need send", id_);
        return;
    }

    UpdateState(lightnet::WsSessionState::kWrite);
    std::shared_ptr<WsSession> self = std::dynamic_pointer_cast<WsSession>(shared_from_this());
    auto& front = write_messages_.front();
    uint32_t send_size = front.size();
    ws_stream_->async_write(
        boost::asio::const_buffer(front.data(), front.size()),
        [self, send_size](const lightnet::ErrorCode& error_code, size_t length) {
            {
                total_write_memory_ -= static_cast<uint64_t>(send_size);
                total_memory_ -= static_cast<uint64_t>(send_size);
                CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, total_memory_.load());
                CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_WRITE_MEMORY, total_write_memory_.load());
            }

            if (error_code == boost::asio::error::operation_aborted) {
                // operations be cancelled by local
                CUBE_LOG_DEBUG("session[id=%llu,state=%s] async_write aborted", self->Id(), self->StateStr().c_str());
                return;
            }
            if (error_code) {
                self->HappenError("async_write", error_code.message());
                return;
            }
            // normal path
            std::string error_message;
            if (!self->OnWriteMessage(length, error_message)) {
                self->HappenError("OnWriteMessage", error_message);
                return;
            }
            // continue start async write.
            self->StartMessageWrite();
        });
}

void WsSession::OnReadMessage() {
    CUBE_LOG_DEBUG("session[id=%llu], read_buffer_ size=%u", id_, read_buffer_->size());
    UpdateLastActiveTime();
    HandleMessage();
}

bool WsSession::OnWriteMessage(size_t length, std::string& error_message) {
    std::string message = std::move(write_messages_.front());
    if (length != message.length()) {
        CUBE_LOG_WARN(
            "message transmission incomplete, length=%zu, "
            "message.length()=%zu,session[id=%llu,state=%s]",
            length,
            message.length(),
            id_,
            StateStr().c_str());
        error_message = "message transmission incomplete";
        return false;
    }
    UpdateLastActiveTime();
    write_messages_.pop_front();
    return true;
}

void WsSession::OnIdleTimeOutCheck() {
    uint64_t now = GetCurrentTimestamp();
    // time out, close session
    if (IsIdleTimeOut(now)) {
        CUBE_LOG_WARN(
            "IdleCheckCallBack, TimeOut session[id = %llu], "
            "now = %llu, last_active_time = %llu",
            id_,
            now,
            LastActiveTime());
        idle_check_timer_enable_ = false;
        HappenError("OnIdleTimeOutCheck", "idle_time_out");
        return;
    }

    // retart the timer.
    StartIdleCheckTimer(/*restart*/ true);
}

void WsSession::HandleMessage() {
    std::string error_message;
    std::string body = boost::beast::buffers_to_string(read_buffer_->data());
    read_buffer_->consume(read_buffer_->size());

    std::shared_ptr<WsSession> self = std::dynamic_pointer_cast<WsSession>(shared_from_this());
    if (!ws_light_context_) {
        ws_light_context_ = std::make_shared<WsLightContext>(self);
    }

    ws_light_context_->current_message_ = std::move(body);
    ws_light_context_->is_text_ = is_text_;
    ws_light_context_->is_final_ = is_final_;

    {
        total_read_memory_ += static_cast<uint64_t>(ws_light_context_->current_message_.size());
        total_memory_ += static_cast<uint64_t>(ws_light_context_->current_message_.size());
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, total_memory_.load());
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_READ_MEMORY, total_read_memory_.load());
    }

    session_manager_->DispatchRequest(self, ws_light_context_);
}

void WsSession::StartIdleCheckTimer(bool restart) {
    if (!idle_check_timer_enable_) {
        CUBE_LOG_DEBUG("timer already cancel,session[id=%llu,state=%s]", id_, StateStr().c_str());
        return;
    }

    constexpr uint64_t kDeltaTimeMs = 10;
    uint64_t target_time_ms = LastActiveTime() + idle_timeout_ + kDeltaTimeMs;
    uint64_t now = GetCurrentTimestamp();
    uint64_t timer_time_out_ms = (target_time_ms > now) ? target_time_ms - now : idle_timeout_;

    CUBE_LOG_DEBUG("StartIdleCheckTimer,restart=%u,session[id=%llu,state=%s,timer_time_out_ms=%llu]",
                   restart,
                   id_,
                   StateStr().c_str(),
                   timer_time_out_ms);
    idle_check_timer_->expires_after(boost::asio::chrono::milliseconds(timer_time_out_ms));
    std::shared_ptr<WsSession> self = std::dynamic_pointer_cast<WsSession>(shared_from_this());
    idle_check_timer_->async_wait([self](const boost::system::error_code& error_code) {
        if (error_code) {
            CUBE_LOG_DEBUG(
                "IdleCheckCallBack error, session[id=%llu,state=%s], "
                "err[value=%d,msg=%s]",
                self->Id(),
                self->StateStr().c_str(),
                error_code.value(),
                error_code.message().c_str());
            return;
        }
        self->OnIdleTimeOutCheck();
    });
}

}  // namespace lightnet

}  // namespace cubenet
