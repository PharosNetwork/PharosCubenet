// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_SESSION_H_
#define CUBE_NET_LIGHTNET_SESSION_H_

#include <cstdint>
#include <memory>
#include <map>

#include "include/cubenet/lightnet/event_loop.h"

namespace cubenet {

namespace lightnet {

class SessionBaseManager;

/// @brief Base class for network sessions
/// @details Provides common session management functionality including idle timeout tracking,
///          session lifecycle management, and JSON-RPC response handling. Subclasses should
///          implement protocol-specific behavior (HTTP/WebSocket).
class Session : public std::enable_shared_from_this<Session> {
  public:
    /// @brief Construct a new Session object
    /// @param id Unique session identifier
    /// @param event_loop Event loop for async operations
    /// @param session_manager Session manager for dispatching responses
    Session(uint64_t id, lightnet::EventLoop* event_loop, lightnet::SessionBaseManager* session_manager);

    virtual ~Session();

    /// @brief Start the session with idle timeout monitoring
    /// @param idle_timeout Idle timeout in milliseconds
    /// @details Subclasses should implement protocol-specific start logic
    virtual void Run(uint64_t idle_timeout) {
        // do nothing. sub class Implementation.
    }

    /// @brief Close the session and release resources
    /// @details Subclasses should implement protocol-specific cleanup
    virtual void Close() {
        // do nothing. sub class Implementation.
    }

    /// @brief Get the session ID
    /// @return Unique session identifier
    inline uint64_t Id() const {
        return id_;
    }

    /// @brief Check if the session has timed out
    /// @param now Current timestamp in milliseconds
    /// @return true if session is idle longer than timeout, false otherwise
    bool IsIdleTimeOut(uint64_t now) const;

    /// @brief Get the last active time of the session
    /// @return Last active timestamp in milliseconds
    uint64_t LastActiveTime() const;

    /// @brief Update the last active time to current timestamp
    /// @details Should be called when session receives any activity
    void UpdateLastActiveTime();

  public:
    inline static std::atomic<uint64_t> session_create_counter_{0};
    inline static std::atomic<uint64_t> session_delete_counter_{0};

    inline static std::atomic<uint64_t> total_memory_{0};
    inline static std::atomic<uint64_t> total_write_memory_{0};
    inline static std::atomic<uint64_t> total_read_memory_{0};

  protected:
    uint64_t id_{0};                                          ///< Unique session identifier
    lightnet::SessionBaseManager* session_manager_{nullptr};  ///< Session manager for response dispatch
    lightnet::EventLoop* event_loop_{nullptr};                ///< Event loop for async operations
    uint64_t idle_timeout_{0};                                ///< Idle timeout in milliseconds
    uint64_t last_active_time_{0};                            ///< Last active timestamp in milliseconds
};

using SessionWPtr = std::weak_ptr<Session>;
using SessionPtr = std::shared_ptr<Session>;

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_SESSION_H_
