// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/crypto_status.h"

// #include <iostream>
#include <sstream>
// #include <tuple>

#include <cstdarg>    // va_start, va_end, std::va_list
#include <cstddef>    // std::size_t
#include <stdexcept>  // std::runtime_error
#include <vector>     // std::vector
#include <string>
#include <string.h>

namespace cubenet {
namespace mycrypto {

const char* crypto_basename(const char* path) {
    int32_t n = 0;
    if (!strchr(path, '/'))
        return path;
    n = strlen(path) - 1;
    while (n >= 0) {
        if (*(path + n) == '/') {
            n++;
            break;
        }
        n--;
    }
    return path + n;
}

namespace {
     // const Status& GetUnknown() {
     //    static const Status status(ErrorCode::CRYPTO_GENERIC_ERROR, "");
     //     return status;
     //   }
}  // namespace

Status::Status() : error_code_(ErrorCode::SUCCESS), error_msg_("") {
}

Status::Status(ErrorCode error) : error_code_(error), error_msg_("") {
}

Status::Status(ErrorCode error, const std::string& error_message)
        : error_code_(error), error_msg_(error_message) {
    // if (error_code_ == ErrorCode::SUCCESS) {
    //    error_msg_.clear();
    // }
}

Status::Status(ErrorCode code, const char *format, ...) : error_code_(code) {
    auto temp = std::vector<char> {};
    auto length = std::size_t {63};
    std::va_list args;
    while (temp.size() <= length) {
        temp.resize(length + 1);
        va_start(args, format);
        const auto status = std::vsnprintf(temp.data(), temp.size(), format, args);
        va_end(args);
        if (status < 0)
            throw std::runtime_error {"string formatting error"};
        length = static_cast<std::size_t>(status);
    }
    error_msg_ = std::string {temp.data(), length};
}

Status& Status::operator=(const Status& other) {
    error_code_ = other.error_code_;
    error_msg_ = other.error_msg_;
    return *this;
}

Status& Status::operator+(const Status& other) {
    error_msg_ += (" | " + other.error_msg_);
    return *this;
}

const Status& Status::OK = Status();
const Status& Status::UNKNOWN = Status(ErrorCode::CRYPTO_GENERIC_ERROR);

std::string Status::ToString() const {
#ifndef TEE_T
    if (error_code_ == ErrorCode::SUCCESS) {
        return "SUCCESS";
    }

    std::ostringstream oss;
    oss << error_code_ << ": " << error_msg_;
    return oss.str();
#else
    return std::to_string(static_cast<int>(error_code_)) + ": " + error_msg_;
#endif
}

}  // namespace mycrypto
}  // namespace cubenet
