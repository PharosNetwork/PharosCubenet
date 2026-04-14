// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>
#include <iostream>
#include <string>

#include "include/cubenet/common/exceptions.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/conversion.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

#define STRING(X) #X
#define TEST_EXCEPTION(XX)                                                 \
    {                                                                      \
        try {                                                              \
            BOOST_THROW_EXCEPTION(XX());                                   \
        } catch (const MYException& e) {                                   \
            BOOST_CHECK(std::string(e.what()) == std::string(STRING(XX))); \
        }                                                                  \
    }

// base
struct MYException2 : virtual std::exception, virtual boost::exception {
    MYException2() {}
    explicit MYException2(const std::string& message) : message_(message) {}
    const char* what() const noexcept override {
        if (!message_.empty()) {
            return message_.c_str();
            ;
        } else {
            return std::exception::what();
        }
    }

private:
    std::string message_;
};

struct RevertInstruction2 : MYException2 {
    explicit RevertInstruction2(bytesConstRef&& output)
        : MYException2("Revert instruction"), output_(std::move(output)) {}
    bytesConstRef&& output() { return std::move(output_); }

private:
    bytesConstRef output_;
};

BOOST_AUTO_TEST_SUITE(MYExceptionTests)

BOOST_AUTO_TEST_CASE(MYException_Test) {
    CUBE_LOG_DEBUG("run case begin MYException_Test");
    std::string err = "test_exception";
    try {
        BOOST_THROW_EXCEPTION(MYException(err));
    } catch (const MYException& e) {
        BOOST_CHECK(std::string(e.what()) == err);
    }
    try {
        BOOST_THROW_EXCEPTION(RLPException(err));
    } catch (const MYException& e) {
        BOOST_CHECK(std::string(e.what()) == err);
    }

    TEST_EXCEPTION(BadCast);
    TEST_EXCEPTION(BadRLP);
    TEST_EXCEPTION(OversizeRLP);
    TEST_EXCEPTION(UndersizeRLP);

    CUBE_LOG_DEBUG("run case end MYException_Test");
}

BOOST_AUTO_TEST_SUITE_END()
