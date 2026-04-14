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
#include "example/p2p_node/include/p2p_server.h"
#include "example/p2p_node/include/lru.h"
#include "include/cubenet/application/application.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/network/io_ctx_thread_group.h"
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "include/cubenet/utils/cube_setproctitle.h"
#include "include/cubenet/utils/utils.h"
#include "generated/version.h"
#include "pamir/cetina/cetina.h"
#include "include/cubenet/metrics/metrics_const.h"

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

struct P2PCommandOption {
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
    std::string branch_;
};


class TestCubeNet {
public:
    using P2pNetPtr = std::shared_ptr<cubenet::P2pNetwork>;
    std::shared_ptr<cubenet::ServerImpl> ServerImplPtr = std::make_shared<cubenet::ServerImpl>();

public:
    explicit TestCubeNet(P2PCommandOption cube_option) {
        cube_option_ = cube_option;
        cube_option_.Print();
    }

    void Stop() {
        stop_.store(true);
    }

private:
    P2PCommandOption cube_option_;
    std::atomic<bool> stop_{false};

public:

    bool InitializeServer(bp::ptree config_root){
        std::cerr << "222222" << std::endl;

        auto op_cube_config_root = config_root.get_child_optional("cubenet");
        if (!op_cube_config_root) {
            std::cerr << "parse config failed, no cubenet found" << std::endl;
            return false;
        }

        auto cube_config_root = op_cube_config_root.get();

        // admin init
        auto op_admin_root = cube_config_root.get_child_optional("p2p_node");

        if (op_admin_root) {
            auto& admin_root = op_admin_root.get();
            std::cerr << "4444" << std::endl;
            if (!ServerImplPtr->Initialize(admin_root)) {
                std::cerr << "admin init failed"  << std::endl;
                return false;
            }
        }
        std::cerr << "33333" << std::endl;

        return true;
    }

    bool InitializeServer(const std::string& config_file) {
        std::string config_path = config_file;
        std::cerr << "111111" << std::endl;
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
            return InitializeServer(config_root);

        } catch (std::exception& e) {
            std::cerr << "parse config file failed, exception: " << e.what() << " path:" << config_path
                      << std::endl;
            return false;
        }
        return false;
    }


    bool StartServer(){
        // start admin
        if (ServerImplPtr->IsInited()) {
            if (!ServerImplPtr->Startup()) {
                std::cout << "admin startup failed" << std::endl;
                return false;
            }
        }
        return true;
    }


    bool RunP2p(const std::string& config_path) {
        std::shared_ptr<cubenet::Logger> logger = std::make_shared<cubenet::CubeLogger>();
        cubenet::LogUtil::SetLogger(logger);

        if (!InitializeServer(config_path)) {
            std::cout << "Admin init failed" << std::endl;
            return false;
        }

        if (!StartServer()) {
            std::cout << "Admin start failed" << std::endl;
            return false;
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
                auto nid = old_nid;
                cube_option_.hex_host_nid_ = nid;
                std::string process_new_title = "p2p_node:" + std::to_string(cube_option_.index_);

                if (!cube_option_.branch_.empty()){
                    process_new_title = cube_option_.branch_ + ":p2p_node:" + std::to_string(cube_option_.index_);
                }
                // set process title
                if (cubenet::cube_init_setproctitle() == 0) {
                    cubenet::cube_setproctitle(process_new_title.c_str());
                }
                std::cout << "set new process title:" << process_new_title << std::endl;
                return true;
            }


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
            std::cout << "RunP2p failed." << std::endl;
            return false;
        }

        std::cout << "start p2p_node ok, host_addr:" << cube_option_.hex_host_nid_ << std::endl;

        return true;
    }

    bool StartTest() {
        stop_.store(false);
        auto& cube_option = cube_option_;

        return RunHugeP2p(cube_option.config_path_, cube_option.preconf_, cube_option.seed_ip_,
                          cube_option.seed_port_, cube_option.seed_nid_, cube_option.http_status_);
    }

};

void Run(const po::variables_map& vm) {
    P2PCommandOption cube_option;

    cube_option.config_path_ = vm["conf"].as<std::string>();
    cube_option.index_ = vm["index"].as<uint32_t>();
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
        cube_option.branch_ = vm["branch"].as<std::string>();
        cube_option.seed_ip_ = vm["seed_ip"].as<std::string>();
        cube_option.seed_port_ = vm["seed_port"].as<uint32_t>();
    }

#ifdef ENABLE_GPERF_CPU
    ProfilerStart("/tmp/integrade_test_node_cpu.prof");
#endif

#ifdef ENABLE_GPERF_HEAP
    HeapProfilerStart("/tmp/integrade_test_node_heap.log");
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
    cubenet::SetCurrentThreadName("cube_p2p_main");
    // Declare the options.
    auto label = std::make_pair("msg_info", "ssss");
    CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_UNICAST_OWN, 1, label);
    po::options_description desc("Allowed options");
    desc.add_options()("help,h", "produce help message")(
        "index", po::value<std::uint32_t>()->default_value(0),"node index")(
        "conf,c", po::value<std::string>()->default_value("../conf/p2p.conf"),
        "config file template")("version,v", "print version info")(
        "seed_ip", po::value<std::string>(), "seeds ip addr")(
        "seed_port", po::value<uint32_t>(), "seeds ip port")("seed_nid", po::value<std::string>(),
                                                             "seeds hex nid")(
        "http", po::value<std::string>()->default_value("on"), "turn http on or off, default on")(
        "preconf", po::value<bool>(),
        "config is pre-generated, ignore seed info(seed_ip/seed_nid/seed_port)")(
        "branch", po::value<std::string>()->default_value(""), "branch name, default empty string");;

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
        return 0;
    }

    Run(vm);

    return 0;
}
