// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_STATUS_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_STATUS_H_

#include <cstdint>

#include <string>
#include "include/cubenet/common/error_code.h"

namespace cubenet {
namespace mycrypto {

#define STATUS(code, msg) \
    Status(code, "[%s:%d] %s", crypto_basename((char*)__FILE__), __LINE__, msg)  // NOLINT

#define STACKED_STATUS(code, status_) \
    Status(code, "[%s:%d]", crypto_basename((char*)__FILE__), __LINE__) + status_  // NOLINT
const char* crypto_basename(const char* path);

class Status {
public:
    // Creates an OK status
    Status();
    explicit Status(ErrorCode);

    // Make a Status from the specified error and message.
    Status(ErrorCode, std::string const &error_msg);
    Status(ErrorCode code, const char *fmt, ...);

    Status &operator=(const Status &other);

    // Some pre-defined Status objects
    static const Status &OK;
    static const Status &UNKNOWN;

    // Accessors
    bool ok() const {
        return error_code_ == ErrorCode::SUCCESS;
    }

    uint32_t error_code() const {
        return error_code_;
    }

    ErrorCode CanonicalCode() const {
        return error_code_;
    }

    const std::string &error_message() const {
        return error_msg_;
    }

    bool operator==(const Status &other) const;

    bool operator!=(const Status &other) const;

    Status& operator+(const Status &other);

    // NoOp
    void IgnoreError() const {
    }

    std::string ToString() const;

private:
    ErrorCode error_code_;
    std::string error_msg_;
};

inline bool Status::operator==(const Status& other) const {
    return (this->error_code_ == other.error_code_) && (this->error_msg_ == other.error_msg_);
}

inline bool Status::operator!=(const Status& other) const {
    return !(*this == other);
}

} // namespace mycrypto
} // namespace cubenet

#endif // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_STATUS_H_
