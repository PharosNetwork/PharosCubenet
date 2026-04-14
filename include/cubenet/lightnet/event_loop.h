// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_EVENT_LOOP_H_
#define CUBE_NET_LIGHTNET_EVENT_LOOP_H_

#include <memory>
#include <string>
#include <functional>

#include "include/cubenet/lightnet/namespace_aliases.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {

namespace lightnet {

class EventLoop {
  public:
    EventLoop() : keep_run_work_(std::make_unique<IOCtx::work>(io_ctx_)) {}

    ~EventLoop() = default;

    void Run(const std::string& name) {
        try {
            CUBE_LOG_INFO("event_loop start. name = %s", name.c_str());
            io_ctx_.run();
            CUBE_LOG_INFO("event_loop finish. name = %s", name.c_str());
        } catch (const boost::system::system_error& exception) {
            CUBE_LOG_ERROR("event_loop finish with boost system error. name = %s, code = %d, message = %s",
                           name.c_str(),
                           exception.code().value(),
                           exception.what());
        } catch (const std::exception& exception) {
            CUBE_LOG_ERROR("event_loop finish with std exception. name = %s, type = %s, message = %s",
                           name.c_str(),
                           typeid(exception).name(),
                           exception.what());
        } catch (...) {
            CUBE_LOG_ERROR("event_loop finish with unknown exception. name = %s", name.c_str());
        }
    }

    inline void Stop() {
        io_ctx_.stop();
    }

    template <typename TaskType>
    inline void PostTask(TaskType&& task) {
        io_ctx_.post(std::forward<TaskType>(task));
    }

    inline IOCtx& GetIOCtx() {
        return io_ctx_;
    }

  private:
    IOCtx io_ctx_;
    std::unique_ptr<IOCtx::work> keep_run_work_;
};

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_EVENT_LOOP_H_
