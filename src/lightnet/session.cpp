// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/session.h"

#include "include/cubenet/utils/utils.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/metrics/metrics.h"
#include "pamir/cetina/cetina.h"

namespace cubenet {

namespace lightnet {

Session::Session(uint64_t id, lightnet::EventLoop* event_loop, lightnet::SessionBaseManager* session_manager)
        : id_(id), session_manager_(session_manager), event_loop_(event_loop) {
    UpdateLastActiveTime();

    session_create_counter_.fetch_add(1);
    CUBE_LOG_INFO("construct session_create_counter_=%llu session_delete_counter_=%llu diff=%llu",
                  session_create_counter_.load(),
                  session_delete_counter_.load(),
                  session_create_counter_.load() - session_delete_counter_.load());

    {  // metrics
        CETINA_COUNTER_INC(K_CUBENET_LIGHTNET_SESSION_CREATE_NUM);
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_SESSION_EXIST_NUM,
                         session_create_counter_.load() - session_delete_counter_.load());
    }
}

Session::~Session() {
    session_delete_counter_.fetch_add(1);
    CUBE_LOG_INFO("distruct session_create_counter_=%llu session_delete_counter_=%llu diff=%llu",
                  session_create_counter_.load(),
                  session_delete_counter_.load(),
                  session_create_counter_.load() - session_delete_counter_.load());

    {  // metrics
        CETINA_COUNTER_INC(K_CUBENET_LIGHTNET_SESSION_DELETE_NUM);
        CETINA_GAUGE_SET(K_CUBENET_LIGHTNET_SESSION_EXIST_NUM,
                         session_create_counter_.load() - session_delete_counter_.load());
    }
}

bool Session::IsIdleTimeOut(uint64_t now) const {
    return now - last_active_time_ >= idle_timeout_;
}

uint64_t Session::LastActiveTime() const {
    return last_active_time_;
}

void Session::UpdateLastActiveTime() {
    last_active_time_ = GetCurrentTimestamp();
}

}  // namespace lightnet

}  // namespace cubenet
