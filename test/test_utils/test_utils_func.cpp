// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <iostream>
#include <string>

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>

#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

BOOST_AUTO_TEST_SUITE(UtilsFuncTests)

BOOST_AUTO_TEST_CASE(UtilsFuncTestsIsIPv4) {

    CUBE_LOG_DEBUG("run case begin UtilsFuncTestsIsIPv4");

    std::cout << "run case begin UtilsFuncTestsIsIPv4" << std::endl;

    auto ip_v4_str = std::string("127.0.0.1");
    auto ip_v4_error1 = std::string("127.0.0.1.1");
    auto ip_v4_error2 = std::string("www.baidu.com");
    auto ip_v4_error3 = std::string("2001:0db8:85a3:0000:0000:8a2e:0370:7334");

    BOOST_CHECK(isIPv4(ip_v4_str));
    BOOST_CHECK(!isIPv4(ip_v4_error1));
    BOOST_CHECK(!isIPv4(ip_v4_error2));
    BOOST_CHECK(!isIPv4(ip_v4_error3));

    std::cout << isIPv4(ip_v4_str) << isIPv4(ip_v4_error1) << isIPv4(ip_v4_error2) << isIPv4(ip_v4_error3) << std::endl;


    std::cout << "run case end UtilsFuncTestsIsIPv4" << std::endl;

    CUBE_LOG_DEBUG("run case end UtilsFuncTestsIsIPv4");
}

BOOST_AUTO_TEST_CASE(UtilsFuncTestsIsIPv6) {

    CUBE_LOG_DEBUG("run case begin UtilsFuncTestsIsIPv6");

    std::cout << "run case begin UtilsFuncTestsIsIPv6" << std::endl;

    auto ip_v6_str = std::string("2001:0db8:85a3:0000:0000:8a2e:0370:7334");
    auto ip_v6_error1 = std::string("2001:0db8:85a3:0000:0000:8a2e:0370:7334:1");
    auto ip_v6_error2 = std::string("www.baidu.com");
    auto ip_v6_error3 = std::string("127.0.0.1");

    std::cout << isIPv6(ip_v6_str) << isIPv6(ip_v6_error1) << isIPv6(ip_v6_error2) << isIPv6(ip_v6_error3) << std::endl;

    BOOST_CHECK(isIPv6(ip_v6_str));
    BOOST_CHECK(!isIPv6(ip_v6_error1));
    BOOST_CHECK(!isIPv6(ip_v6_error2));
    BOOST_CHECK(!isIPv6(ip_v6_error3));

    std::cout << "run case end UtilsFuncTestsIsIPv6" << std::endl;

    CUBE_LOG_DEBUG("run case end UtilsFuncTestsIsIPv6");
}

BOOST_AUTO_TEST_CASE(UtilsFuncTestsIsDomain) {

    CUBE_LOG_DEBUG("run case begin UtilsFuncTestsIsDomain");

    std::cout << "run case begin UtilsFuncTestsIsDomain" << std::endl;

    // auto ip_domain_str = std::string("www.baidu.com");
    auto ip_domain_error1 = std::string("127.0.0.1");
    auto ip_domain_str = std::string("chaindomain1.com");

    std::cout << "ip_domain_str:" << ip_domain_str << std::endl;
    std::cout << "ip_domain_error1:" << ip_domain_error1 << std::endl;

    BOOST_CHECK(isDomain(ip_domain_str));
    BOOST_CHECK(!isDomain(ip_domain_error1));

    std::cout << "run case end UtilsFuncTestsIsDomain" << std::endl;

    CUBE_LOG_DEBUG("run case end UtilsFuncTestsIsDomain");
}

BOOST_AUTO_TEST_CASE(UtilsFuncTestsResolveDomainIPv4) {

    CUBE_LOG_DEBUG("run case begin UtilsFuncTestsResolveDomainIPv4");

    std::cout << "run case begin UtilsFuncTestsResolveDomainIPv4" << std::endl;

    auto ip_domain_str = std::string("www.baidu.com");
    auto ip_domain_error_str = std::string("www.baidu.com1111");

    auto domain_ip = resolveDomainIPv4(ip_domain_str);
    std::cout << "domain_ip:" << domain_ip << std::endl;

    auto domain_ip_error = resolveDomainIPv4(ip_domain_error_str);
    std::cout << "domain_ip_error:" << domain_ip_error << std::endl;

    BOOST_CHECK(domain_ip.size() > 0);
    BOOST_CHECK(domain_ip_error.size() == 0);

    std::cout << "run case end UtilsFuncTestsResolveDomainIPv4" << std::endl;

    CUBE_LOG_DEBUG("run case end UtilsFuncTestsResolveDomainIPv4");
}

BOOST_AUTO_TEST_SUITE_END()
