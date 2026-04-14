// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <unistd.h>

#include <boost/test/unit_test.hpp>
#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_utils/test_utils.h"
#include "src/schema/cubenet.ssz.h"

using namespace cubenet;

struct test_message_handler_fixture {
    test_message_handler_fixture() {
        std::cout << "call test_message_handler_fixture() ..." << std::endl;
    }

    ~test_message_handler_fixture() {
        std::cout << "call ~test_message_handler_fixture() ..." << std::endl;
    }

public:
public:
};

BOOST_FIXTURE_TEST_SUITE(MessageHandlerManagerTests, test_message_handler_fixture)

BOOST_AUTO_TEST_CASE(MessageHandlerManagerTestsAll) {

    CUBE_LOG_DEBUG("run case begin MessageHandlerManagerTestsAll");

    std::cout << "run case begin MessageHandlerManagerTestsAll" << std::endl;

    auto msg_handler = std::make_shared<MessageHandlerManager>();

    auto handler = [](std::shared_ptr<DeliverSession> session,
                      const std::shared_ptr<types::TransportMessage>& message) -> void {
        std::cout << "this is message handler" << std::endl;
    };
    BOOST_CHECK((msg_handler->RegisterMessageHandler(0, handler)));
    BOOST_CHECK(!(msg_handler->RegisterMessageHandler(0, handler)));
    BOOST_CHECK(!(msg_handler->RegisterMessageHandler(MessageType::kMaxType + 1, handler)));
    BOOST_CHECK(!(msg_handler->UnRegisterMessageHandler(MessageType::kMaxType + 1)));
    BOOST_CHECK((msg_handler->UnRegisterMessageHandler(0)));
    BOOST_CHECK((msg_handler->UnRegisterAllMessageHandler()));

    msg_handler = nullptr;

    std::cout << "run case end MessageHandlerManagerTestsAll" << std::endl;

    CUBE_LOG_DEBUG("run case end MessageHandlerManagerTestsAll");
}

BOOST_AUTO_TEST_SUITE_END()
