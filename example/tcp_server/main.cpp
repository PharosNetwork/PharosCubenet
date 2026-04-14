// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include "example/tcp_server/test_utils.h"
#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/transport/transport_impl.h"
#include "include/cubenet/utils/enable_shared_from_base.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/utils.h"

using namespace boost;
namespace po = boost::program_options;
namespace bfs = boost::filesystem;

enum TestModeEnum { Invalid = 0, Manual, BandwithSync, BandwithAsync, Rtt };

static std::string bandwidth_async_prefix = "bandwidth_async:";

namespace cubenet {

asio::io_context::work make_work_guard(asio::io_context& context) {
    return asio::io_context::work(context);
}

struct stats {
public:
    stats() {}

    stats& operator=(const stats& st) {
        if (this == &st) {
            return *this;
        }
        total_recv_packet_ = st.total_recv_packet_.load();
        total_recv_bytes_ = st.total_recv_bytes_.load();
        total_send_packet_ = st.total_send_packet_.load();
        total_send_bytes_ = st.total_send_bytes_.load();
        total_error_ = st.total_error_.load();
        return *this;
    }

    void PrintAndUpdate(const stats& new_st, uint32_t time_step) {
        // recv MB/s
        auto step_recv_bytes = new_st.total_recv_bytes_ - total_recv_bytes_;
        auto rate_recv_bytes =
            static_cast<double>(step_recv_bytes) / 1024.0 / 1024.0 / time_step;  // MB/s

        // recv P/s
        auto step_recv_packet = new_st.total_recv_packet_ - total_recv_packet_;
        auto rate_recv_packet = static_cast<double>(step_recv_packet) / time_step;  // P/s

        // send MB/s
        auto step_send_bytes = new_st.total_send_bytes_ - total_send_bytes_;
        auto rate_send_bytes =
            static_cast<double>(step_send_bytes) / 1024.0 / 1024.0 / time_step;  // MB/s

        // send P/s
        auto step_send_packet = new_st.total_send_packet_ - total_send_packet_;
        auto rate_send_packet = static_cast<double>(step_send_packet) / time_step;  // P/s

        std::cout << "recv: " << rate_recv_bytes << " MB/s" << std::endl;
        std::cout << "recv: " << rate_recv_packet << " P/s" << std::endl;
        std::cout << "send: " << rate_send_bytes << " MB/s" << std::endl;
        std::cout << "send: " << rate_send_packet << " P/s" << std::endl;
        std::cout << "error: " << total_error_ << std::endl;
        std::cout << "############################" << std::endl;

        // update this old st
        total_recv_bytes_ = new_st.total_recv_bytes_.load();
        total_recv_packet_ = new_st.total_recv_packet_.load();
        total_send_bytes_ = new_st.total_send_bytes_.load();
        total_send_packet_ = new_st.total_send_packet_.load();
        total_error_ = new_st.total_error_.load();
    }

    std::atomic<uint32_t> total_recv_packet_{0};
    std::atomic<uint64_t> total_recv_bytes_{0};
    std::atomic<uint32_t> total_send_packet_{0};
    std::atomic<uint64_t> total_send_bytes_{0};
    std::atomic<uint32_t> total_error_{0};
};
using DemoHandler =
    std::function<void(std::shared_ptr<DeliverSession> session, const Packet& packet)>;

class DemoMessageHandlerManager : public MessageHandlerManager {
public:
    void RegisterDemoHandler(DemoHandler h) { h_ = h; }

public:
    void HandleMessage(const std::shared_ptr<DeliverSession>& session, const Packet& packet) override {
        if (h_) {
            h_(session, packet);
        }
    }

private:
    DemoHandler h_;
};

class DemoNode : public enable_shared_from_base {
public:
    DemoNode(const std::string& host, uint16_t port, uint32_t thread_num, NetworkType protocol)
        : host_(host), port_(port), thread_num_(thread_num), protocol_(protocol) {}

public:
    void HandleMessage(const std::shared_ptr<DeliverSession>& session, const Packet& packet) {
        // std::cout << "on message: recv packet size " << packet.body_->size() << std::endl;
        if (packet.body_->size() > bandwidth_async_prefix.size()) {
            bool bandwidth_async_flag = true;
            for (uint32_t i = 0; i < bandwidth_async_prefix.size(); ++i) {
                if (packet.body_->at(i) != bandwidth_async_prefix[i]) {
                    bandwidth_async_flag = false;
                    break;
                }
            }
            if (bandwidth_async_flag) {
                // do not pong back
                mystat_.total_recv_bytes_ += packet.body_->size();
                mystat_.total_recv_packet_ += 1;
                return;
            }
        }

        mystat_.total_recv_bytes_ += packet.body_->size();
        mystat_.total_recv_packet_ += 1;

        // pop back
        if (0 == session->WriteMessage(packet.body_, packet.cmdid_)) {
            mystat_.total_send_bytes_ += packet.body_->size();
            mystat_.total_send_packet_ += 1;
        }
    }

