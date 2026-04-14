// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/server.h"

#include "include/cubenet/utils/countdown.h"
#include "include/cubenet/utils/utils.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {

namespace lightnet {

constexpr uint32_t kMaxAcceptThreadCount = 8;
constexpr int kMaxListenConnections = 4096;

ServerCoreData::ServerCoreData() : acceptor(std::make_unique<Acceptor>(event_loop.GetIOCtx())) {}

Server::Server(const NodeEndPoint& host_endpoint,
               const LightNetOptions& lightnet_options,
               lightnet::SessionBaseManager* session_manager) {
    server_meta_.ip_ = host_endpoint.ip_;
    server_meta_.port_ = host_endpoint.port_;
    server_meta_.session_type_ = NetworkType(host_endpoint.protocol_);
    server_meta_.idle_timeout_ = lightnet_options.idle_timeout_;

    accept_thread_count_ = lightnet_options.acceptor_thread_cnt_;
    session_manager_ = session_manager;
    is_for_inner_debug_ = host_endpoint.np_flag_ == NpFlag::kINNERDEBUG ? true : false;
    if (accept_thread_count_ > kMaxAcceptThreadCount) {
        accept_thread_count_ = kMaxAcceptThreadCount;
    }
}

void Server::Start() {
    CUBE_LOG_INFO("begin create %u accept thread, session_type=%u, is_for_inner_debug=%u",
                  accept_thread_count_,
                  (uint32_t)server_meta_.session_type_,
                  is_for_inner_debug_);

    // Step 1: Create all core data structures first
    for (uint32_t index = 0; index < accept_thread_count_; index++) {
        auto core_data = std::make_unique<ServerCoreData>();
        core_datas_.emplace_back(std::move(core_data));
    }

    // Step 2: Start all threads after all core data is ready
    DynamicCountDownLatch cd(accept_thread_count_);
    for (uint32_t index = 0; index < accept_thread_count_; index++) {
        core_datas_[index]->event_loop_thread = std::thread([this, index, &cd]() {
            std::string thread_name = "cube_lnsvr_ap_" + std::to_string(index);
            SetCurrentThreadName(thread_name.c_str());
            core_datas_[index]->event_loop.PostTask([&cd] {
                cd.CountDown();
            });
            core_datas_[index]->event_loop.Run(thread_name);
        });
    }
    cd.Wait();

    CUBE_LOG_INFO("finish create %u accept thread, session_type=%u, is_for_inner_debug=%u",
                  accept_thread_count_,
                  (uint32_t)server_meta_.session_type_,
                  is_for_inner_debug_);
}

bool Server::Listen() {
    lightnet::EndPoint end_point(boost::asio::ip::make_address(server_meta_.ip_.c_str()), server_meta_.port_);

    for (uint32_t index = 0; index < accept_thread_count_; ++index) {
        lightnet::ErrorCode error_code;
        Acceptor* acceptor = core_datas_[index]->acceptor.get();
        // open acceptor
        acceptor->open(end_point.protocol(), error_code);
        if (error_code) {
            CUBE_LOG_ERROR("failed to open acceptor, err = %s", error_code.message().c_str());
            return false;
        }

        // handle time_wait
        acceptor->set_option(boost::asio::ip::tcp::acceptor::reuse_address(true));

// reuse port, rebind TIME_WAIT socket
#ifdef SO_REUSEPORT
        int reuseport = 1;
        int ret = setsockopt(acceptor->native_handle(), SOL_SOCKET, SO_REUSEPORT, &reuseport, sizeof(reuseport));
        if (ret == -1) {
            CUBE_LOG_ERROR("failed to setsockopt acceptor SO_REUSEPORT, error:%s", strerror(ret));
            return false;
        }
#endif

        // bind to end_point
        acceptor->bind(end_point, error_code);
        if (error_code) {
            CUBE_LOG_ERROR("failed to bind end_point, err = %s", error_code.message().c_str());
            return false;
        }
        // listen
        acceptor->listen(kMaxListenConnections, error_code);
        if (error_code) {
            CUBE_LOG_ERROR("failed to listen on endpoint, err = %s", error_code.message().c_str());
            return false;
        }
        CUBE_LOG_INFO("listen %s:%u ok, ready to accept", server_meta_.ip_.c_str(), server_meta_.port_);
        // start async accept, end_point.protocol() is ip::v4 or ip::v6
        AsyncAccept(index, end_point.protocol());
    }

    return true;
}

void Server::Stop() {
    CUBE_LOG_INFO("Server stop begin");
    // 1. stop event loop first to prevent async_accept from being called after close
    for (uint32_t index = 0; index < accept_thread_count_; index++) {
        // set stop flag first
        core_datas_[index]->event_loop.Stop();
    }

    // 2. close acceptor after event loop stopped
    for (uint32_t index = 0; index < accept_thread_count_; index++) {
        core_datas_[index]->acceptor->close();
    }

    // 3. join threads
    for (uint32_t index = 0; index < accept_thread_count_; index++) {
        core_datas_[index]->event_loop_thread.join();
    }
    CUBE_LOG_INFO("Server stop end");
}

void Server::AsyncAccept(uint32_t index, lightnet::ProtocolType protocol_type) {
    lightnet::Acceptor* acceptor = core_datas_[index]->acceptor.get();
    core_datas_[index]->dispatcher_index =
        (core_datas_[index]->dispatcher_index + 1) % session_manager_->GetIoThreadCount();
    uint32_t dispatcher_index = core_datas_[index]->dispatcher_index;
    auto socket = session_manager_->CreateSocket(dispatcher_index);

    acceptor->async_accept(
        *socket,
        [this, socket, index, dispatcher_index, protocol_type](const lightnet::ErrorCode& error_code) {
            DEFER(AsyncAccept(index, protocol_type));
            if (error_code) {
                if (error_code == boost::asio::error::operation_aborted) {
                    // It indicates the connection has closed by local.
                    CUBE_LOG_ERROR("failed to accpet, error: operation_aborted, err = %s",
                                   error_code.message().c_str());
                } else if (EMFILE == error_code.value()) {
                    CUBE_LOG_WARN("failed to accpet, too many open files, err = %s", error_code.message().c_str());
                } else {
                    CUBE_LOG_ERROR("failed to accpet, err = %s", error_code.message().c_str());
                }
                return;
            }

            boost::system::error_code ec;
            auto remote_endpoint = socket->remote_endpoint(ec);
            if (ec) {
                socket->close();
                CUBE_LOG_ERROR("get remote endpoint failed, error:%d", ec.value());
            } else {
                if (SetFdCloseOnExec(socket->native_handle()) == -1) {
                    CUBE_LOG_ERROR("set close on exec error");
                }

                CUBE_LOG_INFO("accept a new connection fd:%ld from %s:%u",
                              socket->native_handle(),
                              remote_endpoint.address().to_string().c_str(),
                              remote_endpoint.port());
                // dispatch client to session_manager
                DispatchClient(dispatcher_index, socket, protocol_type);
            }
        });
}

void Server::DispatchClient(uint32_t dispatcher_index,
                            std::shared_ptr<lightnet::Socket> socket,
                            lightnet::ProtocolType protocol_type) {
    bool result = session_manager_->AddSession(socket,
                                               protocol_type,
                                               server_meta_.idle_timeout_,
                                               server_meta_.session_type_,
                                               is_for_inner_debug_,
                                               dispatcher_index);
    if (!result) {
        CUBE_LOG_WARN("AddSession failed, close socket, dispatcher_index=%u, session_type=%u",
                      dispatcher_index,
                      (uint32_t)server_meta_.session_type_);
        socket->close();
    }
}

}  // namespace lightnet

}  // namespace cubenet
