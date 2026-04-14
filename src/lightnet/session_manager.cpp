// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/session_manager.h"

#include "include/cubenet/lightnet/http_session.h"
#include "include/cubenet/lightnet/ws_session.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/countdown.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/metrics/metrics.h"
#include "pamir/cetina/cetina.h"

constexpr int32_t kInt32BitCount = 32;

namespace cubenet {

namespace lightnet {

SessionManager::SessionManager(const LightNetOptions& lightnet_options, const LightAdminImplPtr& light_admin)
        : lightnet_options_(lightnet_options), light_admin_(light_admin) {}

bool SessionManager::RegisterHttpOpenHandler(HttpOpenHandler handler) {
    if (!http_open_handler_) {
        http_open_handler_ = handler;
        CUBE_LOG_INFO("RegisterHttpOpenHandler ok");
        return true;
    }

    CUBE_LOG_ERROR("RegisterHttpOpenHandler ignore, already registered");
    return false;
}

bool SessionManager::RegisterHttpMessageHandler(HttpMessageHandler handler) {
    if (!http_message_handler_) {
        http_message_handler_ = handler;
        CUBE_LOG_INFO("RegisterHttpMessageHandler ok");
        return true;
    }

    CUBE_LOG_ERROR("RegisterHttpMessageHandler ignore, already registered");
    return false;
}

bool SessionManager::RegisterHttpCloseHandler(HttpCloseHandler handler) {
    if (!http_close_handler_) {
        http_close_handler_ = handler;
        CUBE_LOG_INFO("RegisterHttpCloseHandler ok");
        return true;
    }

    CUBE_LOG_ERROR("RegisterHttpCloseHandler ignore, already registered");
    return false;
}

bool SessionManager::RegisterWsOpenHandler(WsOpenHandler handler) {
    if (!ws_open_handler_) {
        ws_open_handler_ = handler;
        CUBE_LOG_INFO("RegisterWsOpenHandler ok");
        return true;
    }

    CUBE_LOG_ERROR("RegisterWsOpenHandler ignore, already registered");
    return false;
}

bool SessionManager::RegisterWsMessageHandler(WsMessageHandler handler) {
    if (!ws_message_handler_) {
        ws_message_handler_ = handler;
        CUBE_LOG_INFO("RegisterWsMessageHandler ok");
        return true;
    }

    CUBE_LOG_ERROR("RegisterWsMessageHandler ignore, already registered");
    return false;
}

bool SessionManager::RegisterWsCloseHandler(WsCloseHandler handler) {
    if (!ws_close_handler_) {
        ws_close_handler_ = handler;
        CUBE_LOG_INFO("RegisterWsCloseHandler ok");
        return true;
    }

    CUBE_LOG_ERROR("RegisterWsCloseHandler ignore, already registered");
    return false;
}

bool SessionManager::Start() {
    auto worker_thread_cnt = lightnet_options_.worker_thread_cnt_;
    if (worker_thread_cnt > 0) {
        worker_thread_group_ = std::make_shared<IoCtxThreadGroup>();
        if (!worker_thread_group_->Initialize("cube_ln_wkr", worker_thread_cnt)) {
            CUBE_LOG_ERROR("SessionManager initialize failed as thread group init failed.");
            return false;
        }
        if (!worker_thread_group_->Startup()) {
            CUBE_LOG_ERROR("SessionManager initialize failed as thread group start failed.");
            return false;
        }
    } else {
        // do not use worker thread group
        worker_thread_group_ = nullptr;
    }

    CUBE_LOG_INFO("begin create %u session manager io thread", io_thread_count_);
    io_thread_count_ = lightnet_options_.handler_thread_cnt_;
    max_session_count_ = lightnet_options_.max_session_count_;
    enable_http_long_connection_ = lightnet_options_.keepalive_timeout_ > 0 ? true : false;

    // Step 1: Create all core data structures first
    for (uint32_t index = 0; index < io_thread_count_; index++) {
        auto core_data = std::make_unique<SessionManagerCoreData>();
        core_datas_.emplace_back(std::move(core_data));
    }

    // Step 2: Start all threads after all core data is ready
    DynamicCountDownLatch cd(io_thread_count_);
    for (uint32_t index = 0; index < io_thread_count_; index++) {
        core_datas_[index]->event_loop_thread = std::thread([this, index, &cd]() {
            std::string thread_name = "cube_ln_wkr_" + std::to_string(index);
            SetCurrentThreadName(thread_name.c_str());
            core_datas_[index]->event_loop.PostTask([&cd] {
                cd.CountDown();
            });
            core_datas_[index]->event_loop.Run(thread_name);
        });
    }
    cd.Wait();

    CUBE_LOG_INFO("finish create %u session manager io thread", io_thread_count_);
    return true;
}

bool SessionManager::Stop() {
    CUBE_LOG_INFO("SessionManager stop begin");
    // 1. stop event loop first
    for (uint32_t index = 0; index < io_thread_count_; index++) {
        core_datas_[index]->event_loop.Stop();
    }
    // 2. join threads after event loop stopped
    for (uint32_t index = 0; index < io_thread_count_; index++) {
        core_datas_[index]->event_loop_thread.join();
    }

    if (worker_thread_group_) {
        worker_thread_group_->Shutdown();
    }
    CUBE_LOG_INFO("SessionManager stop end");
    return true;
}

uint32_t SessionManager::GetSessionCount() const {
    uint32_t session_count = 0;
    for (uint32_t i = 0; i < io_thread_count_; i++) {
        session_count += core_datas_[i]->session_count.load();
    }
    return session_count;
}

uint64_t SessionManager::GenSessionId(int32_t io_thread_index) {
    // session_id gen rule : io_thread_index << 32 | alloc_id
    uint64_t session_id = io_thread_index;
    uint32_t alloc_id = core_datas_[io_thread_index]->session_alloc_id;
    session_id <<= kInt32BitCount;
    session_id += alloc_id;
    core_datas_[io_thread_index]->session_alloc_id++;
    return session_id;
}

int32_t SessionManager::GetIoThreadIndexBySessionId(uint64_t session_id) {
    session_id = session_id >> kInt32BitCount;
    int32_t io_thread_index = static_cast<int32_t>(session_id);
    // int32_t core_datas_size = static_cast<int32_t>(core_datas_.size());
    return io_thread_index;
}

std::shared_ptr<lightnet::Session> SessionManager::CreateSession(uint64_t session_id,
                                                                 std::shared_ptr<lightnet::Socket> socket,
                                                                 lightnet::ProtocolType protocol_type,
                                                                 NetworkType session_type,
                                                                 bool is_for_inner_debug,
                                                                 lightnet::EventLoop* event_loop) {
    if (session_type == NetworkType::kHTTP) {
        return std::make_shared<lightnet::HttpSession>(session_id,
                                                       socket,
                                                       protocol_type,
                                                       enable_http_long_connection_,
                                                       is_for_inner_debug,
                                                       event_loop,
                                                       this);
    } else if (session_type == NetworkType::kWEBSOCKET) {
        return std::make_shared<lightnet::WsSession>(session_id, socket, protocol_type, event_loop, this);
    }

    CUBE_LOG_ERROR("CreateSession failed, invalid session_type:%u", (uint32_t)session_type);
    return nullptr;
}

std::shared_ptr<lightnet::Socket> SessionManager::CreateSocket(uint32_t io_thread_index) {
    return std::make_shared<lightnet::Socket>(core_datas_[io_thread_index]->event_loop.GetIOCtx());
}

bool SessionManager::AddSession(std::shared_ptr<lightnet::Socket> socket,
                                lightnet::ProtocolType protocol_type,
                                uint64_t idle_timeout,
                                NetworkType session_type,
                                bool is_for_inner_debug,
                                uint32_t io_thread_index) {
    uint32_t session_count = GetSessionCount();
    if (max_session_count_ > 0 && session_count >= max_session_count_) {
        CUBE_LOG_WARN("current session_count=%u, reach the max_session_count=%u", session_count, max_session_count_);
        return false;
    }

    // dispatch client fd to io_thread
    core_datas_[io_thread_index]->event_loop.PostTask(
        [this, socket, protocol_type, io_thread_index, idle_timeout, session_type, is_for_inner_debug]() {
            uint64_t session_id = GenSessionId(io_thread_index);
            auto session = CreateSession(session_id,
                                         socket,
                                         protocol_type,
                                         session_type,
                                         is_for_inner_debug,
                                         &(core_datas_[io_thread_index]->event_loop));
            if (!session) {
                CUBE_LOG_ERROR("AddSession failed, because CreateSession failed");
                return false;
            }

            std::map<uint64_t, std::shared_ptr<lightnet::Session>>& session_map =
                core_datas_[io_thread_index]->session_map;
            session_map.insert({session_id, session});
            CUBE_LOG_INFO("AddSession ok, session_id:%llu, session_map size:%zu", session_id, session_map.size());
            // METRICS_GAUGE_INC(session_cnt);
            // start request deal.
            session->Run(idle_timeout);
            return true;
        });
    core_datas_[io_thread_index]->session_count.fetch_add(1);

    return true;
}

bool SessionManager::DelSession(uint64_t id) {
    // session_id gen rule : io_thread_index << 32 | alloc_id
    uint32_t io_thread_index = id >> kInt32BitCount;

    std::map<uint64_t, std::shared_ptr<lightnet::Session>>& session_map = core_datas_[io_thread_index]->session_map;
    auto iter = session_map.find(id);
    if (iter != session_map.end()) {
        session_map.erase(id);
        core_datas_[io_thread_index]->session_count.fetch_sub(1);
        // METRICS_GAUGE_DEC(session_cnt, 1);
        return true;
    }

    return false;
}

void SessionManager::DispatchRequest(lightnet::HttpSessionPtr http_session,
                                     const HttpLightContextPtr& http_light_context) {
    if (!http_message_handler_) {
        CUBE_LOG_ERROR("http_message_handler invalid, abort call");
        return;
    }

    uint32_t read_size = http_light_context->Req().BodySize();
    if (!worker_thread_group_) {
        CUBE_LOG_DEBUG("call http_message_handler");
        if (!DispatchAdminRequest(http_session, http_light_context)) {
            http_message_handler_(http_light_context);
        }

        {
            http_session->total_read_memory_ -= static_cast<uint64_t>(read_size);
            http_session->total_memory_ -= static_cast<uint64_t>(read_size);
            CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, http_session->total_memory_.load());
            CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_READ_MEMORY, http_session->total_read_memory_.load());
        }

