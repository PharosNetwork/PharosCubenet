// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef EXAMPLE_LOG_LOGGING_H_
#define EXAMPLE_LOG_LOGGING_H_

#ifndef SPDLOG_ACTIVE_LEVEL
#define SPDLOG_ACTIVE_LEVEL SPDLOG_LEVEL_TRACE
#endif

#include <spdlog/fmt/bundled/printf.h>
#include <spdlog/spdlog.h>
#include <boost/serialization/singleton.hpp>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace test {

enum CUBENET_LOG_LEVELS : uint32_t {
    CUBENET_TRACE = 0,
    CUBENET_DEBUG = 1,
    CUBENET_INFO = 2,
    CUBENET_WARNING = 3,
    CUBENET_ERROR = 4,
    CUBENET_FATAL = 5
};

class CubeNetLogging : public boost::serialization::singleton<CubeNetLogging> {
   public:
    ~CubeNetLogging();

    // thread_local static std::string subnet_name_;
   public:
    bool InitLogging(const std::string& config_file);
    bool Getloglevel(const std::string& log_name, spdlog::level::level_enum& level);
    bool ExistLogger(const std::string& log_name);
    void Setloglevel(const std::string& log_name, CUBENET_LOG_LEVELS level);
    std::shared_ptr<spdlog::logger> GetLogger(const std::string& log_name);
    const std::shared_ptr<spdlog::logger>& RetrieveCubeNetLogger();
    void DestroyLogging();

   public:
    bool is_init_ = false;
    uint32_t destroy_count_ = 0;
    std::string logger_name_;
    static std::map<CUBENET_LOG_LEVELS, spdlog::level::level_enum> level_maps_;
    std::shared_ptr<spdlog::logger> CubeNetLogger = nullptr;
};

#define CUBENET_INIT_LOG(config_file) CubeNetLogging::get_mutable_instance().InitLogging(config_file)

const std::string CubeNetLogName = "cubenet";

/*
#define LOG_TRACE(fmt_str, args...)    \
    do {                               \
        const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger();    \
        if (logger && (spdlog::level::level_enum::trace >= logger->level())) {                    \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                         \
            SPDLOG_LOGGER_TRACE(logger, fmt::sprintf("%s", raw_str.c_str()));         \
        }                                                                                         \
    } while (false)

#define LOG_DEBUG(fmt_str, args...)    \
    do {                               \
        const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger();    \
        if (logger && (spdlog::level::level_enum::debug >= logger->level())) {                    \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                         \
            SPDLOG_LOGGER_DEBUG(logger, fmt::sprintf("%s", raw_str.c_str()));         \
        }                                                                                         \
    } while (false)

#define LOG_INFO(fmt_str, args...)    \
    do {                              \
        const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger();    \
        if (logger && (spdlog::level::level_enum::info >= logger->level())) {                    \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                         \
            SPDLOG_LOGGER_INFO(logger, fmt::sprintf("%s", raw_str.c_str()));         \
        }                                                                                         \
    } while (false)

#define LOG_WARN(fmt_str, args...)    \
    do {                              \
        const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger();    \
        if (logger && (spdlog::level::level_enum::warn >= logger->level())) {                    \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                         \
            SPDLOG_LOGGER_WARN(logger, fmt::sprintf("%s", raw_str.c_str()));         \
        }                                                                                         \
    } while (false)

#define LOG_ERROR(fmt_str, args...)    \
    do {                               \
        const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger();    \
        if (logger && (spdlog::level::level_enum::err >= logger->level())) {                    \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                         \
            SPDLOG_LOGGER_ERROR(logger, fmt::sprintf("%s", raw_str.c_str()));         \
        }                                                                                         \
    } while (false)

#define LOG_FATAL(fmt_str, args...)    \
    do {                               \
        const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger();    \
        if (logger && (spdlog::level::level_enum::critical >= logger->level())) {                    \
            auto raw_str = fmt::sprintf(fmt_str, ##args);                                         \
            SPDLOG_LOGGER_CRITICAL(logger, fmt::sprintf("%s", raw_str.c_str()));         \
        }                                                                                         \
    } while (false)

*/

