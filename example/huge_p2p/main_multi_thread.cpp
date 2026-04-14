// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

/*
   multi thread version
   Currently unavailable because singleton is used internally, so multithread simulated node cannot run
*/

#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <thread>

#include "include/cubenet/application/application.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/utils/utils.h"

#ifdef ENABLE_GPERF_CPU
#include <gperftools/profiler.h>
#endif

#ifdef ENABLE_GPERF_HEAP
#include <gperftools/heap-profiler.h>
#endif

namespace po = boost::program_options;
namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

class TestCubeNet {
public:
    TestCubeNet() {
        cube_thread_group_ = std::make_shared<cubenet::IoCtxThreadGroup>();
        cube_thread_group_->Initialize("cubemliatable", 1);

        auto io_ctx = cube_thread_group_->GetIoContext();
        timer_.reset(new cubenet::Timer(*io_ctx));
        cube_thread_group_->Startup();
    }

    void Stop() {
        for (const auto& item : p2p_nodes_map_) {
            item.second->p2p_net_->Shutdown();
        }
        p2p_nodes_map_.clear();
        timer_->Cancel();
        cube_thread_group_->Shutdown();
    }

public:
    enum TestMessageType {
        kTestMsgReq = cubenet::MessageType::kApplicationMsgBegin + 1,
        kTestMsgRes,
    };

    struct P2pNodeStat {
    public:
        P2pNodeStat() { p2p_net_ = std::make_shared<cubenet::P2pNetwork>(); }

