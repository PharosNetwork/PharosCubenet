// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_APPLICATION_APPLICATION_H_
#define CUBENET_INCLUDE_APPLICATION_APPLICATION_H_

#include <memory>
#include <vector>

#include <boost/asio.hpp>
#include <boost/serialization/singleton.hpp>

namespace cubenet {

class Application : public boost::serialization::singleton<Application> {
public:
    Application();
    ~Application() = default;

    bool Initialize();
    bool Startup();

    void Run();
    void Shutdown();

private:
    std::shared_ptr<boost::asio::io_context> io_context_;
    std::vector<boost::asio::executor_work_guard<boost::asio::io_context::executor_type> > work_;
};

#define App Application::get_mutable_instance()

}  // namespace cubenet

#endif // CUBENET_INCLUDE_APPLICATION_APPLICATION_H_