    void Init() {
        demo_thread_group_ = std::make_shared<IoCtxThreadGroup>();
        demo_thread_group_->Initialize("demo_timer", 1);
        demo_thread_group_->Startup();

        service_ = demo_thread_group_->GetIoContext();
        timer_.reset(new Timer(*service_));
    }

    void TimerCount() {
        timer_->ExpiresAfter(std::chrono::seconds(5));
        auto self(shared_from_base<DemoNode>());
        timer_->AsyncWait([self, this](const boost::system::error_code& error) {
            if (error) {
                std::cout << "timer error:" << error.message() << std::endl;
                return;
            }

            self->old_mystat_.PrintAndUpdate(self->mystat_, 5);

            self->TimerCount();
        });
    }

    bool Start() {
        auto message_handler = std::make_shared<DemoMessageHandlerManager>();
        message_handler->RegisterDemoHandler(std::bind(
            &DemoNode::HandleMessage, this, std::placeholders::_1, std::placeholders::_2));

        auto listen_port = port_;
        auto global_host = std::make_shared<GlobalHost>();
        auto root_kadkey = std::make_shared<KadKey>();
        root_kadkey->xprefix_ = DefaultKadKeyPrefix;
        auto host_nid = CreateNid(listen_port);
        std::copy(host_nid.begin(), host_nid.end(), root_kadkey->nid_.nid_);
        global_host->SetKadKey(root_kadkey);

        transport_ = std::make_shared<TransportImpl>(message_handler, global_host, nullptr);
        // init transport

        auto index = port_;
        std::string protocol_str = "tcp";
        if (protocol_ == NetworkType::kTLS) {
            protocol_str = "ssl";
        } else if (protocol_ == NetworkType::kNOISETCP) {
            protocol_str = "noise_tcp";
        }
        auto p2p_root = UpdateConfig(index, host_, port_, protocol_str, thread_num_);
        std::shared_ptr<cubenet::Logger> logger = std::make_shared<cubenet::CubeLogger>();
        cubenet::LogUtil::SetLogger(logger);
        if (!transport_->Initialize(p2p_root)) {
            std::cout << "transport init failed" << std::endl;
            return false;
        }

        if (!transport_->Startup()) {
            std::cout << "transport start failed" << std::endl;
            return false;
        }

        TimerCount();
        return true;
    }

private:
    std::string host_{"0.0.0.0"};
    // all codes same with tcp_server:main.cpp except port_
    uint16_t port_{10001};
    std::shared_ptr<IoCtxThreadGroup> demo_thread_group_;
    uint32_t thread_num_{1};
    std::shared_ptr<IoContext> service_;
    std::shared_ptr<Timer> timer_;
    stats old_mystat_;
    stats mystat_;
    NetworkType protocol_;
    TransportPtr transport_{nullptr};
};

}  // namespace cubenet

int main(int argc, char* argv[]) {
    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help,h", "produce help message")(
        "local_ip,a", po::value<std::string>()->default_value("0.0.0.0"), "local ip address")(
        "local_port,p", po::value<uint16_t>()->default_value(10000), "local listen port")(
        "threadnum,t", po::value<uint32_t>()->default_value(1), "thread num")(
        "protocol", po::value<uint32_t>()->default_value(0), "tcp:0, ssl:1");

    po::variables_map vm;
    po::store(parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 0;
    }

    std::string host = vm["local_ip"].as<std::string>();
    uint16_t port = vm["local_port"].as<uint16_t>();
    uint32_t thread_num = vm["threadnum"].as<uint32_t>();
    uint32_t protocol_num = vm["protocol"].as<uint32_t>();
    cubenet::NetworkType protocol(cubenet::NetworkType::kTCP);
    switch (protocol_num) {
    case 0: {
        protocol = cubenet::NetworkType::kTCP;
        break;
    }
    case 1: {
        protocol = cubenet::NetworkType::kTLS;
        break;
    }
    case 6: {
        protocol = cubenet::NetworkType::kNOISETCP;
        break;
    }
    default: {
        exit(-1);
    }
    }

    auto smaug_handler = std::make_shared<cubenet::DemoNode>(host, port, thread_num, protocol);
    smaug_handler->Init();
    smaug_handler->Start();

    while (true) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }
}
