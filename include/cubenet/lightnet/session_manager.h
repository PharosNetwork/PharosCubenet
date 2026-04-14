// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_SESSION_MANAGER_H_
#define CUBE_NET_LIGHTNET_SESSION_MANAGER_H_

#include <thread>
#include <vector>
#include <string>
#include <memory>

#include "include/cubenet/lightnet/http_session.h"
#include "include/cubenet/lightnet/session_base_manager.h"
#include "include/cubenet/lightnet/event_loop.h"
#include "include/cubenet/lightnet/light_context.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/lightnet/light_admin.h"

namespace cubenet {

namespace lightnet {

typedef struct SessionManagerCoreData {
    SessionManagerCoreData() = default;
    ~SessionManagerCoreData() = default;

    std::thread event_loop_thread;
    uint32_t session_alloc_id{0};
    std::atomic<int32_t> session_count{0};
    lightnet::EventLoop event_loop;
    std::map<uint64_t, std::shared_ptr<lightnet::Session>> session_map;
} SessionManagerCoreData;

/*
 *  sub_reactor
 */
class SessionManager : public SessionBaseManager {
  public:
    SessionManager(const LightNetOptions& lightnet_options, const LightAdminImplPtr& light_admin);
    ~SessionManager() = default;

    bool RegisterHttpOpenHandler(HttpOpenHandler handler) override;
    bool RegisterHttpMessageHandler(HttpMessageHandler handler) override;
    bool RegisterHttpCloseHandler(HttpCloseHandler handler) override;

    bool RegisterWsOpenHandler(WsOpenHandler handler) override;
    bool RegisterWsMessageHandler(WsMessageHandler handler) override;
    bool RegisterWsCloseHandler(WsCloseHandler handler) override;

    bool Start();
    bool Stop();

    std::shared_ptr<lightnet::Socket> CreateSocket(uint32_t io_thread_index) override;
    // called in the main_reactor thread
    bool AddSession(std::shared_ptr<lightnet::Socket> socket,
                    lightnet::ProtocolType protocol_type,
                    uint64_t idle_timeout,
                    NetworkType session_type,
                    bool is_for_inner_debug,
                    uint32_t io_thread_index) override;
    // called in the sub_reactor thread
    bool DelSession(uint64_t id) override;

    void DispatchRequest(lightnet::HttpSessionPtr http_session, const HttpLightContextPtr& http_light_context) override;
    void DispatchRequest(lightnet::WsSessionPtr ws_session, const WsLightContextPtr& ws_light_context) override;

    inline uint32_t GetIoThreadCount() const override {
        return io_thread_count_;
    }

  private:
    uint32_t GetSessionCount() const;
    uint64_t GenSessionId(int32_t io_thread_index);
    int32_t GetIoThreadIndexBySessionId(uint64_t session_id);
    std::shared_ptr<lightnet::Session> CreateSession(uint64_t session_id,
                                                     std::shared_ptr<lightnet::Socket> socket,
                                                     lightnet::ProtocolType protocol_type,
                                                     NetworkType session_type,
                                                     bool is_for_inner_debug,
                                                     lightnet::EventLoop* event_loop);
    bool DispatchAdminRequest(lightnet::HttpSessionPtr http_session, const HttpLightContextPtr& http_light_context);

  private:
    LightNetOptions lightnet_options_;
    uint32_t io_thread_count_{0};
    uint32_t max_session_count_{0};
    bool enable_http_long_connection_{false};
    std::vector<std::unique_ptr<SessionManagerCoreData>> core_datas_;
    HttpOpenHandler http_open_handler_;
    HttpMessageHandler http_message_handler_;
    HttpCloseHandler http_close_handler_;
    WsOpenHandler ws_open_handler_;
    WsMessageHandler ws_message_handler_;
    WsCloseHandler ws_close_handler_;
    std::shared_ptr<IoCtxThreadGroup> worker_thread_group_;
    LightAdminImplPtr light_admin_;
};

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_SESSION_MANAGER_H_
