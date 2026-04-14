// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/log/logging.h"

namespace cubenet {

std::shared_ptr<Logger> LogUtil::cube_logger_ = nullptr;

void LogUtil::SetLogger(std::shared_ptr<Logger> logger) {
    cube_logger_ = logger;
}

const std::shared_ptr<Logger>& LogUtil::GetLogger() {
    return cube_logger_;
}

}  // namespace cubenet
