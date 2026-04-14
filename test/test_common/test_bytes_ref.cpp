// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>
#include <iostream>
#include <string>

#include "include/cubenet/common/bytes_ref.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/conversion.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

BOOST_AUTO_TEST_SUITE(BytesRefTests)

BOOST_AUTO_TEST_CASE(BytesRefTest_0) {

    CUBE_LOG_DEBUG("run case begin BytesRefTest_0");

    std::cout << "run case begin BytesRefTest_0" << std::endl;
    cubenet::bytes b(32);
    for (int i = 0; i < 32; ++i) {
        b[i] = i;
    }
    std::string s(b.begin(), b.end());

    bytes_ref_base brb(b);
    bytesRef br6(brb);

    bytesRef br0;
    bytesRef br1(b.data(), b.size());
    bytesRef br2(b);
    bytesRef br3(&b);
    bytesRef br4(s);
    bytesRef br5(&s);
    bool b1 = (br1 == br2);
    bool b2 = (br1 != br2);
    BOOST_CHECK(b1);
    BOOST_CHECK(!b2);
    cubenet::byte* d = br1.data();
    const cubenet::byte* cd = br1.data();
    cubenet::byte bi = br1[0];
    BOOST_CHECK(*d == 0);
    BOOST_CHECK(*cd == 0);
    BOOST_CHECK(bi == 0);
    // const cubenet::byte& bi = br1[0];

    cubenet::byte* begin_br = br1.begin();
    const cubenet::byte* begin_cbr = br1.begin();
    cubenet::byte* end_br = br1.end();
    const cubenet::byte* end_cbr = br1.end();
    BOOST_CHECK(end_br == begin_br + br1.size());
    BOOST_CHECK(end_cbr == begin_cbr + br1.size());

    auto re_br = bytesRef(b);
    br1.reset();
    br1.reset(b.data(), b.size());
    br1.reset(re_br);

    br1.retarget(b.data(), b.size());
    br1.retarget(re_br);
    br1.cropped(1, 2);
    br1.cropped(1);

    cubenet::bytes dst_cp(32);
    cubenet::bytes dst_pop(64);
    bytes_ref dst_cpp(dst_cp);
    bytes_ref dst_popp(dst_pop);
    br1.copyTo(dst_cpp);
    br1.populate(dst_popp);

    bytesConstRef bcr0;
    bytesConstRef bcr1(b.data(), b.size());
    bytesConstRef bcr2(b);
    bytesConstRef bcr3(&b);
    bytesConstRef bcr4(s);
    bytesConstRef bcr5(&s);
    bytesConstRef bcr6(brb);

    const cubenet::byte* cbegin_cbr = bcr1.begin();
    const cubenet::byte* cend_cbr = bcr1.end();
    BOOST_CHECK(cend_cbr == cbegin_cbr + bcr1.size());

    auto cre_br = bytesConstRef(b);
    bcr1.reset();
    bcr1.reset(b.data(), b.size());
    bcr1.reset(cre_br);

    bcr1.retarget(b.data(), b.size());
    bcr1.retarget(cre_br);
    bcr1.cropped(1, 2);
    bcr1.cropped(1);

    cubenet::bytes cdst_cp(32);
    cubenet::bytes cdst_pop(64);
    bytes_ref cdst_cpp(cdst_cp);
    bytes_ref cdst_popp(cdst_pop);
    bcr1.copyTo(cdst_cpp);
    bcr1.populate(cdst_popp);

    std::cout << "run case end BytesRefTest_0" << std::endl;

    CUBE_LOG_DEBUG("run case end BytesRefTest_0");
}

BOOST_AUTO_TEST_SUITE_END()
