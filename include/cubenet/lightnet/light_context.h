// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_HTTP_CONTEXT_H
#define CUBE_NET_LIGHTNET_HTTP_CONTEXT_H

#include <cstdint>
#include <memory>
#include <map>
#include <functional>

#include "include/cubenet/lightnet/cube_http_request.h"
#include "include/cubenet/lightnet/cube_http_response.h"

namespace cubenet {

namespace lightnet {

class HttpSession;
using HttpSessionWPtr = std::weak_ptr<HttpSession>;
using HttpSessionPtr = std::shared_ptr<HttpSession>;
class WsSession;
using WsSessionWPtr = std::weak_ptr<WsSession>;
using WsSessionPtr = std::shared_ptr<WsSession>;

/// @brief Session type enumeration
enum class SessionType : uint8_t {
    kUnknown = 0,   ///< Unknown session type
    kHttp = 1,      ///< HTTP session type
    kWebSocket = 2  ///< WebSocket session type
};

class LightContext {
  public:
    LightContext(const LightContext&) = delete;
    LightContext& operator=(const LightContext&) = delete;
    virtual ~LightContext() = default;

    virtual bool IsSessionValid() const = 0;

  public:
    SessionType session_type_ = SessionType::kHttp;
    uint64_t trace_id_ = 0;
    // The current arrival timestamp of the RPC request (for network requests), used for debugging and metric statistics
    uint64_t request_timestamp_ = 0;
    // The platform layer handles the start time stamp, and it is used for debugging and metric statistics.
    uint64_t start_timestamp_ = 0;
    // The platform layer handles the completion timestamps, and they are used for debugging and metric statistics.
    uint64_t end_timestamp_ = 0;
    std::string session_id_;
    // Allow the upper layer to set its own data
    void* user_data_{nullptr};

  protected:
    LightContext() = default;
};

using LightContextPtr = std::shared_ptr<LightContext>;

class HttpLightContext : public LightContext {
  public:
    HttpLightContext(const HttpSessionPtr& session, const CubeHttpRequestPtr& req);
    virtual ~HttpLightContext() = default;

    CubeHttpRequest& Req() {
        return *request_;
    }

    const CubeHttpRequest& Req() const {
        return *request_;
    }

    CubeHttpResponse& Resp() {
        return *response_;
    }

    const CubeHttpResponse& Resp() const {
        return *response_;
    }

    bool IsSessionValid() const override {
        return !session_weak_.expired();
    }

    virtual void WriteResponse();
    virtual void WriteChunk(std::string_view data, bool is_last = false);

    virtual void CloseConnection();

  private:
    CubeHttpRequestPtr request_;
    CubeHttpResponsePtr response_;
    HttpSessionWPtr session_weak_;
};

using HttpLightContextPtr = std::shared_ptr<HttpLightContext>;

class WsLightContext : public LightContext {
  public:
    explicit WsLightContext(const WsSessionWPtr& session);
    virtual ~WsLightContext() = default;

    bool IsSessionValid() const override {
        return !session_weak_.expired();
    }

    virtual void SendText(std::string_view text);
    virtual void SendBinary(std::string_view binary);
    virtual void Ping(std::string_view payload = "");

    virtual void CloseConnection(uint16_t code = 1000, const std::string& reason = "");

  public:
    std::string current_message_;
    bool is_text_ = true;
    bool is_final_ = true;

  private:
    WsSessionWPtr session_weak_;
};

using WsLightContextPtr = std::shared_ptr<WsLightContext>;

// HTTP handler
using HttpOpenHandler = std::function<void(std::shared_ptr<HttpLightContext>)>;
using HttpMessageHandler = std::function<void(std::shared_ptr<HttpLightContext>)>;
using HttpCloseHandler = std::function<void(std::shared_ptr<HttpLightContext>)>;

using WsOpenHandler = std::function<void(std::shared_ptr<WsLightContext>)>;
using WsMessageHandler = std::function<void(std::shared_ptr<WsLightContext>)>;
using WsCloseHandler = std::function<void(std::shared_ptr<WsLightContext>, uint16_t code, std::string_view reason)>;

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_HTTP_CONTEXT_H
