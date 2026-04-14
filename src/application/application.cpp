// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/application/application.h"

#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <boost/exception/diagnostic_information.hpp>

#include "include/cubenet/log/logging.h"

namespace cubenet {

Application::Application() {
    io_context_ = std::make_shared<boost::asio::io_service>();
    work_.emplace_back(boost::asio::make_work_guard(*io_context_));
}

bool Application::Initialize() { return true; }

bool Application::Startup() {
    std::shared_ptr<boost::asio::signal_set> sigint_set(
        new boost::asio::signal_set(*io_context_, SIGINT));
    sigint_set->async_wait([sigint_set, this](const boost::system::error_code &, int) {
        CUBE_LOG_INFO("catch sigint signal, will stop and terminate...");
        io_context_->stop();
        sigint_set->cancel();
    });

    std::shared_ptr<boost::asio::signal_set> sigterm_set(
        new boost::asio::signal_set(*io_context_, SIGTERM));
    sigterm_set->async_wait([sigterm_set, this](const boost::system::error_code &, int) {
        CUBE_LOG_INFO("catch sigterm signal, will stop and terminate...");
        io_context_->stop();
        sigterm_set->cancel();
    });

    return true;
}

void Application::Run() {
    try {
        io_context_->run();
    } catch (const boost::exception &e) {
        CUBE_LOG_ERROR("failed with exception:%s", boost::diagnostic_information(e).c_str());
    }
}

void Application::Shutdown() { io_context_.reset(); }

} // end namespace cubenet
