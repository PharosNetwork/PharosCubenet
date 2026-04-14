// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_IOCTXTHREADGROUP_H_
#define CUBE_NET_NETWORK_IOCTXTHREADGROUP_H_

#include <thread>
#include <vector>
#include <mutex>
#include <string>
#include <memory>
#include <atomic>

#include "include/cubenet/network/io_context_wrapper.h"

namespace cubenet {

class IoCtxThreadGroup {
public:
    IoCtxThreadGroup();
    ~IoCtxThreadGroup();

public:
    bool Initialize(const std::string& thread_name_prefix, std::size_t thread_cnt);
    bool Startup();
    bool Shutdown();
    std::shared_ptr<boost::asio::io_context> GetIoContext();
    std::shared_ptr<IoContextWrapper> GetIoContextWrapper();
    std::vector<std::shared_ptr<IoContextWrapper>> GetAllIoContextWrapper();
    uint32_t GetThreadCount() const;

private:
    std::string thread_name_prefix_;
    std::size_t thread_cnt_;
    std::size_t rb_num_;
    std::vector<std::shared_ptr<std::thread>> threads_;
    std::vector<std::shared_ptr<IoContextWrapper>> io_contexts_;
    std::atomic<uint32_t> fail_thread_cnt_;
    std::mutex mutex_;
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_IOCTXTHREADGROUP_H_
