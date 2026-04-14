// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <deque>
#include <functional>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <thread>

#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "example/log/cubenet_log.h"
#include "example/log/logging.h"
#include "include/cubenet/application/application.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/utils/cube_setproctitle.h"
#include "include/cubenet/utils/utils.h"
#include "generated/version.h"

#ifdef ENABLE_GPERF_CPU
#include <gperftools/profiler.h>
#endif

#ifdef ENABLE_GPERF_HEAP
#include <gperftools/heap-profiler.h>
#endif

namespace po = boost::program_options;
namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

char** cube_os_argv;
int cube_os_argc;

static std::string HEX_NID_PREFIX =
    "9e299e758db482dbbac7198061cd1f118b6d168fd9ed82e79e1d02e3";  // 56 bytes

struct CubeCommandOption {
    void Print() {
        std::cout << "cube_option:" << std::endl;
        std::cout << " config_path_       " << config_path_ << std::endl;
        std::cout << " index_             " << index_ << std::endl;
        std::cout << " seed_ip_           " << seed_ip_ << std::endl;
        std::cout << " seed_port_         " << seed_port_ << std::endl;
        std::cout << " seed_nid_          " << seed_nid_ << std::endl;
        std::cout << " http_status_       " << http_status_ << std::endl;
        std::cout << " preconf_           " << preconf_ << std::endl;
    }

    std::string config_path_;
    uint32_t index_{static_cast<uint32_t>(-1)};
    std::string hex_host_nid_;
    std::string seed_ip_;
    uint16_t seed_port_{0};
    // hex nid
    std::string seed_nid_;
    bool http_status_;
    bool preconf_;
};

static std::string CreateHexNid(const std::string& hex_nid_prefix, uint32_t index) {
    auto index_str = std::to_string(index);
    if (index_str.size() < 4) {
        auto zero_size = 4 - index_str.size();
        index_str = std::string(zero_size, '0') + index_str;
    }
    auto nid = hex_nid_prefix + cubenet::HexEncode(index_str);
    return nid;
}

static std::string CreateRandomHexNid() {
    auto random_str = cubenet::RandomString(32);
    auto nid = cubenet::HexEncode(random_str);
    return nid;
}

class TestCubeNet {
public:
    using P2pNetPtr = std::shared_ptr<cubenet::P2pNetwork>;

public:
    explicit TestCubeNet(CubeCommandOption cube_option) {
        cube_option_ = cube_option;
        cube_option_.Print();
    }

    void Stop() {
        stop_.store(true);
        p2p_net_->Shutdown();
    }

private:
    CubeCommandOption cube_option_;
    P2pNetPtr p2p_net_;
    std::atomic<bool> stop_{false};

public:
    bool RunP2p(const std::string& config_path) {
        p2p_net_ = std::make_shared<cubenet::P2pNetwork>();
        std::shared_ptr<cubenet::Logger> logger = std::make_shared<cubenet::CubeLogger>();
        cubenet::LogUtil::SetLogger(logger);

        if (!p2p_net_->Initialize(config_path)) {
            std::cout << "p2p_net init failed" << std::endl;
            return false;
        }
        p2p_net_->RegisterMessageHandler(std::bind(&TestCubeNet::HandleMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        if (!p2p_net_->Startup()) {
            std::cout << "p2p_net start failed" << std::endl;
            return false;
        }

        // try to add subnet
        if (cube_option_.index_ < 30) {
            std::vector<cubenet::NodeDetail> subnet_seeds;
            for (uint32_t i = 0; i < 30; ++i) {
                auto hex_nid = CreateHexNid(HEX_NID_PREFIX, i);
                uint16_t port = 19230 + i;
                std::vector<cubenet::NodeEndPoint> endpoints = {
                    {"127.0.0.1", port, cubenet::NetworkType::kNOISETCP}};
                    // {"127.0.0.1", port, cubenet::NetworkType::kTLS}};
                cubenet::NodeDetail nd{cubenet::HexDecode(hex_nid), endpoints};
                subnet_seeds.push_back(nd);
            }
            auto subnet_kadkeyprefix = cubenet::KadKeyPrefix();
            subnet_kadkeyprefix.xnetwork_id_ = 1;
            cubenet::SubNetworkRoutingOptions subnet_routingoptions;
            subnet_routingoptions.p2p_mesh_type_ = "full";
            if (!p2p_net_->AddNetwork(subnet_kadkeyprefix, subnet_seeds, subnet_routingoptions)) {
                std::cout << "sub AddNetwork failed" << std::endl;
            }
        }

        // MulticastMessage();
        // UnicastMessage();
        return true;
    }

    void HandleMessage(const cubenet::KadKeyPrefix& kadkey_prefix, const cubenet::bytes& src_nid, std::shared_ptr<cubenet::bytes> raw_data) {
        std::cout << "recv msg size:" << raw_data->size() << " from  src_nid:" << cubenet::HexEncode({src_nid.begin(), src_nid.end()}) << std::endl;

        if (cube_option_.index_  == 6) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }
    }

    bool MulticastMessage() {
        if (cube_option_.index_  != 5) {
            return false;
        }
        std::cout << "index:" << cube_option_.index_ << " will MulticastMessage" << std::endl;
        auto root_kadkeyprefix = cubenet::KadKeyPrefix();
        std::string msg_str = cubenet::RandomString(1024);
        auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());

        std::this_thread::sleep_for(std::chrono::seconds(20));

        std::vector<cubenet::bytes> address_list;
        for (uint32_t i = 0; i < 4; ++i) {
            auto hex_nid = CreateHexNid(HEX_NID_PREFIX, i);
            auto nid = cubenet::HexDecode(hex_nid);
            address_list.push_back({nid.begin(), nid.end()});
        }

        for (uint32_t i = 0; i < 1; ++i) {
            bool status = p2p_net_->MulticastMessage(root_kadkeyprefix, msg, cubenet::NetworkPriority::kLEVEL0, address_list);
            std::cout << "MulticastMessage status:" << status << std::endl; 
        }

        return true;
    }
    
