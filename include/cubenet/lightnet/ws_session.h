// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_WS_SESSION_H_
#define CUBE_NET_LIGHTNET_WS_SESSION_H_

#include <list>
#include <memory>

#include "include/cubenet/lightnet/session.h"
#include "include/cubenet/lightnet/light_context.h"

namespace cubenet {

namespace lightnet {

/** State Change
 * kInit -> kHandshake
 * kHandshake -> kRead, kClose
 * kRead -> kRead, kWrite, kClose
 * kWrite -> kRead, kWrite, kClose
 */
enum class WsSessionState : uint8_t {
    kInit = 1,
    kHandshake = 2,
    kRead = 3,
    kWrite = 4,
    kClose = 5,
};

class WsSession : public Session {
  public:
    WsSession(uint64_t id,
              std::shared_ptr<lightnet::Socket> socket,
              lightnet::ProtocolType protocol_type,
              lightnet::EventLoop* event_loop,
              lightnet::SessionBaseManager* session_manager);

    ~WsSession();

    void Run(uint64_t idle_timeout) override;
    void Close() override;
    void SendMessage(std::string_view response_message);

  private:
    void OnReadMessage();
    bool OnWriteMessage(size_t length, std::string& error_message);
    void OnIdleTimeOutCheck();
    inline std::string StateStr() const;
    inline std::string StateStr(WsSessionState state) const;

    void HandleMessage();
    void HappenError(const std::string& func_name, const std::string& error_message);
    void StartHandshake();
    void StartIdleCheckTimer(bool restart);
    void StartMessageRead();
    void StartMessageWrite();
    /// @brief Send a message through WebSocket
    /// @param response_message The message to send (moved)
    /// @warning This function must only be called from the IO thread.
    ///          Thread safety is guaranteed by the call chain that always
    ///          posts tasks to the IO thread via event_loop.PostTask().
    void UpdateState(WsSessionState state);

  private:
    WsSessionState state_{WsSessionState::kInit};
    bool idle_check_timer_enable_{false};
    std::unique_ptr<lightnet::FlatBuffer> read_buffer_;
    bool is_text_{false};
    bool is_final_{false};
    std::unique_ptr<lightnet::WsStream> ws_stream_;
    std::unique_ptr<lightnet::Timer> idle_check_timer_;
    std::list<std::string> write_messages_;
    WsLightContextPtr ws_light_context_;
};

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_WS_SESSION_H_
