// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "test/log/cubenet_log.h"

#include "test/log/logging.h"

using namespace test;

namespace cubenet {

void CubeLogger::log_trace(const std::string& log_str) {
    LOG_TRACE("%s", log_str.c_str());
}

void CubeLogger::log_debug(const std::string& log_str) {
    LOG_DEBUG("%s", log_str.c_str());
}

void CubeLogger::log_info(const std::string& log_str) {
    LOG_INFO("%s", log_str.c_str());
}

void CubeLogger::log_warn(const std::string& log_str) {
    LOG_WARN("%s", log_str.c_str());
}

void CubeLogger::log_error(const std::string& log_str) {
    LOG_ERROR("%s", log_str.c_str());
}

void CubeLogger::log_fatal(const std::string& log_str) {
    LOG_FATAL("%s", log_str.c_str());
}

cubenet::cube_level_enum CubeLogger::log_level() const {
    if (level_ == cubenet::cube_level_enum::n_levels)
    {
        spdlog::level::level_enum level;
        CubeNetLogging::get_mutable_instance().Getloglevel(CubeNetLogName, level);
        level_ = cubenet::cube_level_enum(level);
    }
    return level_;
}

}  // namespace cubenet