    bool UnicastMessage() {
        if (cube_option_.index_  != 5) {
            return false;
        }
        std::cout << "index:" << cube_option_.index_ << " will UnicastMessage" << std::endl;
        auto root_kadkeyprefix = cubenet::KadKeyPrefix();
        std::string msg_str = cubenet::RandomString(10 * 1024 * 1024); // 10MB
        auto msg = std::make_shared<cubenet::bytes>(msg_str.begin(), msg_str.end());
        std::this_thread::sleep_for(std::chrono::seconds(20));

        auto bench_callback = [&, this]() -> void {
            for (uint32_t i = 0; i < 1000000; ++i) {
                uint32_t rand_index = cubenet::RandomUint32() % 8;
                if (rand_index == cube_option_.index_) {
                    rand_index += 1;
                }
                auto hex_nid = CreateHexNid(HEX_NID_PREFIX, rand_index);
                auto nid = cubenet::HexDecode(hex_nid);

                bool status = p2p_net_->SendMessage(root_kadkeyprefix, {nid.begin(), nid.end()}, msg);
                std::cout << "host:" << cube_option_.index_ << " SendMessage " << i << " to dest:" << rand_index << " status:" << status << std::endl;
            }
        };


        std::vector<std::thread> diff_threads;
        for (uint32_t j = 0; j < 10; ++j) {
            std::cout << "start bench test" << std::endl;
            diff_threads.emplace_back(
                [=]()
                {
                    bench_callback();
                });
        }
        for (std::thread& t :diff_threads) {
            t.join();
        }

        return true;
    }

