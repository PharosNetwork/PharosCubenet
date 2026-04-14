// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/http_session.h"

#include <unordered_map>
#include <unordered_set>

#include <boost/system/error_code.hpp>

#include "include/cubenet/lightnet/session_base_manager.h"
#include "include/cubenet/lightnet/light_context.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/lightnet/cube_http_internal.h"
#include "include/cubenet/lightnet/light_transport_impl.h"
#include "include/cubenet/common/const_define.h"
#include "include/cubenet/metrics/metrics.h"
#include "include/cubenet/log/logging.h"
#include "pamir/cetina/cetina.h"

constexpr size_t kMaxHeaderTotalLen = 8 * 1024;              // 8K
constexpr size_t kMaxHttpRequestBodyLen = 16 * 1024 * 1024;  // 16M
constexpr size_t kMaxBufferCapacity = 16 * 1024;             // 16K
constexpr size_t kHttpVersion = 11;                          // http 1.1

using namespace boost;        // NOLINT
using namespace boost::asio;  // NOLINT

namespace cubenet {

namespace lightnet {

HttpSession::HttpSession(uint64_t id,
                         std::shared_ptr<lightnet::Socket> socket,
                         lightnet::ProtocolType protocol_type,
                         bool is_long_connection,
                         bool is_for_inner_debug,
                         lightnet::EventLoop* event_loop,
                         lightnet::SessionBaseManager* session_manager)
        : Session(id, event_loop, session_manager) {
    is_for_inner_debug_ = is_for_inner_debug;
    is_long_connection_ = is_long_connection;
    socket_ = socket;
    parser_.body_limit(kMaxHttpRequestBodyLen);
    parser_.header_limit(kMaxHeaderTotalLen);
    buffer_ = std::make_unique<lightnet::FlatBuffer>(kMaxHttpRequestBodyLen);
    idle_check_timer_ = std::make_unique<lightnet::Timer>(event_loop->GetIOCtx());
}

HttpSession::~HttpSession() = default;

void HttpSession::Run(uint64_t idle_timeout) {
    system::error_code ec;
    remote_endpoint_ = socket_->remote_endpoint(ec);
    if (ec) {
        CUBE_LOG_ERROR("get remote endpoint failed, error:%d", ec.value());
        HappenError("remote_endpoint", ec.message());
        return;
    }

    local_endpoint_ = socket_->local_endpoint(ec);
    if (ec) {
        CUBE_LOG_ERROR("get remote endpoint failed, error:%d", ec.value());
        HappenError("local_endpoint", ec.message());
        return;
    }

    StartRequestRead();
    idle_check_timer_enable_ = true;
    idle_timeout_ = idle_timeout;
    StartIdleCheckTimer(false);
}

void HttpSession::StartRequestRead() {
    CUBE_LOG_DEBUG("HttpSession StartRequestRead, session_id:%llu", Id());
    UpdateState(lightnet::HttpSessionState::kRead);
    std::shared_ptr<HttpSession> self = std::dynamic_pointer_cast<HttpSession>(shared_from_this());
    boost::beast::http::async_read(
        *socket_,
        *buffer_,
        parser_,
        [self](const lightnet::ErrorCode& error_code, size_t length) {
            if (error_code == boost::asio::error::operation_aborted) {
                // operations be cancelled by local
                CUBE_LOG_ERROR("session[id=%llu,state=%s] async_read aborted", self->Id(), self->StateStr().c_str());
                return;
            }
            if (error_code) {
                self->HappenError("async_read", error_code.message());
                return;
            }
            // normal path
            self->OnReadRequest();
        });
}

void HttpSession::StartIdleCheckTimer(bool restart) {
    if (!idle_check_timer_enable_) {
        CUBE_LOG_DEBUG("timer already cancel, session[id=%llu,state=%s]", id_, StateStr().c_str());
        return;
    }

    CUBE_LOG_DEBUG("StartIdleCheckTimer,restart=%u,session[id=%llu,state=%s]", restart, id_, StateStr().c_str());
    constexpr uint64_t kDeltaTimeMs = 10;
    uint64_t target_time_ms = LastActiveTime() + idle_timeout_ + kDeltaTimeMs;
    uint64_t now = GetCurrentTimestamp();
    uint64_t timer_time_out_ms = (target_time_ms > now) ? target_time_ms - now : idle_timeout_;

    idle_check_timer_->expires_after(boost::asio::chrono::milliseconds(timer_time_out_ms));
    std::shared_ptr<HttpSession> self = std::dynamic_pointer_cast<HttpSession>(shared_from_this());
    idle_check_timer_->async_wait([self](const boost::system::error_code& error_code) {
        if (error_code) {
            CUBE_LOG_DEBUG(
                "IdleCheckCallBack error, session[id=%llu,state=%s], "
                "err[value=%d,msg=%s]",
                self->Id(),
                self->StateStr().c_str(),
                error_code.value(),
                error_code.message());
            return;
        }
        self->OnIdleTimeOutCheck();
    });
}

void HttpSession::OnReadRequest() {
    // limit buffer_ capacity
    {
        if (buffer_->capacity() > kMaxBufferCapacity) {
            buffer_->shrink_to_fit();
        }
    }
    UpdateLastActiveTime();
    HandleRequest();
}

void HttpSession::OnWriteResponse() {
    if (!is_long_connection_) {
        Close();
        return;
    }
    ResetForNextRequest();
    UpdateLastActiveTime();
    StartRequestRead();
}

void HttpSession::OnIdleTimeOutCheck() {
    uint64_t now = GetCurrentTimestamp();
    // time out, close session
    if (IsIdleTimeOut(now)) {
        CUBE_LOG_WARN(
            "IdleCheckCallBack, TimeOut session[id=%llu,state=%s],"
            "now=%llu,last_active_time=%llu",
            id_,
            StateStr().c_str(),
            now,
            LastActiveTime());
        idle_check_timer_enable_ = false;
        HappenError("OnIdleTimeOutCheck", "idle_time_out");
        return;
    }

    // retart the timer.
    StartIdleCheckTimer(/*restart*/ true);
}

void HttpSession::Close() {
    UpdateState(lightnet::HttpSessionState::kClose);
    socket_->close();
    if (idle_check_timer_enable_) {
        idle_check_timer_->cancel();
        idle_check_timer_enable_ = false;
    }
    session_manager_->DelSession(id_);
}

void HttpSession::HappenError(const std::string& func_name, const std::string& error_message) {
    CUBE_LOG_ERROR("call %s happen error. session[id=%llu,state=%s],err=%s",
                   func_name.c_str(),
                   id_,
                   StateStr().c_str(),
                   error_message.c_str());
    Close();
}

void HttpSession::UpdateState(HttpSessionState state) {
    /** State Change
     * kInit -> kRead
     * kRead -> kHandle, kClose
     * kHandle -> kWrite, kClose
     * kWrite -> kRead, kClose
     */
    CUBE_LOG_DEBUG("session[id=%llu],old_state=%s,new_state=%s",
                   id_,
                   StateStr(state_).c_str(),
                   StateStr(state).c_str());

    if (state_ == HttpSessionState::kClose) {
        // METRICS_COUNTER_INC(already_close_state);
        CUBE_LOG_ERROR("error_update,id=%llu,old_state=%s,new_state=%s",
                       id_,
                       StateStr(state_).c_str(),
                       StateStr(state).c_str());
        return;
    }

    // Define a legal state transition table
    static const std::unordered_map<HttpSessionState, std::unordered_set<HttpSessionState>> kValidTransitions = {
        {HttpSessionState::kInit, {HttpSessionState::kRead}},
        {HttpSessionState::kRead, {HttpSessionState::kHandle, HttpSessionState::kClose}},
        {HttpSessionState::kHandle, {HttpSessionState::kWrite, HttpSessionState::kClose}},
        {HttpSessionState::kWrite, {HttpSessionState::kRead, HttpSessionState::kClose}}};

    // Check whether the state transition is valid
    auto it = kValidTransitions.find(state_);
    if (it == kValidTransitions.end() || it->second.find(state) == it->second.end()) {
        CUBE_LOG_ERROR("error_update,id=%llu,old_state=%s,new_state=%s",
                       id_,
                       StateStr(state_).c_str(),
                       StateStr(state).c_str());
        return;
    }

    state_ = state;
}

void HttpSession::ResetForNextRequest() {
    // reset parser
    {
        parser_.~HttpRequestParser();
        // call placement new
        new (&parser_) lightnet::HttpRequestParser();
        parser_.body_limit(kMaxHttpRequestBodyLen);
        parser_.header_limit(kMaxHeaderTotalLen);
    }
}

void HttpSession::StartResponseWrite() {
    if (!http_light_context_) {
        HappenError("StartResponseWrite", "empty http_light_context");
        return;
    }
    // SetResponse(http_light_context_->Resp(), boost::beast::http::status::ok);
    UpdateLastActiveTime();
    uint64_t body_size = uint64_t(http_light_context_->Resp().BodySize());
    CUBE_LOG_DEBUG("HttpSession StartResponseWrite, session_id:%llu response.status:%d response.bodysize:%llu",
                   Id(),
                   http_light_context_->Resp().Status(),
                   body_size);

    {
        total_write_memory_ += static_cast<uint64_t>(body_size);
        total_memory_ += static_cast<uint64_t>(body_size);
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, total_memory_.load());
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_WRITE_MEMORY, total_write_memory_.load());
    }

