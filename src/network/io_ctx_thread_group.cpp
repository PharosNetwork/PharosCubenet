// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/io_ctx_thread_group.h"

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"

using namespace cubenet;   // NOLINT

namespace {
const std::size_t kMaxThreadCnt = 64;
}  // namespace

IoCtxThreadGroup::IoCtxThreadGroup() : thread_cnt_(0), rb_num_(0), fail_thread_cnt_(0) {}

IoCtxThreadGroup::~IoCtxThreadGroup() {
    io_contexts_.clear();
    threads_.clear();
}

bool IoCtxThreadGroup::Initialize(const std::string &thread_name_prefix, std::size_t thread_cnt) {
    if (thread_cnt > kMaxThreadCnt) {
        CUBE_LOG_ERROR("count of %s threads oversize: %lu", thread_name_prefix.c_str(), thread_cnt);
        return false;
    }
    thread_name_prefix_ = thread_name_prefix;
    thread_cnt_ = thread_cnt;

    for (std::size_t i = 0; i < thread_cnt_; ++i) {
        io_contexts_.push_back(std::make_shared<IoContextWrapper>());
    }
    return true;
}

uint32_t IoCtxThreadGroup::GetThreadCount() const {
    return static_cast<uint32_t>(thread_cnt_);
}

bool IoCtxThreadGroup::Startup() {
    try {
        for (std::size_t i = 0; i < io_contexts_.size(); ++i) {
            threads_.emplace_back(new std::thread([&, i, this]() {
                std::string thread_name =
                    thread_name_prefix_ + std::string("_") + std::to_string(i);
                if (!SetCurrentThreadName(thread_name.c_str())) {
                    CUBE_LOG_ERROR("set thread name(%s) failed.", thread_name.c_str());
                }

                try {
                    io_contexts_[i]->get_io_ctx()->run();
                    CUBE_LOG_INFO("thread exit: (%s).", thread_name.c_str());
                } catch (boost::system::system_error &e) {
                    CUBE_LOG_ERROR("IoCtxThreadGroup %s catch exception:%s, io_context run failed",
                                   thread_name.c_str(), e.what());
                    ++this->fail_thread_cnt_;
                }
            }));
        }

        return io_contexts_.size() > fail_thread_cnt_.load();
    } catch (const std::exception &e) {
        CUBE_LOG_ERROR("IoCtxThreadGroup startup failed: %s", e.what());
        return false;
    }
}

bool IoCtxThreadGroup::Shutdown() {
    for (auto &ctx : io_contexts_) {
        ctx->Stop();
    }
    for (auto &thrd : threads_) {
        try {
            thrd->join();
        } catch (std::system_error &e) {
            CUBE_LOG_ERROR("thread group shutdown error: code=%d, msg=%s.", e.code().value(), e.what());
        }
    }

    return true;
}

std::shared_ptr<boost::asio::io_context> IoCtxThreadGroup::GetIoContext() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (fail_thread_cnt_ == thread_cnt_) {
        CUBE_LOG_ERROR("get io_context failed, failed threads:%u", fail_thread_cnt_.load());
        return nullptr;
    }

    auto &ctx = io_contexts_[rb_num_++];
    if (rb_num_ >= thread_cnt_) {
        rb_num_ = 0;
    }
    return ctx->get_io_ctx();
}


std::shared_ptr<IoContextWrapper> IoCtxThreadGroup::GetIoContextWrapper() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (fail_thread_cnt_ == thread_cnt_) {
        CUBE_LOG_ERROR("get io_context_wrapper failed, failed threads:%u", fail_thread_cnt_.load());
        return nullptr;
    }

    auto &ctx = io_contexts_[rb_num_++];
    if (rb_num_ >= thread_cnt_) {
        rb_num_ = 0;
    }

    return ctx;
}

std::vector<std::shared_ptr<IoContextWrapper>> IoCtxThreadGroup::GetAllIoContextWrapper() {
    std::lock_guard<std::mutex> lock(mutex_);
    return io_contexts_;
}