    public:
        uint32_t index_;
        std::string nid_;
        std::atomic<uint32_t> send_count_{0};
        std::atomic<uint32_t> recv_count_{0};
        std::shared_ptr<cubenet::P2pNetwork> p2p_net_{nullptr};
    };
    using P2pNodeStatPtr = std::shared_ptr<P2pNodeStat>;

private:
    // key is index, from 0 to huge size
    std::map<uint32_t, P2pNodeStatPtr> p2p_nodes_map_;
    std::shared_ptr<cubenet::IoCtxThreadGroup> cube_thread_group_;
    std::shared_ptr<cubenet::Timer> timer_;

public:
    bool SendMessage(P2pNodeStatPtr p2p_node, const std::string& host_addr,
                     const std::string& dest_addr, const std::string& msg, uint32_t msg_type) {
        auto p2p_net = p2p_node->p2p_net_;
        bp::ptree root;
        root.put("src", cubenet::HexEncode(host_addr));
        root.put("dest", cubenet::HexEncode(dest_addr));
        // make sure msg is not binary
        root.put("msg", msg);

        std::stringstream ss;
        bp::write_json<bp::ptree>(ss, root);
        auto ss_str = ss.str();
        auto ss_bytes = std::make_shared<bytes>(ss_str.begin(), ss_str.end());

        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};
        auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, ss_bytes, msg_type);
        if (!status) {
            std::cout << "send message status failed" << std::endl;
        }
        return status;
    }

    void HandleTestMessage(P2pNodeStatPtr p2p_node, std::shared_ptr<bytes> raw_data,
                           uint32_t raw_data_type) {
        auto p2p_net = p2p_node->p2p_net_;
        std::string raw_data_str{raw_data->begin(), raw_data->end()};
        std::stringstream ss(raw_data_str);
        bp::ptree root;
        bp::read_json<boost::property_tree::ptree>(ss, root);
        std::string src = cubenet::HexDecode(root.get<std::string>("src"));
        std::string dest = cubenet::HexDecode(root.get<std::string>("dest"));
        std::string msg = root.get<std::string>("msg");

        switch (TestMessageType(raw_data_type)) {
        case TestMessageType::kTestMsgReq: {
            // exchange src and dest
            SendMessage(p2p_node, dest, src, msg, TestMessageType::kTestMsgRes);
            break;
        }

        case TestMessageType::kTestMsgRes: {
            p2p_node->recv_count_ += 1;
            break;
        }

        default:
            std::cout << "HandleTestMessage invalid message type:" << raw_data_type << std::endl;
            break;
        }
    }

    P2pNodeStatPtr RunP2p(const std::string& config_path) {
        auto p2p_node = std::make_shared<P2pNodeStat>();
        auto p2p_net = p2p_node->p2p_net_;
        auto handle_message_callback =
            [p2p_node, this](const cubenet::KadKeyPrefix& kadkey_prefix, const bytes& node_id,
                             std::shared_ptr<bytes> raw_data, uint32_t raw_data_type) {
                HandleTestMessage(p2p_node, raw_data, raw_data_type);
            };
        p2p_net->RegisterMessageHandler(TestMessageType::kTestMsgReq, handle_message_callback);
        p2p_net->RegisterMessageHandler(TestMessageType::kTestMsgRes, handle_message_callback);

        if (!p2p_net->Initialize(config_path)) {
            std::cout << "p2p_net init failed" << std::endl;
            return nullptr;
        }
        if (!p2p_net->Startup()) {
            std::cout << "p2p_net start failed" << std::endl;
            return nullptr;
        }
        return p2p_node;
    }

    std::string UpdateLogConfig(const std::string& log_config_file, uint32_t index) {
        std::string config_path = log_config_file;
        std::string new_config_file = config_path + "_" + std::to_string(index);
        try {
            bp::ptree config_root;
            bfs::path cfg_path = config_path;
            if (!cfg_path.is_absolute()) {
                config_path = cubenet::GetCurrentWorkingDir() + config_path;
            }

            if (!boost::filesystem::exists(config_path)) {
                std::cerr << "config file:" << config_path << " not exist" << std::endl;
                return "";
            }
            bp::read_json<boost::property_tree::ptree>(config_path, config_root);

            auto op_cube_config_root = config_root.get_child_optional("cubenet");
            if (!op_cube_config_root) {
                std::cout << "update config:" << log_config_file << "failed for index:" << index
                          << std::endl;
                return "";
            }
            // attention: auto& is important, or will not change even modify
            auto& cube_config_root = op_cube_config_root.get();
            std::string log_filename = cube_config_root.get<std::string>("filename");
            log_filename = log_filename + "_" + std::to_string(index);
            cube_config_root.erase("filename");
            cube_config_root.add("filename", log_filename);

            // write to json file
            bp::write_json<bp::ptree>(new_config_file, config_root);
            std::cout << "update config:" << new_config_file << " ok for index:" << index
                      << std::endl;
        } catch (...) {
            std::cout << "update config:" << new_config_file << " failed for index:" << index
                      << std::endl;
            return "";
        }

        return new_config_file;
    }

    std::string CreateHexNid(const std::string& nid_prefix, uint32_t index) {
        auto index_str = std::to_string(index);
        if (index_str.size() < 4) {
            auto zero_size = 4 - index_str.size();
            index_str = std::string(zero_size, '0') + index_str;
        }
        std::string nid = nid_prefix + index_str;
        nid = cubenet::HexEncode(nid);
        return nid;
    }

    std::string CreateNid(const std::string& nid_prefix, uint32_t index) {
        auto index_str = std::to_string(index);
        if (index_str.size() < 4) {
            auto zero_size = 4 - index_str.size();
            index_str = std::string(zero_size, '0') + index_str;
        }
        std::string nid = nid_prefix + index_str;
        return nid;
    }

    std::string UpdateConfig(const std::string& config_file, uint32_t index,
                             const std::string& nid_prefix, uint16_t first_port) {
        std::string config_path = config_file;
        std::string new_config_file = config_path;
        try {
            bp::ptree config_root;
            bfs::path cfg_path = config_path;
            if (!cfg_path.is_absolute()) {
                config_path = cubenet::GetCurrentWorkingDir() + config_path;
            }
            new_config_file = config_path + "_" + std::to_string(index);

            if (!boost::filesystem::exists(config_path)) {
                std::cerr << "config file:" << config_path << " not exist" << std::endl;
                return "";
            }
            bp::read_json<boost::property_tree::ptree>(config_path, config_root);

            auto op_cube_config_root = config_root.get_child_optional("cubenet");
            if (!op_cube_config_root) {
                std::cout << "update config:" << config_file << "failed for index:" << index
                          << std::endl;
                return "";
            }
            // attention: auto& is important, or will not change even modify
            auto& cube_config_root = op_cube_config_root.get();
            cube_config_root.erase("nid");
            auto nid = CreateHexNid(nid_prefix, index);
            cube_config_root.add("nid", nid);

            /*
            // update log file; for multi-thread, update log is no necessary
            auto& logging_root = cube_config_root.get_child("logging");
            std::string log_conf = logging_root.get<std::string>("log_conf");
            auto new_log_conf = UpdateLogConfig(log_conf, index);
            logging_root.erase("log_conf");
            logging_root.add("log_conf", new_log_conf);
            */

            auto& p2p_root = cube_config_root.get_child("p2p");
            p2p_root.erase("port");
            p2p_root.add("port", first_port + index);

            auto& seeds_root = p2p_root.get_child("seeds");
            seeds_root.clear();
            for (uint32_t i = 0; i < 4; ++i) {
                auto seed_port = first_port + i;
                std::string seed = "127.0.0.1:" + std::to_string(seed_port);
                bp::ptree pitem;
                pitem.put("", seed);
                seeds_root.push_back(std::make_pair("", pitem));
            }

            // write to json file
            bp::write_json<bp::ptree>(new_config_file, config_root);
            std::cout << "update config:" << new_config_file << " ok for index:" << index
                      << std::endl;
        } catch (...) {
            std::cout << "update config:" << new_config_file << " failed for index:" << index
                      << std::endl;
            return "";
        }

        return new_config_file;
    }

    bool RunHugeP2p(const std::string& config_file, const std::string& nid_prefix,
                    uint16_t first_port, uint32_t size) {
        for (uint32_t index = 0; index < size; ++index) {
            auto new_config_file = UpdateConfig(config_file, index, nid_prefix, first_port);
            if (new_config_file.empty()) {
                return false;
            }

            auto p2p_node = RunP2p(new_config_file);
            if (!p2p_node) {
                return false;
            }
            p2p_node->index_ = index;
            p2p_nodes_map_[index] = p2p_node;
            std::cout << "start p2p_node ok for index:" << index << std::endl;
        }
        return true;
    }

    void PrintStat(P2pNodeStatPtr p2p_node) {
        std::cout << "\nbegin ######################################" << std::endl;
        std::cout << "p2p_node.index      = " << p2p_node->index_ << std::endl;
        std::cout << "p2p_node.send_count = " << p2p_node->send_count_ << std::endl;
        std::cout << "p2p_node.recv_count = " << p2p_node->recv_count_ << std::endl;
        std::cout << "end   ######################################\n" << std::endl;
    }

    void PrintStatAll() {
        for (const auto& item : p2p_nodes_map_) {
            auto p2p_node = item.second;
            PrintStat(p2p_node);
        }
    }

    void OnTimerSendMessage(const std::string& nid_prefix, uint32_t size) {
        static uint32_t tick_count = 0;

        do {
            if (tick_count < 10) {
                // begin send message after 10s from start time
                break;
            }

            uint32_t random_index1 = cubenet::RandomUint32() % size;
            uint32_t random_index2 = cubenet::RandomUint32() % size;
            if (random_index1 == random_index2) {
                break;
            }

            std::string host_addr = CreateNid(nid_prefix, random_index1);
            std::string dest_addr = CreateNid(nid_prefix, random_index2);

            auto p2p_node_1 = p2p_nodes_map_[random_index1];
            std::string msg = "hello";
            bool status =
                SendMessage(p2p_node_1, host_addr, dest_addr, msg, TestMessageType::kTestMsgReq);
            if (status) {
                p2p_node_1->send_count_ += 1;
            }

            if (tick_count % 5 == 0) {
                // every 5 tick_count
                PrintStatAll();
            }
        } while (0);

        ++tick_count;
        timer_->ExpiresAfter(std::chrono::milliseconds(1000));
        timer_->AsyncWait(std::bind(&TestCubeNet::OnTimerSendMessage, this, nid_prefix, size));
    }  // end void OnTimerSendMessage(...)

    void StartTest(const std::string& config_file, uint32_t size) {
        if (size < 2) {
            std::cout << "size at least >=2" << std::endl;
            return;
        }

        // uint32_t node_id_len = 32;
        // the last 4 bytes for number [0000 - 9999]
        std::string nid_prefix = "accountaccountaccountaccount";  // 28 bytes
        uint16_t first_port = 18230;
        if (!RunHugeP2p(config_file, nid_prefix, first_port, size)) {
            return;
        }

        std::cout << "now start send message test...after 10s\n" << std::endl;
        OnTimerSendMessage(nid_prefix, size);
    }  // end void StartTest(...)

};  // end class TestCubeNet

