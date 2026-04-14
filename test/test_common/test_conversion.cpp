// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>
#include <iostream>
#include <string>

#include "include/cubenet/common/conversion.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/conversion.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

BOOST_AUTO_TEST_SUITE(ConversionTests)

BOOST_AUTO_TEST_CASE(Conversion_Test0) {
    CUBE_LOG_DEBUG("run case begin Conversion_Test0");
    std::cout << "run case begin Conversion_Test0" << std::endl;

    std::string s = "0123456789abcdef";
    std::string shex = "30313233343536373839616263646566";
    cubenet::bytes b(s.begin(), s.end());
    BOOST_CHECK(toHex(bytesConstRef(b)) == shex);
    BOOST_CHECK(toHex(b) == shex);
    BOOST_CHECK(toHex(s) == shex);

    std::cout << "run case end Conversion_Test0" << std::endl;
    CUBE_LOG_DEBUG("run case end Conversion_Test0");
}

BOOST_AUTO_TEST_CASE(Conversion_Test1) {
    CUBE_LOG_DEBUG("run case begin Conversion_Test1");
    std::cout << "run case begin Conversion_Test1" << std::endl;

    std::string s = "0x0123456789abcdef";
    std::string shex = "307830313233343536373839616263646566";

    cubenet::bytes b(s.begin(), s.end());
    BOOST_CHECK(toHex(bytesConstRef(b)) == shex);
    BOOST_CHECK(toHex(b) == shex);
    BOOST_CHECK(toHex(s) == shex);

    std::cout << "run case end Conversion_Test1" << std::endl;
    CUBE_LOG_DEBUG("run case end Conversion_Test1");
}

BOOST_AUTO_TEST_CASE(Conversion_Test2) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test2");

    std::cout << "run case begin Conversion_Test2" << std::endl;

    std::string s = "0X0123456789abcdef";
    std::string shex = "305830313233343536373839616263646566";
    cubenet::bytes b(s.begin(), s.end());
    BOOST_CHECK(toHex(bytesConstRef(b)) == shex);
    BOOST_CHECK(toHex(b) == shex);
    BOOST_CHECK(toHex(s) == shex);

    std::cout << "run case end Conversion_Test2" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test2");
}

BOOST_AUTO_TEST_CASE(Conversion_Test3) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test3");

    std::cout << "run case begin Conversion_Test3" << std::endl;

    std::string s = "0123456789abcdefv";
    std::string shex = "3031323334353637383961626364656676";
    cubenet::bytes b(s.begin(), s.end());
    BOOST_CHECK(toHex(bytesConstRef(b)) == shex);
    BOOST_CHECK(toHex(b) == shex);
    BOOST_CHECK(toHex(s) == shex);

    std::cout << "run case end Conversion_Test3" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test3");
}

BOOST_AUTO_TEST_CASE(Conversion_Test4) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test4");

    std::cout << "run case begin Conversion_Test4" << std::endl;

    std::string s = "0123456789abcdefvx";
    std::string shex = "303132333435363738396162636465667678";
    cubenet::bytes b(s.begin(), s.end());
    BOOST_CHECK(toHex(bytesConstRef(b)) == shex);
    BOOST_CHECK(toHex(b) == shex);
    BOOST_CHECK(toHex(s) == shex);

    std::cout << "run case end Conversion_Test4" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test4");
}

BOOST_AUTO_TEST_CASE(Conversion_Test5) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test5");

    std::cout << "run case begin Conversion_Test5" << std::endl;

    std::string s = "0123456789abcdef";
    std::string shex = "30313233343536373839616263646566";
    cubenet::bytes b(s.begin(), s.end());
    BOOST_CHECK(asString(bytesConstRef(b)) == s);
    BOOST_CHECK(asString(bytesRef(b)) == s);
    BOOST_CHECK(toHex(b) == shex);

    BOOST_CHECK(asBytes(s).size() == b.size());
    BOOST_CHECK(toHex(s) == shex);

    cubenet::bytes b1 = b;
    b1 += b;

    BOOST_CHECK(b1.size() == 2 * b.size());

    std::cout << "run case end Conversion_Test5" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test5");
}

BOOST_AUTO_TEST_CASE(Conversion_Test6) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test6");

    std::cout << "run case begin Conversion_Test6" << std::endl;

    std::string s = "0123456789abcdef";
    cubenet::bytes b{0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef};
    BOOST_CHECK(fromHex(s).size() == b.size());
    BOOST_CHECK(toHex(fromHex(s)) == toHex(b));

    std::cout << "run case end Conversion_Test6" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test6");
}

BOOST_AUTO_TEST_CASE(Conversion_Test7) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test7");

    std::cout << "run case begin Conversion_Test7" << std::endl;

    std::string s = "0x0123456789abcdef";
    cubenet::bytes b{0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef};
    BOOST_CHECK(fromHex(s).size() == b.size());
    BOOST_CHECK(toHex(fromHex(s)) == toHex(b));

    std::cout << "run case end Conversion_Test7" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test7");
}

BOOST_AUTO_TEST_CASE(Conversion_Test8) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test8");

    std::cout << "run case begin Conversion_Test8" << std::endl;

    std::string s = "0X0123456789abcdef";
    cubenet::bytes b;
    BOOST_CHECK(fromHex(s).empty());
    BOOST_CHECK(toHex(fromHex(s)) == toHex(b));

    std::cout << "run case end Conversion_Test8" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test8");
}

BOOST_AUTO_TEST_CASE(Conversion_Test9) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test9");

    std::cout << "run case begin Conversion_Test9" << std::endl;

    std::string s = "0123456789abcdefv";
    cubenet::bytes b;
    BOOST_CHECK(fromHex(s).empty());
    BOOST_CHECK(toHex(fromHex(s)) == toHex(b));

    std::cout << "run case end Conversion_Test9" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test9");
}

BOOST_AUTO_TEST_CASE(Conversion_Test10) {

    CUBE_LOG_DEBUG("run case begin Conversion_Test10");

    std::cout << "run case begin Conversion_Test10" << std::endl;

    std::string s = "0123456789abcdefvz";
    cubenet::bytes b;
    BOOST_CHECK(fromHex(s).empty());
    BOOST_CHECK(toHex(fromHex(s)) == toHex(b));

    std::cout << "run case end Conversion_Test10" << std::endl;

    CUBE_LOG_DEBUG("run case end Conversion_Test10");
}

BOOST_AUTO_TEST_SUITE_END()