        return;
    }

    auto worker_wrapper = worker_thread_group_->GetIoContextWrapper();
    worker_wrapper->IncreaseCount();

    auto label = std::make_pair("thread_id", std::string("worker_0"));
    auto task_num = worker_wrapper->GetCount();
    CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_LIGHTNET_WORKER_THREAD_TASKS_NUM, task_num, label);

    auto self(std::dynamic_pointer_cast<SessionManager>(shared_from_this()));
    worker_wrapper->get_io_ctx()->post([self, http_session, worker_wrapper, http_light_context, read_size] {
        worker_wrapper->DecreasesCount();
        auto num = worker_wrapper->GetCount();
        auto label = std::make_pair("thread_id", std::string("worker_") + getCurrentThreadId());
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_LIGHTNET_WORKER_THREAD_TASKS_NUM, num, label);
        CUBE_LOG_DEBUG("call http_message_handler");

        if (!self->DispatchAdminRequest(http_session, http_light_context)) {
            self->http_message_handler_(http_light_context);
        }

        {
            http_session->total_read_memory_ -= static_cast<uint64_t>(read_size);
            http_session->total_memory_ -= static_cast<uint64_t>(read_size);
            CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, http_session->total_memory_.load());
            CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_READ_MEMORY, http_session->total_read_memory_.load());
        }
    });
}

