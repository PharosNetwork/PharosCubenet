// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "example/log/logging.h"

#include <fcntl.h>
#include <spdlog/async.h>
#include <spdlog/sinks/rotating_file_sink.h>

#include <boost/filesystem.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <utility>

using namespace std;   // NOLINT(build/namespaces)
namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

namespace demo {

std::map<CUBENET_LOG_LEVELS, spdlog::level::level_enum> CubeNetLogging::level_maps_ = {
    {CUBENET_LOG_LEVELS::CUBENET_TRACE, spdlog::level::level_enum::trace},
    {CUBENET_LOG_LEVELS::CUBENET_DEBUG, spdlog::level::level_enum::debug},
    {CUBENET_LOG_LEVELS::CUBENET_INFO, spdlog::level::level_enum::info},
    {CUBENET_LOG_LEVELS::CUBENET_WARNING, spdlog::level::level_enum::warn},
    {CUBENET_LOG_LEVELS::CUBENET_ERROR, spdlog::level::level_enum::err},
    {CUBENET_LOG_LEVELS::CUBENET_FATAL, spdlog::level::level_enum::critical},
};

CubeNetLogging::~CubeNetLogging() { DestroyLogging(); }

bool CubeNetLogging::InitLogging(const std::string &config_file) {
    if (is_init_) {
        return true;
    }
    // default thread pool
    spdlog::init_thread_pool(100000, 1);
    // init logger and vm logger, need try ... catch
    try {
        bp::ptree root;
        bp::read_json<bp::ptree>(config_file, root);
        for (bp::ptree::value_type &child : root) {
            logger_name_ = child.first;
            if (logger_name_ != CubeNetLogName) {
                continue;  // now jpport vm/pamir/wasm/xflush log
            }
            std::string file_name = child.second.get<std::string>("filename");
            bfs::path file_path(file_name);
            if (file_path.has_parent_path()) {
                if (!bfs::exists(file_path.parent_path())) {
                    bfs::create_directories(file_path.parent_path());
                }
            }
            uint64_t file_size = child.second.get<uint64_t>("max_file_size");
            file_size = file_size > 1024 * 1024 * 1024 ? 1024 * 1024 * 1024
                                                       : file_size;  // max file size 1G
            uint64_t max_files = child.second.get<uint64_t>("max_files");
            max_files = max_files > 1000 ? 1000 : max_files;  // max file number 1000
            std::shared_ptr<spdlog::details::thread_pool> tp = nullptr;
            if (child.second.count("thread_pool")) {
                auto thread_pool_root = child.second.get_child("thread_pool");
                // limit the input parameters
                auto queue_size = thread_pool_root.get<uint64_t>("queue_size") > 1000000
                                      ? 1000000
                                      : thread_pool_root.get<uint64_t>("queue_size");
                auto thread_num =
                    thread_pool_root.get<uint64_t>("thread_number") > 10
                        ? 10
                        : static_cast<uint16_t>(thread_pool_root.get<uint64_t>("thread_number"));
                tp = std::make_shared<spdlog::details::thread_pool>(queue_size, thread_num);
            } else {
                tp = spdlog::thread_pool();
            }
            auto rotate_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
                file_name, file_size, max_files, false);
            logger_name_ += "_random"; // just make logger name uniq
            auto logger = std::make_shared<spdlog::async_logger>(
                logger_name_, rotate_sink, tp, spdlog::async_overflow_policy::block);
            if (!logger) {
                std::cerr << "FATAL: spdlog async_logger init failed." << std::endl;
                return false;
            }
            if (child.second.count("level")) {
                static std::map<std::string, spdlog::level::level_enum> string_to_level_map = {
                    {"trace", spdlog::level::level_enum::trace},
                    {"debug", spdlog::level::level_enum::debug},
                    {"info", spdlog::level::level_enum::info},
                    {"warn", spdlog::level::level_enum::warn},
                    {"error", spdlog::level::level_enum::err},
                    {"critical", spdlog::level::level_enum::critical}};
                std::string level = child.second.get<std::string>("level");
                if (string_to_level_map.find(level) != string_to_level_map.end()) {
                    logger->set_level(string_to_level_map[level]);
                }
            } else {
                logger->set_level(spdlog::level::level_enum::trace);
            }

            //logger->set_pattern("[%Y-%m-%d %H:%M:%S:%e] [p:%P/t:%t] [%n:%l] [%s:%#:%!] %v");
            logger->set_pattern("[%Y-%m-%d %H:%M:%S:%e] [p:%P/t:%t] [%s:%#:%!] %v");
            logger->flush_on(spdlog::level::debug);
            spdlog::register_logger(logger);
        }
        // check logger
        CubeNetLogger = spdlog::get(logger_name_);
        if (!CubeNetLogger) {
            std::cerr << "FATAL: No CubeNetLogger / VMLogger found." << std::endl;
            return false;
        }
    } catch (...) {
        std::cout << "FATAL: log conf file parse or logger check failed." << std::endl;
        std::cerr << "FATAL: log conf file parse or logger check failed." << std::endl;
        return false;
    }
    {
        std::cout << "Now consensus logger init" << std::endl;
        std::shared_ptr<spdlog::details::thread_pool> tp = spdlog::thread_pool();
        
        auto rotate_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>("../log/consensus.log",
                                                                                  504857600,
                                                                                  20,
                                                                                  true);
        auto logger = std::make_shared<spdlog::async_logger>("consensus",
                                                             rotate_sink,
                                                             tp,
                                                             spdlog::async_overflow_policy::block);
        if (!logger) {
            return false;
        }
        spdlog::level::level_enum log_level = spdlog::level::level_enum::debug;
        logger->set_level(log_level);
        logger->set_pattern("[%Y-%m-%d %H:%M:%S:%e] [p:%P/t:%t] [%n:%l] [%s:%#:%!] %v");
        logger->flush_on(log_level);
        spdlog::register_logger(logger);
        std::cout << "Set consensus logger successfully" << std::endl;
    }

    is_init_ = true;

    LOG_DEBUG("CubeNetLogging Debug");
    LOG_INFO("CubeNetLogging Info");
    LOG_WARN("CubeNetLogging Warn");
    LOG_ERROR("CubeNetLogging Error");
    return true;
}

void CubeNetLogging::DestroyLogging() {
    if (__sync_fetch_and_add(&destroy_count_, 1) > 0) {
        return;
    }
    spdlog::details::registry::instance().flush_all();
    spdlog::shutdown();
    spdlog::drop_all();
    CubeNetLogger = nullptr;
}

bool CubeNetLogging::ExistLogger(const std::string &log_name) {
    return spdlog::get(log_name) != nullptr;
}

void CubeNetLogging::Setloglevel(const std::string &log_name, CUBENET_LOG_LEVELS level) {
    auto logger = spdlog::get(log_name);
    // update level if exists, or do nothing
    if (logger != nullptr) {
        logger->set_level(CubeNetLogging::level_maps_[level]);
    }
}

bool CubeNetLogging::Getloglevel(const std::string &log_name, spdlog::level::level_enum &level) {
    // return log_name_ by default
    bool b_success = false;
    std::shared_ptr<spdlog::logger> logger = spdlog::get(logger_name_);
    if (logger != nullptr) {
        level = logger->level();
        b_success = true;  // get log level successfully
    }
    return b_success;
}

std::shared_ptr<spdlog::logger> CubeNetLogging::GetLogger(const std::string &log_name) {
    return spdlog::get(log_name);
}

const std::shared_ptr<spdlog::logger>& CubeNetLogging::RetrieveCubeNetLogger() { return CubeNetLogger; }

}  // namespace demo 
