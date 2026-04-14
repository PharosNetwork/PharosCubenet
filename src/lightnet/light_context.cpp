// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/light_context.h"

#include <utility>

#include "include/cubenet/lightnet/http_session.h"
#include "include/cubenet/lightnet/ws_session.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {

namespace lightnet {

HttpLightContext::HttpLightContext(const HttpSessionPtr& session, const CubeHttpRequestPtr& req)
        : LightContext(), request_(req), response_(std::make_shared<CubeHttpResponse>()), session_weak_(session) {}

void HttpLightContext::WriteResponse() {
    auto session = session_weak_.lock();
    if (session) {
        session->StartResponseWrite();
    } else {
        CUBE_LOG_ERROR("HttpLightContext session invalid");
    }
}

void HttpLightContext::WriteChunk(std::string_view data, bool is_last) {
}

void HttpLightContext::CloseConnection() {
    auto session = session_weak_.lock();
    if (session) {
        session->Close();
    } else {
        CUBE_LOG_ERROR("HttpLightContext session invalid");
    }
}

// ────────────────────────────────────────────────
// WsLightContext implementation
// ────────────────────────────────────────────────

WsLightContext::WsLightContext(const WsSessionWPtr& session) : LightContext(), session_weak_(session) {
    session_type_ = SessionType::kWebSocket;
}

void WsLightContext::SendBinary(std::string_view binary) {
    if (auto session = session_weak_.lock()) {
        session->SendMessage(binary);
    } else {
        CUBE_LOG_ERROR("WsLightContext session invalid");
    }
}

void WsLightContext::SendText(std::string_view text) {
    if (auto session = session_weak_.lock()) {
        session->SendMessage(text);
    } else {
        CUBE_LOG_ERROR("WsLightContext session invalid");
    }
}

void WsLightContext::Ping(std::string_view payload) {
    (void)payload;
}

void WsLightContext::CloseConnection(uint16_t code, const std::string& reason) {
    (void)code;
    (void)reason;
}

}  // namespace lightnet

}  // namespace cubenet
