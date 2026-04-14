// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/application/application.h"
#include "include/cubenet/http_proxy/cube_http_module.h"
#include "include/cubenet/http_proxy/cube_http_module_config.h"
#include "include/cubenet/log/logging.h"
#include "tools/cube_data/log/logging.h"
#include "tools/cube_data/cube_data.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
void Run(const boost::program_options::variables_map& vm) {
    std::string config_file = vm["conf"].as<std::string>();
    // read config file
    boost::property_tree::ptree config_root;
    if (config_file.empty()) {
        std::cerr << "config str is empty" << std::endl;
        return;
    }
    boost::filesystem::path config_path = config_file;
    if (!config_path.is_absolute()) {
        config_file = GetCurrentWorkingDir() + config_file;
    }
    if (!boost::filesystem::exists(config_path)) {
        std::cerr << "config file:" << config_path << " not exist" << std::endl;
        return;
    }
    boost::property_tree::read_json<boost::property_tree::ptree>(config_file, config_root);

    // init log
    cube_data::CubeNetLogging::get_mutable_instance().InitLogging(config_file);
    // init & start CubeData
    CubeData::get_mutable_instance().Initialize(config_root);
    CubeData::get_mutable_instance().StartUp();

    if (!cubenet::App.Startup()) {
        std::cerr << "app start failed" << std::endl;
        cubenet::App.Shutdown();
        return;
    }

    // will block here until signal catch
    cubenet::App.Run();

    // std::this_thread::sleep_for(std::chrono::seconds(6));
    CubeData::get_mutable_instance().Stop();
    cubenet::App.Shutdown();
}

}  // namespace cubenet

int main(int argc, char* argv[]) {
    // Declare the supported options.
    boost::program_options::options_description desc("Allowed options");
    desc.add_options()
        ("help,h", "produce help message")
        ("conf,c", boost::program_options::value<std::string>()->default_value("../conf/cube_data.conf"), "config file template")
        ("http", boost::program_options::value<std::string>()->default_value("off"), "turn http on or off, default off");

    boost::program_options::variables_map vm;
    boost::program_options::store(parse_command_line(argc, argv, desc), vm);
    boost::program_options::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 0;
    }

    cubenet::Run(vm);
    return 0;
}
