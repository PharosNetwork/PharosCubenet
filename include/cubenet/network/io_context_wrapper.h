// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_IOCONTEXTWRAPPER_H_
#define CUBE_NET_NETWORK_IOCONTEXTWRAPPER_H_

#include <memory>
#include <atomic>

#include <boost/asio.hpp>

namespace cubenet {

class IoContextWrapper {

public:
    IoContextWrapper() {
        io_ctx_ = std::make_shared<boost::asio::io_context>();
        io_work_ = std::unique_ptr<boost::asio::io_service::work>(new boost::asio::io_service::work(*io_ctx_));
    }

    ~IoContextWrapper() = default;

    void Stop() {
        // io_work_.reset();
        io_ctx_->stop();
    }

    std::shared_ptr<boost::asio::io_context> get_io_ctx() const {
        return io_ctx_;
    }

    void IncreaseCount() {
        ++task_count_;
    }

    void DecreasesCount() {
        --task_count_;
    }

    uint64_t GetCount() {
        auto num = task_count_.load();
        if (num > INT64_MAX) {
            return 0;
        } else {
            return num;
        }
    }

private:
    std::shared_ptr<boost::asio::io_context> io_ctx_;
    std::unique_ptr<boost::asio::io_service::work> io_work_;
    std::atomic<uint64_t> task_count_{0};
};
}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_IOCONTEXTWRAPPER_H_
