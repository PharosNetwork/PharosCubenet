// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_HTTP_SESSION_H_
#define CUBE_NET_LIGHTNET_HTTP_SESSION_H_

#include "include/cubenet/lightnet/session.h"
#include "include/cubenet/lightnet/cube_http_request.h"
#include "include/cubenet/lightnet/cube_http_response.h"
#include "include/cubenet/lightnet/light_context.h"
#include "include/cubenet/lightnet/cube_http_internal.h"
#include "include/cubenet/lightnet/light_admin.h"

namespace cubenet {

namespace lightnet {

class LightTransportImpl;

/** State Change
 * kInit -> kRead
 * kRead -> kHandle, kClose
 * kHandle -> kWrite, kClose
 * kWrite -> kRead, kClose
 */
enum class HttpSessionState : uint8_t {
    kInit = 1,
    kRead = 2,
    kHandle = 3,
    kWrite = 4,
    kClose = 5,
};

class HttpSession : public Session {
  public:
    HttpSession(uint64_t id,
                std::shared_ptr<lightnet::Socket> socket,
                lightnet::ProtocolType protocol_type,
                bool is_long_connection,
                bool is_for_inner_debug,
                lightnet::EventLoop* event_loop,
                lightnet::SessionBaseManager* session_manager);
    virtual ~HttpSession();

    void Run(uint64_t idle_timeout) override;
    void Close() override;

    inline bool IsForInnerDebug() const {
        return is_for_inner_debug_;
    }

    inline std::string StateStr(HttpSessionState state) const {
        if (HttpSessionState::kInit == state) {
            return "init";
        } else if (HttpSessionState::kRead == state) {
            return "read";
        } else if (HttpSessionState::kHandle == state) {
            return "handle";
        } else if (HttpSessionState::kWrite == state) {
            return "write";
        } else {
            return "close";
        }
    }

    std::string_view BeastHttpField2String(boost::beast::http::field field);

    void StartResponseWrite();

  protected:
    inline std::string StateStr() const {
        return StateStr(state_);
    }

    inline void SetResponse(CubeHttpResponse& resp, boost::beast::http::status status) {
        resp.Status(static_cast<unsigned>(status));
        resp.Prepare();
    }

  private:
    void OnReadRequest();
    void OnWriteResponse();
    void OnIdleTimeOutCheck();

    void HandleRequest();
    void HappenError(const std::string& func_name, const std::string& error_message);
    void StartRequestRead();
    void StartIdleCheckTimer(bool restart);
    void CheckAndStartResponseWrite();
    void UpdateState(HttpSessionState state);
    void ResetForNextRequest();

  private:
    HttpSessionState state_{lightnet::HttpSessionState::kInit};
    bool is_long_connection_{false};
    bool is_for_inner_debug_{false};
    bool idle_check_timer_enable_{false};
    std::shared_ptr<lightnet::Socket> socket_;
    std::unique_ptr<lightnet::FlatBuffer> buffer_;
    std::unique_ptr<lightnet::Timer> idle_check_timer_;
    lightnet::HttpRequestParser parser_;
    boost::asio::ip::tcp::endpoint remote_endpoint_;
    boost::asio::ip::tcp::endpoint local_endpoint_;
    HttpLightContextPtr http_light_context_;
    InternalHttpResponse internal_resp_;
};

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_HTTP_SESSION_H_