#define LOG_TRACE(fmt_str, args...)                                                              \
    do {                                                                                         \
        try {                                                                                    \
            const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger(); \
            if (logger && (spdlog::level::level_enum::trace >= logger->level())) {               \
                auto raw_str = fmt::sprintf(fmt_str, ##args);                                    \
                SPDLOG_LOGGER_TRACE(logger, fmt::sprintf("%s", raw_str.c_str()));                \
            }                                                                                    \
        } catch (const std::exception& e) {                                                      \
            fprintf(stderr, "LOG_TRACE exception: %s\n", e.what());                              \
        } catch (...) {                                                                          \
            fprintf(stderr, "LOG_TRACE unknown exception\n");                                    \
        }                                                                                        \
    } while (false)

#define LOG_DEBUG(fmt_str, args...)                                                                \
    do {                                                                                           \
        try {                                                                                      \
            const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger(); \
            if (logger && (spdlog::level::level_enum::debug >= logger->level())) {                 \
                auto raw_str = fmt::sprintf(fmt_str, ##args);                                      \
                SPDLOG_LOGGER_DEBUG(logger, fmt::sprintf("%s", raw_str.c_str()));                  \
            }                                                                                      \
        } catch (const std::exception& e) {                                                        \
            fprintf(stderr, "LOG_DEBUG exception: %s\n", e.what());                                \
        } catch (...) {                                                                            \
            fprintf(stderr, "LOG_DEBUG unknown exception\n");                                      \
        }                                                                                          \
    } while (false)

#define LOG_INFO(fmt_str, args...)                                                               \
    do {                                                                                         \
        try {                                                                                    \
            const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger(); \
            if (logger && (spdlog::level::level_enum::info >= logger->level())) {                \
                auto raw_str = fmt::sprintf(fmt_str, ##args);                                    \
                SPDLOG_LOGGER_INFO(logger, fmt::sprintf("%s", raw_str.c_str()));                 \
            }                                                                                    \
        } catch (const std::exception& e) {                                                      \
            fprintf(stderr, "LOG_INFO exception: %s\n", e.what());                               \
        } catch (...) {                                                                          \
            fprintf(stderr, "LOG_INFO unknown exception\n");                                     \
        }                                                                                        \
    } while (false)

#define LOG_WARN(fmt_str, args...)                                                               \
    do {                                                                                         \
        try {                                                                                    \
            const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger(); \
            if (logger && (spdlog::level::level_enum::warn >= logger->level())) {                \
                auto raw_str = fmt::sprintf(fmt_str, ##args);                                    \
                SPDLOG_LOGGER_WARN(logger, fmt::sprintf("%s", raw_str.c_str()));                 \
            }                                                                                    \
        } catch (const std::exception& e) {                                                      \
            fprintf(stderr, "LOG_WARN exception: %s\n", e.what());                               \
        } catch (...) {                                                                          \
            fprintf(stderr, "LOG_WARN unknown exception\n");                                     \
        }                                                                                        \
    } while (false)

#define LOG_ERROR(fmt_str, args...)                                                              \
    do {                                                                                         \
        try {                                                                                    \
            const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger(); \
            if (logger && (spdlog::level::level_enum::err >= logger->level())) {                 \
                auto raw_str = fmt::sprintf(fmt_str, ##args);                                    \
                SPDLOG_LOGGER_ERROR(logger, fmt::sprintf("%s", raw_str.c_str()));                \
            }                                                                                    \
        } catch (const std::exception& e) {                                                      \
            fprintf(stderr, "LOG_ERROR exception: %s\n", e.what());                              \
        } catch (...) {                                                                          \
            fprintf(stderr, "LOG_ERROR unknown exception\n");                                    \
        }                                                                                        \
    } while (false)

#define LOG_FATAL(fmt_str, args...)                                                              \
    do {                                                                                         \
        try {                                                                                    \
            const auto& logger = CubeNetLogging::get_mutable_instance().RetrieveCubeNetLogger(); \
            if (logger && (spdlog::level::level_enum::critical >= logger->level())) {            \
                auto raw_str = fmt::sprintf(fmt_str, ##args);                                    \
                SPDLOG_LOGGER_CRITICAL(logger, fmt::sprintf("%s", raw_str.c_str()));             \
            }                                                                                    \
        } catch (const std::exception& e) {                                                      \
            fprintf(stderr, "LOG_FATAL exception: %s\n", e.what());                              \
        } catch (...) {                                                                          \
            fprintf(stderr, "LOG_FATAL unknown exception\n");                                    \
        }                                                                                        \
    } while (false)

}  // namespace test

#endif  // EXAMPLE_LOG_LOGGING_H_
