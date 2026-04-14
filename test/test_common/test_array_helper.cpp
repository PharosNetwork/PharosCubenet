// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <iostream>
#include <string>

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>

#include "include/cubenet/common/array_helper.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/common/conversion.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

BOOST_AUTO_TEST_SUITE(ArrayHelperTests)

BOOST_AUTO_TEST_CASE(ArrayHelper_Test0) {

    CUBE_LOG_DEBUG("run case begin ArrayHelper_Test0");

    std::cout << "run case begin ArrayHelper_Test0" << std::endl;
    h256 h1;
    h256 h2(0);
    h256 h3(1);
    h256 h4(0x1ffffffff);
    h256 h5(u256(0x1ffffff));

    cubenet::bytes b{0x12, 0x34, 0x56, 0x78, 0x90};
    h256 h6(b);
    auto arg_cbr = bytesConstRef(b);
    h256 h7(arg_cbr);
    auto arg_br = bytesRef(b);
    h256 h8(arg_br);

    h160 h0(b);
    h256 h9(h0);

    cubenet::bytes c(32);
    for (cubenet::byte i = 0; i < 32; ++i) {
        c[i] = i;
    }
    h256 h10(c.data(), true);

    std::string s(c.begin(), c.end());
    h256 h11(s);
    h256 h12;
    h12.assign(c.data(), 32);

    std::string abridged_s = h12.abridged();

    bool b1 = (bool)h1;
    (void)b1;
    h256 h13 = h12;
    (void)h13;
    u256 u = (u256)h5;
    (void)u;

    h256 h14(0x01);
    h256 h15(0x12);
    h256 h16 = h14;
    h16 |= h15;
    h256 h17(h16);
    BOOST_CHECK(h16 == h17);

    u256 uu;
    h256 h18(uu);
    auto h888 = u256(h18);

    bytes b19(32);
    h256 h19(b19);

    BOOST_CHECK(h19.begin());
    BOOST_CHECK(h19.end());
    BOOST_CHECK(h19.data());

    bool b2 = !(h14 == h15);
    bool b3 = h14 != h15;
    bool b4 = h14 < h15;
    bool b5 = h14 > h15;
    bool b6 = h14 >= h15;
    bool b7 = h14 < h15;
    bool b8 = h14 <= h15;
    (void)b2;
    (void)b3;
    (void)b4;
    (void)b5;
    (void)b6;
    (void)b7;
    (void)b8;

    cubenet::byte t0 = h14[31];
    (void)t0;
    const cubenet::byte& t1 = h14[31];
    (void)t1;

    cubenet::byte* p0 = h14.data();
    (void)p0;
    cubenet::bytes v0 = h14.asBytes();
    BOOST_CHECK(!v0.empty());

    bool b9 = h16.contains(h14);
    (void)b9;
    std::string s2 = h16.hex();
    BOOST_CHECK(!s2.empty());
    bytesRef r0 = h16.ref();
    (void)r0;
    bytesRef cr0 = h16.ref();
    (void)cr0;

    h16.clear();

    std::cout << toHex(h15) << std::endl;
    std::cout << h15 << std::endl;

    std::unordered_set<h512> us0;
    us0.insert(h512(1));
    std::unordered_set<h256> us1;
    us0.insert(h256(1));
    std::unordered_set<h160> us2;
    us0.insert(h160(1));

    std::cout << "run case end ArrayHelper_Test0" << std::endl;

    CUBE_LOG_DEBUG("run case end ArrayHelper_Test0");
}

BOOST_AUTO_TEST_CASE(ArrayHelper_Test1) {

    CUBE_LOG_DEBUG("run case begin ArrayHelper_Test1");

    std::cout << "run case begin ArrayHelper_Test1" << std::endl;
    
    using MyArrayHelper = ArrayHelper<64>;

    {
        auto ah1 = std::make_shared<MyArrayHelper>();
        auto ah2 = std::make_shared<MyArrayHelper>(u256(0x1ffffff));
        BOOST_CHECK(u256(*ah2) > 0);

        auto ah3 = std::make_shared<MyArrayHelper>(*ah2);

        const MyArrayHelper ah2_item = *ah2;
        const MyArrayHelper ah3_item = *ah2;
        BOOST_CHECK(ah2_item == ah3_item);

        cubenet::bytes b{0x12, 0x34, 0x56, 0x78, 0x90};
        auto ah4 = std::make_shared<MyArrayHelper>(b);
        auto ah5 = std::make_shared<MyArrayHelper>(uint64_t(123483043423));
        bytesConstRef constb(b);
        auto ah6 = std::make_shared<MyArrayHelper>(constb);
        auto arg_br = bytesRef(b);
        auto ah7 = std::make_shared<MyArrayHelper>(arg_br);
        auto ah8 = std::make_shared<MyArrayHelper>(uint64_t(113483043423));

        const MyArrayHelper ah7_item = *ah7;
        const MyArrayHelper ah8_item = *ah8;
        BOOST_CHECK(ah7_item < ah8_item);

        const auto bg = ah8->begin();
        BOOST_CHECK(bg);
        const auto ed = ah8->end();
        BOOST_CHECK(ed);
        cubenet::byte* bdata = ah8->data();
        BOOST_CHECK(bdata);
        const cubenet::byte* d = ah8->data();
        BOOST_CHECK(d);
        cubenet::bytes asb = ah8->asBytes();
        BOOST_CHECK(asb.size() > 0);
        BOOST_CHECK(ah8->hex().size() > 0);

        bytesRef ref = ah8->ref();
        BOOST_CHECK(!ref.empty());
        bytesConstRef cref = ah8->ref();
        BOOST_CHECK(!cref.empty());

        ah1->clear();
        ah2->clear();
        ah8->clear();
    }



    std::cout << "run case end ArrayHelper_Test1" << std::endl;

    CUBE_LOG_DEBUG("run case end ArrayHelper_Test1");
}

BOOST_AUTO_TEST_SUITE_END()
