// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_LOG_LOG_H_
#define CUBENET_LOG_LOG_H_

#include <inttypes.h>

#include <iostream>
#include <memory>
#include <string>
#include <execinfo.h>
#include <atomic>

#include <spdlog/fmt/bundled/printf.h>

namespace cubenet {
enum cube_level_enum : uint16_t {
    trace = 0,
    debug,
    info,
    warn,
    err,
    critical,
    off,
    n_levels,
};

class Logger {
public:
    Logger() = default;
    virtual ~Logger() = default;

public:
    virtual void log_trace(const std::string& log_str) = 0;
    virtual void log_debug(const std::string& log_str) = 0;
    virtual void log_info(const std::string& log_str) = 0;
    virtual void log_warn(const std::string& log_str) = 0;
    virtual void log_error(const std::string& log_str) = 0;
    virtual void log_fatal(const std::string& log_str) = 0;
    virtual cube_level_enum log_level() const = 0;
};

class LogUtil {
public:
    LogUtil() = default;
    virtual ~LogUtil() = default;

public:
    static void SetLogger(std::shared_ptr<Logger> logger);
    static const std::shared_ptr<Logger>& GetLogger();

private:
    static std::shared_ptr<Logger> cube_logger_;
};


#define CUBENET_LOG_HEADER \
    std::string hdr_str = fmt::sprintf("[%s:%d:%s]", __FILE__, __LINE__, __FUNCTION__);

// CUBENET_LOG_HEADER
// std::cout << hdr_str << " " << fmt::sprintf(fmt_str, ##args) << std::endl;

#ifdef ENABLE_STD_LOG
#define STD_LOG 1
#else
#define STD_LOG 0
#endif

#define CUBE_LOG_TRACE(fmt_str, args...)                                                  \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::trace >= logger->log_level())) {         \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_trace(fmt::sprintf("%s %s", hdr_str.c_str(), raw_str.c_str()));   \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define CUBE_LOG_DEBUG(fmt_str, args...)                                                  \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::debug >= logger->log_level())) {         \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_debug(fmt::sprintf("%s %s", hdr_str.c_str(), raw_str.c_str()));   \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define CUBE_LOG_INFO(fmt_str, args...)                                                   \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::info >= logger->log_level())) {          \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_info(fmt::sprintf("%s %s", hdr_str.c_str(), raw_str.c_str()));    \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define CUBE_LOG_WARN(fmt_str, args...)                                                   \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::warn >= logger->log_level())) {          \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_warn(fmt::sprintf("%s %s", hdr_str.c_str(), raw_str.c_str()));    \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define CUBE_LOG_ERROR(fmt_str, args...)                                                  \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::err >= logger->log_level())) {           \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_error(fmt::sprintf("%s %s", hdr_str.c_str(), raw_str.c_str()));   \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define CUBE_LOG_FATAL(fmt_str, args...)                                                  \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::critical >= logger->log_level())) {      \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_fatal(fmt::sprintf("%s %s", hdr_str.c_str(), raw_str.c_str()));   \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)



// for log with neighbor_table info


#define CUBE_LOG_DEBUG_TABLE(neighbor_table, fmt_str, args...)                            \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::debug >= logger->log_level())) {         \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_debug(fmt::sprintf("%s neighbor_table:%s %s",                     \
            hdr_str.c_str(), neighbor_table.c_str(), raw_str.c_str()));                   \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define CUBE_LOG_INFO_TABLE(neighbor_table, fmt_str, args...)                            \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::info >= logger->log_level())) {         \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_info(fmt::sprintf("%s neighbor_table:%s %s",                     \
            hdr_str.c_str(), neighbor_table.c_str(), raw_str.c_str()));                   \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define CUBE_LOG_WARN_TABLE(neighbor_table, fmt_str, args...)                            \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::warn >= logger->log_level())) {         \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_warn(fmt::sprintf("%s neighbor_table:%s %s",                     \
            hdr_str.c_str(), neighbor_table.c_str(), raw_str.c_str()));                   \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define CUBE_LOG_ERROR_TABLE(neighbor_table, fmt_str, args...)                            \
    do {                                                                                  \
        const auto& logger = cubenet::LogUtil::GetLogger();                               \
        if (logger && (cubenet::cube_level_enum::err >= logger->log_level())) {         \
            CUBENET_LOG_HEADER                                                            \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                 \
            logger->log_error(fmt::sprintf("%s neighbor_table:%s %s",                     \
            hdr_str.c_str(), neighbor_table.c_str(), raw_str.c_str()));                   \
        } else {                                                                          \
            if (STD_LOG) {                                                                \
                CUBENET_LOG_HEADER auto raw_str = fmt::sprintf(fmt_str, ##args);          \
                std::cout << hdr_str << " " << raw_str << std::endl;                      \
            }                                                                             \
        }                                                                                 \
    } while (false)

#define DUMP_CALL_STACK(cond, _fmt_, args...) \
  do \
  { \
    if (cond) \
    { \
      void *buffer[256]; \
      int size = backtrace(buffer, 256); \
      char **strings = backtrace_symbols(buffer, size); \
      if (NULL != strings) \
      { \
        CUBE_LOG_ERROR(_fmt_ " BackTrace Start: ", ##args); \
        for (int i = 0; i < size; i++) \
        { \
          CUBE_LOG_ERROR("BT[%d] @[%s]", i, strings[i]); \
        } \
        free(strings); \
      } else { \
          CUBE_LOG_ERROR(_fmt_ " No BackTrace ", ##args); \
      } \
    } \
  } while (false)

}  // namespace cubenet

#endif  // CUBENET_LOG_LOG_H_