void SessionManager::DispatchRequest(lightnet::WsSessionPtr ws_session, const WsLightContextPtr& ws_light_context) {
    if (!ws_message_handler_) {
        CUBE_LOG_ERROR("ws_message_handler invalid, abort call");
        return;
    }

    uint32_t read_size = ws_light_context->current_message_.size();
    if (!worker_thread_group_) {
        CUBE_LOG_DEBUG("call ws_message_handler");
        ws_message_handler_(ws_light_context);

        {
            ws_session->total_read_memory_ -= static_cast<uint64_t>(read_size);
            ws_session->total_memory_ -= static_cast<uint64_t>(read_size);
            CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, ws_session->total_memory_.load());
            CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_READ_MEMORY, ws_session->total_read_memory_.load());
        }
        return;
    }

    auto worker_wrapper = worker_thread_group_->GetIoContextWrapper();
    worker_wrapper->IncreaseCount();

    auto label = std::make_pair("thread_id", std::string("worker_0"));
    auto task_num = worker_wrapper->GetCount();
    CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_LIGHTNET_WORKER_THREAD_TASKS_NUM, task_num, label);

    auto self(std::dynamic_pointer_cast<SessionManager>(shared_from_this()));
    worker_wrapper->get_io_ctx()->post([self, ws_session, worker_wrapper, ws_light_context, read_size] {
        worker_wrapper->DecreasesCount();
        auto num = worker_wrapper->GetCount();
        auto label = std::make_pair("thread_id", std::string("worker_") + getCurrentThreadId());
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_LIGHTNET_WORKER_THREAD_TASKS_NUM, num, label);
        CUBE_LOG_DEBUG("call ws_message_handler");
        self->ws_message_handler_(ws_light_context);

        {
            ws_session->total_read_memory_ -= static_cast<uint64_t>(read_size);
            ws_session->total_memory_ -= static_cast<uint64_t>(read_size);
            CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_MEMORY, ws_session->total_memory_.load());
            CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_TOTAL_READ_MEMORY, ws_session->total_read_memory_.load());
        }
    });
}

bool SessionManager::DispatchAdminRequest(lightnet::HttpSessionPtr http_session,
                                          const HttpLightContextPtr& http_light_context) {
    const auto& req = http_light_context->Req();
    std::string path = std::string(req.Path());

    if (!path.empty() && path.back() == '/') {
        path.pop_back();
    }

    if (path != DEFAULT_LIGHTNET_HTTP_ADMIN_PATH) {
        CUBE_LOG_ERROR("DispatchAdminRequest failed, real path:%s not target path:%s",
                       path.c_str(),
                       DEFAULT_LIGHTNET_HTTP_ADMIN_PATH.c_str());
        return false;
    }

    light_admin_->ProcessAdminRequest(http_light_context);
    return true;
}

}  // namespace lightnet

}  // namespace cubenet
