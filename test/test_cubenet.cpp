// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#define BOOST_TEST_MODULE cubenet_test
#define BOOST_TEST_NO_MAIN

#include <unistd.h>

#include <boost/test/included/unit_test.hpp>
#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/program_options.hpp>

#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_utils/test_utils.h"

void SetDefaultOrCLocale() {
#if __unix__
    if (!std::setlocale(LC_ALL, "")) {
        setenv("LC_ALL", "C", 1);
    }
#endif
}

int main(int argc, char* argv[]) {
    SetDefaultOrCLocale();


    // init log
    test::CUBENET_INIT_LOG(log_config);
    std::shared_ptr<cubenet::Logger> logger = std::make_shared<cubenet::CubeLogger>();
    cubenet::LogUtil::SetLogger(logger);

    auto fake_init = [](int, char*[]) -> boost::unit_test::test_suite* { return nullptr; };
    //int result = boost::unit_test::unit_test_main(fake_init, argc, const_cast<char**>(argv));
    int result = boost::unit_test::unit_test_main(fake_init, argc, argv);

    // destroy log
    //test::CubeNetLogging::get_mutable_instance().DestroyLogging();

    return result;
}
