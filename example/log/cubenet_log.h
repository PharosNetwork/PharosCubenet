// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include <string>

#include "include/cubenet/log/logging.h"

namespace cubenet {

class CubeLogger : public Logger {
  public:
    CubeLogger() {}
    ~CubeLogger() {}

  public:
    void log_trace(const std::string& log_str) override;
    void log_debug(const std::string& log_str) override;
    void log_info(const std::string& log_str) override;
    void log_warn(const std::string& log_str) override;
    void log_error(const std::string& log_str) override;
    void log_fatal(const std::string& log_str) override;
    cubenet::cube_level_enum log_level() const override;
  
private:
    mutable cubenet::cube_level_enum level_{cubenet::cube_level_enum::n_levels};
};

}  // namespace cubenet