    bool SendMessage() {

        std::string msg_str1 = cubenet::RandomString(250) + std::string(250, 's');
        auto msg1 = std::make_shared<cubenet::bytes>(msg_str1.begin(), msg_str1.end());

        std::string msg_str2 = cubenet::RandomString(2500) + std::string(2500, 's');
        auto msg2 = std::make_shared<cubenet::bytes>(msg_str2.begin(), msg_str2.end());

        std::string msg_str3 = cubenet::RandomString(25000) + std::string(25000, 's');
        auto msg3 = std::make_shared<cubenet::bytes>(msg_str3.begin(), msg_str3.end());

        std::string msg_str4 = cubenet::RandomString(250000) + std::string(250000, 's');
        auto msg4 = std::make_shared<cubenet::bytes>(msg_str4.begin(), msg_str4.end());

        std::string msg_str5 = cubenet::RandomString(2500000) + std::string(2500000, 's');
        auto msg5 = std::make_shared<cubenet::bytes>(msg_str5.begin(), msg_str5.end());

        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        while (true) {
            cubenet::CubeInfo cube_info;
            p2p_net_->QueryNetworkInfo(cube_info);
            if (cube_info.multi_cubeinfo_.size() > 0) {
                auto neighbors = cube_info.multi_cubeinfo_[0].neighbors_;
                if (neighbors.size() > 0) {

                    while (true) {
                        auto random_node = neighbors[cubenet::RandomUint32() % neighbors.size()];
                        cubenet::bytes dest_addr_bytes{random_node.nid_.begin(), random_node.nid_.end()};

                        p2p_net_->SendMessage(kad_prefix, dest_addr_bytes, msg1);
                        p2p_net_->SendMessage(kad_prefix, dest_addr_bytes, msg2);
                        p2p_net_->SendMessage(kad_prefix, dest_addr_bytes, msg3);
                        p2p_net_->SendMessage(kad_prefix, dest_addr_bytes, msg4);
                        p2p_net_->SendMessage(kad_prefix, dest_addr_bytes, msg5);

                        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        return true;
    }

    bool UpdateConfig(const std::string& config_file, bool preconf, const std::string& seed_ip,
                      uint16_t seed_port, const std::string& seed_nid, bool http_status = false) {
        std::string config_path = config_file;
        try {
            bp::ptree config_root;
            bfs::path cfg_path = config_path;
            if (!cfg_path.is_absolute()) {
                config_path = cubenet::GetCurrentWorkingDir() + config_path;
            }
            if (!boost::filesystem::exists(config_path)) {
                std::cerr << "config file:" << config_path << " not exist" << std::endl;
                return false;
            }
            bp::read_json<boost::property_tree::ptree>(config_path, config_root);
            auto op_cube_config_root = config_root.get_child_optional("cubenet");
            if (!op_cube_config_root) {
                std::cout << "update config:" << config_file << "failed" << std::endl;
                return false;
            }
            // attention: auto& is important, or will not change even modify
            auto& cube_config_root = op_cube_config_root.get();

           // update log file
            auto& logging_root = cube_config_root.get_child("logging");
            std::string log_conf = logging_root.get<std::string>("log_conf");
            demo::CUBENET_INIT_LOG(log_conf);

            auto& p2p_root = cube_config_root.get_child("p2p");
            auto old_nid = p2p_root.get<std::string>("nid");
            if (preconf) {
                // config is pre-generated
                auto old_bytes_nid = cubenet::HexDecode(old_nid);
                auto index_str = old_bytes_nid.substr(old_bytes_nid.size() - 4);
                uint32_t index = static_cast<uint32_t>(-1);
                if (index_str == "0000") {
                    index = 0;
                } else {
                    index = std::atoi(index_str.substr(index_str.find_first_not_of("0")).c_str());
                }

                auto nid = CreateHexNid(HEX_NID_PREFIX, index);
                if (nid != old_nid) {
                    std::cout << "update config: " << config_file << " failed for index:" << index
                              << ", nid not match index" << std::endl;
                    return false;
                }
                cube_option_.index_ = index;
                cube_option_.hex_host_nid_ = nid;

                std::string process_new_title = "cube_node:" + std::to_string(cube_option_.index_);
                // set process title
                if (cubenet::cube_init_setproctitle() == 0) {
                    cubenet::cube_setproctitle(process_new_title.c_str());
                }
                std::cout << "set new process title:" << process_new_title << std::endl;
                return true;
            }

            // conf not pre-generated, generated nid randomly and update seed info in config file
            auto nid = CreateRandomHexNid();
            cube_option_.hex_host_nid_ = nid;
            p2p_root.erase("nid");
            p2p_root.add("nid", nid);

            // replace seed info in conf
            auto& seeds_root = p2p_root.get_child("seeds");
            seeds_root.clear();
            // only one seed, first node as seed
            for (uint32_t i = 0; i < 1; ++i) {
                bp::ptree pitem;
                pitem.put("protocol", "ssl");
                pitem.put("ip", seed_ip);
                pitem.put("port", seed_port);
                pitem.put("nid", seed_nid);

                seeds_root.push_back(std::make_pair("", pitem));
            }

            // update admin.http module
            if (http_status) {
                auto op_admin_root = cube_config_root.get_child_optional("admin");
                if (!op_admin_root) {
                    std::cerr << "config admin module not exist" << std::endl;
                    return false;
                }

                auto op_http_root = op_admin_root.get().get_child_optional("http_server");
                if (!op_http_root) {
                    std::cerr << "config admin.http_server module not exist" << std::endl;
                    return false;
                }

                auto& http_root = op_http_root.get();
                uint32_t i = 0;
                for (auto& item : http_root) {
                    auto& http_server_info = item.second;
                    http_server_info.erase("status");
                    http_server_info.add("status", true);
                    ++i;
                }
            }

            // write to json file
            bp::write_json<bp::ptree>(config_file, config_root);
            std::cout << "update config:" << config_file << " ok" << std::endl;
        } catch (...) {
            std::cout << "update config:" << config_file << " failed" << std::endl;
            return false;
        }

        return true;
    }

    bool RunHugeP2p(const std::string& config_file, bool preconf, const std::string& seed_ip,
                    uint16_t seed_port, const std::string& seed_nid, bool http_status = false) {
        if (!UpdateConfig(config_file, preconf, seed_ip, seed_port, seed_nid, http_status)) {
            return false;
        }

        if (!RunP2p(config_file)) {
            return false;
        }

        auto send_callback = [this]() -> void {
            cubenet::SetCurrentThreadName("cube_send_msg");
            SendMessage();
        };
        std::thread th(send_callback);
        th.detach();


        std::cout << "start p2p_node ok, host_addr:" << cube_option_.hex_host_nid_ << std::endl;

        return true;
    }

    bool StartTest() {
        stop_.store(false);
        auto& cube_option = cube_option_;

        return RunHugeP2p(cube_option.config_path_, cube_option.preconf_, cube_option.seed_ip_,
                          cube_option.seed_port_, cube_option.seed_nid_, cube_option.http_status_);
    }  // end void StartTest(...)

};  // end class TestCubeNet

void Run(const po::variables_map& vm) {
    CubeCommandOption cube_option;

    cube_option.config_path_ = vm["conf"].as<std::string>();
    cube_option.http_status_ = vm["http"].as<std::string>() == "on" ? true : false;
    if (vm.count("preconf")) {
        // cube_option.preconf_ = vm["preconf"].as<bool>();
        cube_option.preconf_ = true;
    } else {
        if (!vm.count("seed_nid") || !vm.count("seed_ip") || !vm.count("seed_port")) {
            std::cout << "use non-preconf mode, need params:seed_nid/seed_ip/seed_port"
                      << std::endl;
            return;
        }
        cube_option.preconf_ = false;

        cube_option.seed_nid_ = vm["seed_nid"].as<std::string>();
        cube_option.seed_ip_ = vm["seed_ip"].as<std::string>();
        cube_option.seed_port_ = vm["seed_port"].as<uint32_t>();
    }

#ifdef ENABLE_GPERF_CPU
    ProfilerStart("/tmp/cube_node_cpu.prof");
#endif

#ifdef ENABLE_GPERF_HEAP
    HeapProfilerStart("/tmp/cube_node_heap.log");
#endif

    auto test_cubenet = std::make_shared<TestCubeNet>(cube_option);
    if (!test_cubenet->StartTest()) {
        std::cout << "start failed" << std::endl;
        return;
    }

    if (!cubenet::App.Startup()) {
        std::cerr << "app start failed" << std::endl;
        cubenet::App.Shutdown();
        return;
    }

    // will block here until signal catch
    cubenet::App.Run();

    // std::this_thread::sleep_for(std::chrono::seconds(6));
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
    cube_os_argv = argv;
    cube_os_argc = argc;
    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help,h", "produce help message")(
        "conf,c", po::value<std::string>()->default_value("../conf/cubenet.conf"),
        "config file template")("version,v", "print version info")(
        "seed_ip", po::value<std::string>(), "seeds ip addr")(
        "seed_port", po::value<uint32_t>(), "seeds ip port")("seed_nid", po::value<std::string>(),
                                                             "seeds hex nid")(
        "http", po::value<std::string>()->default_value("on"), "turn http on or off, default on")(
        "preconf", po::value<bool>(),
        "config is pre-generated, ignore seed info(seed_ip/seed_nid/seed_port)");

    po::variables_map vm;
    po::store(parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 0;
    }

    if (vm.count("version")) {
        //std::cout << "version:0.1.0" << std::endl;
        cubenet::PrintVersion();
        auto vinfo_full = cubenet::GetCubeVersionFull();
        std::cout << "extra:" << std::endl;
        std::cout << vinfo_full << std::endl;
        return 0;
    }

    Run(vm);

    return 0;
}
