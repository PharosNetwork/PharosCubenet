// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_MY_EXCEPTION_H_
#define CUBE_NET_MY_EXCEPTION_H_

#include <exception>
#include <string>
#include <utility>

#include <boost/exception/exception.hpp>
#include <boost/throw_exception.hpp>

#include "include/cubenet/common/type_define.h"

namespace cubenet {

// base
struct MYException : virtual std::exception, virtual boost::exception {
    MYException() {}
    explicit MYException(const std::string& message):message_(message) {}
    const char* what() const noexcept override {
        if (!message_.empty()) {
            return message_.c_str();;
        } else {
            return std::exception::what();
        }
    }
private:
    std::string message_;
};

// RLP
struct RLPException : MYException { RLPException(std::string message = std::string()):MYException(message) {}};
struct BadCast : MYException { BadCast():MYException("BadCast") {} };
struct BadRLP : MYException { BadRLP():MYException("BadRLP") {} };
struct OversizeRLP : MYException { OversizeRLP():MYException("OversizeRLP") {} };
struct UndersizeRLP : MYException { UndersizeRLP():MYException("UndersizeRLP") {} };

} // end namespace cubenet

#endif    // CUBE_NET_MY_EXCEPTION_H_
