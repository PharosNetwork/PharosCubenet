// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include <chrono>
#include <map>
#include <string>

#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/utils/property.h"

using SteadyTimePoint = std::chrono::time_point<std::chrono::steady_clock>;
class Metrics {
  public:
    Metrics() = default;
    ~Metrics() = default;
    static void InitCetina(const cubenet::Properties& props);
    static void UninitCetina();
    static double GetDuration(const SteadyTimePoint& start);
    static uint32_t GetDurationMS(const uint32_t& start);
    static double GetDurationMS(const SteadyTimePoint& start);
    static std::string GetLocalIP();
  public:
    static bool enable_cetina_;
};
