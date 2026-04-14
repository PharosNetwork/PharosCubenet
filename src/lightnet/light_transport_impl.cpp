// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/light_transport_impl.h"

#include <algorithm>
#include <set>
#include <utility>

namespace cubenet {

namespace lightnet {

LightTransportImpl::LightTransportImpl() {}

LightTransportImpl::~LightTransportImpl() {}

bool LightTransportImpl::Initialize(const NodeEndPoint& host_endpoint,
                                    const LightNetOptions& lightnet_options,
                                    lightnet::SessionManager* session_manager) {
    /*
    auto acceptor_thread_cnt = lightnet_options.acceptor_thread_cnt_;
    auto handler_thread_cnt = lightnet_options.handler_thread_cnt_;
    if (!acceptor_thread_group_->Initialize("light_acceptor", acceptor_thread_cnt)
        || !handler_thread_group_->Initialize("light_handler", handler_thread_cnt)) {
        CUBE_LOG_ERROR("LightTransportImpl initialize failed as thread group init failed.");
        return false;
    }
    */

    host_endpoint_ = host_endpoint;
    lightnet_options_ = lightnet_options;
    server_for_snet_ = std::make_shared<lightnet::Server>(host_endpoint, lightnet_options, session_manager);
    server_for_snet_->Start();
    return true;
}

bool LightTransportImpl::Run() {
    if (!server_for_snet_) {
        return false;
    }

    if (!server_for_snet_->Listen()) {
        return false;
    }
    return true;
}

void LightTransportImpl::ShutDown() {
    if (server_for_snet_) {
        server_for_snet_->Stop();
    }
}

}  // namespace lightnet

}  // namespace cubenet