    auto& response = http_light_context_->Resp();
    // Key step: Release as beast response (zero-copy)
    internal_resp_ = ReleaseBeastResponse(std::move(response));

    UpdateState(lightnet::HttpSessionState::kWrite);
    std::shared_ptr<HttpSession> self = std::dynamic_pointer_cast<HttpSession>(shared_from_this());
    boost::beast::http::async_write(
        *socket_,
        internal_resp_.res_,
        [self, body_size](const lightnet::ErrorCode& error_code, size_t length) {
            {
                total_write_memory_ -= static_cast<uint64_t>(body_size);
                total_memory_ -= static_cast<uint64_t>(body_size);
                CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, total_memory_.load());
                CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_WRITE_MEMORY, total_write_memory_.load());
            }

            if (error_code == boost::asio::error::operation_aborted) {
                // operations be cancelled by local
                CUBE_LOG_ERROR("session[id=%llu,state=%s] async_write aborted", self->Id(), self->StateStr().c_str());
                return;
            }
            if (error_code) {
                self->HappenError("async_write", error_code.message());
                return;
            }
            // normal path
            self->OnWriteResponse();
        });
}

std::string_view HttpSession::BeastHttpField2String(boost::beast::http::field field) {
    auto hf = boost::beast::http::to_string(field);
    return {hf.data(), hf.size()};
}

