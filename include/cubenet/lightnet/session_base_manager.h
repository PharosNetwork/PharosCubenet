// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_SESSION_BASE_MANAGER_H_
#define CUBE_NET_LIGHTNET_SESSION_BASE_MANAGER_H_

#include "include/cubenet/lightnet/http_session.h"
#include "include/cubenet/lightnet/ws_session.h"
#include "include/cubenet/lightnet/light_context.h"
#include "include/cubenet/utils/p2p_utils_struct.h"

namespace cubenet {

namespace lightnet {

/// @brief Session manager interface for managing network sessions
class SessionBaseManager : public std::enable_shared_from_this<SessionBaseManager> {
  public:
    virtual ~SessionBaseManager() = default;

    virtual bool RegisterHttpOpenHandler(HttpOpenHandler handler) = 0;
    virtual bool RegisterHttpMessageHandler(HttpMessageHandler handler) = 0;
    virtual bool RegisterHttpCloseHandler(HttpCloseHandler handler) = 0;

    virtual bool RegisterWsOpenHandler(WsOpenHandler handler) = 0;
    virtual bool RegisterWsMessageHandler(WsMessageHandler handler) = 0;
    virtual bool RegisterWsCloseHandler(WsCloseHandler handler) = 0;

    /// @brief Create a socket for the specified IO thread
    /// @param io_thread_index Index of the IO thread
    /// @return Shared pointer to the created socket
    virtual std::shared_ptr<lightnet::Socket> CreateSocket(uint32_t io_thread_index) = 0;

    /// @brief Add a new session to the manager
    /// @param socket Socket for the session
    /// @param protocol_type Network protocol type (IPv4/IPv6)
    /// @param idle_time_out_ms Idle timeout in milliseconds
    /// @param session_type Session type (HTTP/WebSocket)
    /// @param is_for_inner_debug Whether this is for inner debugging
    /// @param io_thread_index Index of the IO thread
    /// @return true if session added successfully, false otherwise
    virtual bool AddSession(std::shared_ptr<lightnet::Socket> socket,
                            lightnet::ProtocolType protocol_type,
                            uint64_t idle_time_out_ms,
                            NetworkType session_type,
                            bool is_for_inner_debug,
                            uint32_t io_thread_index) = 0;

    /// @brief Delete a session by ID
    /// @param id Session ID to delete
    /// @return true if session was found and deleted, false otherwise
    virtual bool DelSession(uint64_t id) = 0;

    /// @brief Get the number of IO threads
    /// @return Number of IO threads
    virtual uint32_t GetIoThreadCount() const = 0;

    /// @brief Dispatch a JSON-RPC request from HTTP session
    /// @param http_session HTTP session that received the request
    /// @param request JSON-RPC request to dispatch
    virtual void DispatchRequest(lightnet::HttpSessionPtr http_session,
                                 const HttpLightContextPtr& http_light_context) = 0;

    /// @brief Dispatch a JSON-RPC request from WebSocket session
    /// @param ws_session WebSocket session that received the request
    /// @param request JSON-RPC request to dispatch
    virtual void DispatchRequest(lightnet::WsSessionPtr ws_session, const WsLightContextPtr& ws_light_context) = 0;
};

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_SESSION_BASE_MANAGER_H_