void Run(const po::variables_map& vm) {
#ifdef ENABLE_GPERF_CPU
    ProfilerStart("/tmp/huge_p2p_cpu.prof");
#endif

#ifdef ENABLE_GPERF_HEAP
    HeapProfilerStart("/tmp/huge_p2p_heap.log");
#endif

    std::string config_path = vm["conf"].as<std::string>();
    uint32_t size = vm["size"].as<uint32_t>();

    auto test_cubenet = std::make_shared<TestCubeNet>();
    test_cubenet->StartTest(config_path, size);

    if (!cubenet::App.Startup()) {
        std::cerr << "app start failed" << std::endl;
        cubenet::App.Shutdown();
        return;
    }

    // will block here until signal catch
    cubenet::App.Run();

    test_cubenet->Stop();
    cubenet::App.Shutdown();

#ifdef ENABLE_GPERF_CPU
    ProfilerStop();
#endif

#ifdef ENABLE_GPERF_HEAP
    HeapProfilerStop();
#endif
}

int main(int argc, char* argv[]) {
    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help,h", "produce help message")(
        "conf,c", po::value<std::string>()->default_value("../conf/cubenet.conf"), "config file")(
        "version,v", "print version info")("size", po::value<uint32_t>(), "huge size of p2p nodes");

    po::variables_map vm;
    po::store(parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 0;
    }

    if (vm.count("version")) {
        // PrintVersion();
        std::cout << "version:0.1.0" << std::endl;
        return 0;
    }

    Run(vm);

    return 0;
}