void HttpSession::HandleRequest() {
    UpdateState(lightnet::HttpSessionState::kHandle);

    std::shared_ptr<HttpSession> self = std::dynamic_pointer_cast<HttpSession>(shared_from_this());
    auto req = parser_.release();
    CUBE_LOG_DEBUG("1HttpSession HandleRequest, session_id:%llu method:%s path:%s",
                   Id(),
                   std::string(req.method_string()).c_str(),
                   std::string(req.target()).c_str());

    if (!http_light_context_) {
        auto request = MakeRequestFromBeast(&req, remote_endpoint_.address().to_string(), remote_endpoint_.port());

        if (!request) {
            CUBE_LOG_ERROR("MakeRequestFromBeast failed!");
            Close();
            return;
        }
        http_light_context_ = std::make_shared<HttpLightContext>(self, request);
    } else {
        CUBE_LOG_DEBUG("http_light_context reuse");
        http_light_context_->Req().AssignNewParsedRequest(&req);
        http_light_context_->Resp().Clear();
    }

    const auto& req_obj = http_light_context_->Req();
    std::string method = std::string(req_obj.Method());
    std::string path = std::string(req_obj.Path());
    std::string host = std::string(req_obj.Host());
    {
        total_read_memory_ += static_cast<uint64_t>(req_obj.BodySize());
        total_memory_ += static_cast<uint64_t>(req_obj.BodySize());
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, total_memory_.load());
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_READ_MEMORY, total_read_memory_.load());
    }

    CUBE_LOG_DEBUG("HttpSession HandleRequest, session_id:%llu method:%s path:%s host:%s bodysize:%zu",
                   Id(),
                   method.c_str(),
                   path.c_str(),
                   host.c_str(),
                   req_obj.BodySize());

    // Only support GET, POST, and OPTIONS methods
    if (method == "OPTIONS") {
        http_light_context_->Resp().SetHeader(
            BeastHttpField2String(boost::beast::http::field::access_control_allow_origin),
            "*");
        http_light_context_->Resp().SetHeader(
            BeastHttpField2String(boost::beast::http::field::access_control_allow_methods),
            "GET, POST, OPTIONS");
        http_light_context_->Resp().SetHeader(
            BeastHttpField2String(boost::beast::http::field::access_control_allow_headers),
            "*");
        SetResponse(http_light_context_->Resp(), boost::beast::http::status::ok);
        StartResponseWrite();
        return;
    }

    if (method != "GET" && method != "POST") {
        // Return 405 Method Not Allowed for unsupported methods
        SetResponse(http_light_context_->Resp(), boost::beast::http::status::method_not_allowed);
        StartResponseWrite();
        return;
    }

    // dispatch request from io thread to worker thread pool
    session_manager_->DispatchRequest(self, http_light_context_);

    return;
}

}  // namespace lightnet

}  // namespace cubenet
