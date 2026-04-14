// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include "example/tcp_client/test_utils.h"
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

static int TestMode = Invalid;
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

    void AddRtt(uint32_t rtt) {
        std::unique_lock<std::mutex> lock(rtt_vec_mutex_);
        rtt_vec_.push_back(rtt);
    }

    void PrintRtt() {
        std::unique_lock<std::mutex> lock(rtt_vec_mutex_);
        for (const auto& item : rtt_vec_) {
            std::cout << item << std::endl;
        }
    }

    void RttPercentCount() {
        std::unique_lock<std::mutex> lock(rtt_vec_mutex_);
        auto size = rtt_vec_.size();
        std::sort(rtt_vec_.begin(), rtt_vec_.end());
        auto min = rtt_vec_[0];
        auto max = rtt_vec_[size - 1];
        if (max < 20) {
            std::cout << "max:" << max << " too small, stop calculate percent for rtt" << std::endl;
            return;
        }

        auto x_step = max / 20;
        uint32_t j = 0;
        std::stringstream out_ss;
        out_ss << "[" << std::endl;
        uint32_t total_rtt = 0;
        for (uint32_t i = 0; i <= max; i += x_step) {
            auto x = i;
            for (; j < size; ++j) {
                total_rtt += rtt_vec_[j];
                if (rtt_vec_[j] >= x) {
                    break;
                }
            }
            auto num = j;  // not invalud j
            if (j == size - 1) {
                num += 1;
            }
            // calculate percent smaller than x
            auto y = int(float(num) / size * 100);
            if (i == max) {
                // the last
                out_ss << "    [" << x << "," << y << "]" << std::endl;
            } else {
                out_ss << "    [" << x << "," << y << "]," << std::endl;
            }
        }
        uint32_t avg_rtt = total_rtt / size;
        out_ss << "]" << std::endl;
        out_ss << "total samples:" << size << std::endl;
        out_ss << "min rtt:" << min << std::endl;
        out_ss << "max rtt:" << max << std::endl;
        out_ss << "avg rtt:" << avg_rtt << std::endl;
        std::string out_data = out_ss.str();

        std::cout << out_data << std::endl;
    }

    std::atomic<uint32_t> total_recv_packet_{0};
    std::atomic<uint64_t> total_recv_bytes_{0};
    std::atomic<uint32_t> total_send_packet_{0};
    std::atomic<uint64_t> total_send_bytes_{0};
    std::atomic<uint32_t> total_error_{0};
    std::mutex rtt_vec_mutex_;
    std::vector<uint32_t> rtt_vec_;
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
    DemoNode(const std::string& host, uint16_t port, const std::string& server_ip,
             uint16_t server_port, uint32_t thread_num, uint32_t test_msg_size,
             uint32_t session_num, NetworkType protocol)
        : host_(host),
          port_(port),
          server_ip_(server_ip),
          server_port_(server_port),
          thread_num_(thread_num),
          test_msg_size_(test_msg_size),
          session_num_(session_num),
          protocol_(protocol) {}

public:
    void HandleMessage(const std::shared_ptr<DeliverSession>& session, const Packet& packet) {
        if (TestMode == BandwithSync) {
            mystat_.total_recv_bytes_ += packet.body_->size();
            mystat_.total_recv_packet_ += 1;

            // pop back
            auto send_size = packet.body_->size();
            if (0 == session->WriteMessage(packet.body_, packet.cmdid_)) {
                mystat_.total_send_bytes_ += send_size;
                mystat_.total_send_packet_ += 1;
            }
            return;
        }

        if (TestMode == BandwithAsync) {
            mystat_.total_recv_bytes_ += packet.body_->size();
            mystat_.total_recv_packet_ += 1;
            return;
        }

        if (packet.body_->size() <= 8) {
            std::cout << "recv invalid packet" << std::endl;
            return;
        }

        // read last 8 bytes as send timestamp(us)
        auto size = packet.body_->size();
        auto data = &(packet.body_->at(0)) + size - 8;
        uint64_t send_timestamp = 0;
        for (auto i = 0; i < 8; ++i) {
            send_timestamp = send_timestamp | ((uint64_t)data[i] << (56 - (8 * i)));
        }
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        uint64_t ms_now = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        auto ms_rtt = ms_now - send_timestamp;

        std::cout << "recv pong back from server:" << packet.body_->size()
                  << " Bytes, Rtt:" << ms_rtt << "ms" << std::endl;
        if (TestMode == Rtt) {
            // for Rtt
            mystat_.AddRtt(ms_rtt);
        }

        return;
    }

    void Init() {
        demo_thread_group_ = std::make_shared<IoCtxThreadGroup>();
        demo_thread_group_->Initialize("demo_timer", 1);
        demo_thread_group_->Startup();

        service_ = demo_thread_group_->GetIoContext();
        timer_.reset(new Timer(*service_));

        server_node_info_ = std::make_shared<NodeInfo>();
        auto kadkey = std::make_shared<KadKey>();
        kadkey->xprefix_ = DefaultKadKeyPrefix;
        auto server_nid = CreateNid(server_port_);
        std::copy(server_nid.begin(), server_nid.end(), kadkey->nid_.nid_);
        server_node_info_->SetKadKey(kadkey);
        server_node_info_->SetXid(kadkey->Get());
        NodeEndPoint np{server_ip_, server_port_, protocol_, AddressType::kIPV4};
        server_node_info_->SetEndpoints({np});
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

        auto listen_port = 0;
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

        // start all sessions
        for (uint32_t i = 0; i < session_num_; ++i) {
            auto deliver = Connect(server_ip_, server_port_);
            while (true) {
                auto s = deliver->GetSession(protocol_);
                if (s && (s->IsHandshaked())) {
                    std::cout << "session " << i << " ready" << std::endl;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            }
        }

        KickOff();
        return true;
    }

    // only for client, when handshake is true, kickoff then auto ping-pong
    void KickOff() {
        if (TestMode != BandwithSync) {
            return;
        }

        if (!test_msg_) {
            std::string random_msg = RandomString(test_msg_size_);
            auto test_msg = std::make_shared<bytes>(random_msg.begin(), random_msg.end());
            test_msg_ = test_msg;
        }
        for (const auto& deliver : deliver_vec_) {
            deliver->SendMessage(server_node_info_, test_msg_, TestMode, TransportMsgIdIns.Id());
        }
    }

    DeliverPtr Connect(const std::string& ip, uint16_t port) {
        auto deliver = Transport::CreateDeliverInstance(transport_);
        deliver_vec_.push_back(deliver);
        std::cout << "connect to ip:" << ip << " port:" << port
                  << " now sessions:" << deliver_vec_.size() << std::endl;
        deliver->Connect(server_node_info_);
        return deliver;
    }

    int Send(std::shared_ptr<bytes> msg) {
        if (deliver_vec_.size() > 0) {
            auto session = deliver_vec_[0]->GetSession(protocol_);

            if (TestMode == BandwithAsync) {
                if (msg->size() > bandwidth_async_prefix.size()) {
                    for (uint32_t i = 0; i < bandwidth_async_prefix.size(); ++i) {
                        msg->at(i) = bandwidth_async_prefix[i];
                    }
                }
                auto ret = session->WriteMessage(msg, TestMode);
                return ret;
            }

            std::chrono::time_point<std::chrono::system_clock> now =
                std::chrono::system_clock::now();
            auto duration = now.time_since_epoch();
            uint64_t ms_now =
                std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
            for (auto i = 7; i >= 0; --i) {
                msg->push_back((ms_now >> (8 * i)) & 0xff);
            }

            auto ret = session->WriteMessage(msg, TestMode);
            return ret;
        } else {
            std::cout << "session invalid" << std::endl;
            return -2;
        }
    }

    void PrintRtt() { mystat_.PrintRtt(); }
    void RttPercentCount() {
        mystat_.RttPercentCount();
        /*
        auto kcp_channel = std::dynamic_pointer_cast<TCPChannel>(session_vec_[0]->GetChannel());
        std::cout << "send packet:" << kcp_channel->GetMessageWrittenNum() << std::endl;
        std::cout << "send bytes:"  << kcp_channel->GetMessageWrittenSize() << std::endl;
        std::cout << "recv packet:" << kcp_channel->GetMessageReceivedNum() << std::endl;
        std::cout << "recv bytes:"  << kcp_channel->GetMessageReceivedSize() << std::endl;
        */
    }

    uint32_t GetRecvPackets() {
        auto r = mystat_.total_recv_packet_.load();
        if (r == 0) {
            r = 1;
        }
        return r;
    }

private:
    std::string host_{"0.0.0.0"};
    // all codes same with tcp_server:main.cpp except port_
    uint16_t port_{10001};
    std::string server_ip_{"0.0.0.0"};
    uint16_t server_port_{10000};
    std::shared_ptr<IoCtxThreadGroup> demo_thread_group_;
    uint32_t thread_num_{1};
    uint32_t test_msg_size_{63 * 1024};
    std::shared_ptr<bytes> test_msg_;
    uint32_t session_num_{1};  // client number
    std::shared_ptr<IoContext> service_;
    std::shared_ptr<Timer> timer_;
    stats old_mystat_;
    stats mystat_;
    NetworkType protocol_;
    TransportPtr transport_{nullptr};
    std::vector<DeliverPtr> deliver_vec_;
    NodeInfoPtr server_node_info_;
};

}  // namespace cubenet

int main(int argc, char* argv[]) {
    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help,h", "produce help message")(
        "local_ip,a", po::value<std::string>()->default_value("0.0.0.0"), "local ip address")(
        "local_port,p", po::value<uint16_t>()->default_value(10001), "local listen port")(
        "thread_num,t", po::value<uint32_t>()->default_value(1), "thread num")(
        "server_ip,s", po::value<std::string>()->default_value("0.0.0.0"), "server ip address")(
        "server_port", po::value<uint16_t>()->default_value(10000), "server port")(
        "session_num", po::value<uint32_t>()->default_value(1), "session number")(
        "test_msg_size", po::value<uint32_t>()->default_value(64512), "test_msg_size")(
        "mode", po::value<std::string>()->default_value("man"),
        "choices in [man, band, rtt, bandasync], man for manual, band for bandwidth, rtt for rtt")(
        "send_sleep_ms", po::value<uint32_t>()->default_value(10),
        "send 100 packets then sleep <send_sleep_ms>")(
        "protocol", po::value<uint32_t>()->default_value(0), "tcp:0, ssl:1");

    po::variables_map vm;
    po::store(parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 0;
    }

    auto host = vm["local_ip"].as<std::string>();
    auto port = vm["local_port"].as<uint16_t>();
    auto server_ip = vm["server_ip"].as<std::string>();
    auto server_port = vm["server_port"].as<uint16_t>();
    auto thread_num = vm["thread_num"].as<uint32_t>();
    auto test_msg_size = vm["test_msg_size"].as<uint32_t>();
    auto session_num = vm["session_num"].as<uint32_t>();

    auto mode = vm["mode"].as<std::string>();
    if (mode == "man") {
        TestMode = Manual;
    } else if (mode == "band") {
        TestMode = BandwithSync;
    } else if (mode == "bandasync") {
        TestMode = BandwithAsync;
    } else {
        TestMode = Rtt;
    }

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

    auto demo_node = std::make_shared<cubenet::DemoNode>(
        host, port, server_ip, server_port, thread_num, test_msg_size, session_num, protocol);
    demo_node->Init();
    demo_node->Start();

    if (TestMode == Manual) {
        // send by manual
        char msg_size_buf[16];
        uint32_t msg_size = 0;
        while (true) {
            std::cout << "Enter message size: ";
            std::cin.getline(msg_size_buf, 16);
            try {
                msg_size = std::atoi(msg_size_buf);
            } catch (std::exception& e) {
                std::cout << "atoi exception" << std::endl;
                continue;
            }
            std::string msg_str(msg_size, 'c');
            auto msg = std::make_shared<bytes>(msg_str.begin(), msg_str.end());

            if (0 != demo_node->Send(msg)) {
                std::cout << "send msg:" << msg->size() << " failed" << std::endl;
            }
        }
    } else if (TestMode == Rtt) {
        // stat for Latency
        std::string str(test_msg_size - 8, 'c');
        uint32_t total_num = 10000;
        for (uint32_t i = 0; i < total_num; ++i) {
            auto msg = std::make_shared<bytes>(str.begin(), str.end());
            if (0 != demo_node->Send(msg)) {
                std::cout << "send msg:" << msg->size() << " failed" << std::endl;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        std::cout << "send " << total_num << " packets done, wait 2 seconds then print rtt..."
                  << std::endl;
        // if latency is too big, maybe need sleep more time
        std::this_thread::sleep_for(std::chrono::seconds(30));
        demo_node->PrintRtt();
        demo_node->RttPercentCount();
        std::cout << "real raw send packet:" << total_num << std::endl;
        std::cout << "real raw send bytes:" << total_num * test_msg_size << std::endl;
    } else if (TestMode == BandwithAsync) {
        // stat for Latency
        std::string str(test_msg_size, 'c');
        auto back_msg = std::make_shared<bytes>(str.begin(), str.end());
        auto send_sleep_ms = vm["send_sleep_ms"].as<uint32_t>();
        uint32_t i = 0;
        while (true) {
            auto msg = back_msg;

            if (0 != demo_node->Send(msg)) {
                std::cout << "send msg:" << msg->size() << " failed" << std::endl;
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            if (i % 100 == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(send_sleep_ms));
                std::cout << "send " << i << " packets" << std::endl;
            }

            i += 1;
        }
    } else {
        // bench test for BandwithSync
        while (true) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }
    }

    return 0;
}
