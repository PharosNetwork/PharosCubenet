// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <iostream>
#include <string>

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>

#include "include/cubenet/common/cubenet_buffer.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

BOOST_AUTO_TEST_SUITE(ABufferTests)

BOOST_AUTO_TEST_CASE(ABufferTests0) {

    CUBE_LOG_DEBUG("run case begin ABufferTests0");

    std::cout << "run case begin ABufferTests0" << std::endl;

    ABuffer ab1;
    BOOST_CHECK(!ab1.Buffer());
    BOOST_CHECK(!ab1.Data());
    BOOST_CHECK(!ab1.Begin());
    BOOST_CHECK(!ab1.End());

    ABuffer ab2{100};
    BOOST_CHECK(ab2.Buffer());
    BOOST_CHECK(ab2.Data());
    BOOST_CHECK(ab2.Begin());
    BOOST_CHECK(ab2.End());
    BOOST_CHECK(ab2.Left() == 0);
    BOOST_CHECK(ab2.Right() > 0);
    BOOST_CHECK(ab2.Offset());
    BOOST_CHECK(ab2.Size() == 100);
    BOOST_CHECK(ab2.ToString().size() == 100);
    BOOST_CHECK(ab2.ToBytes().size() == 100);

    uint8_t* buf = new uint8_t[100];
    std::string bufstr(100, 'a');
    std::copy(bufstr.begin(), bufstr.end(), buf);
    ABuffer ab3(buf, 100);
    BOOST_CHECK(ab3.Size() == 100);
    auto charv = ab3[0];
    BOOST_CHECK(charv == 'a');
    const auto charv2 = ab3[10];
    BOOST_CHECK(charv2 == 'a');

    uint8_t* buf2 = new uint8_t[100];
    ABuffer ab4(buf2, buf2+0, buf2 + 100, 100);
    BOOST_CHECK(ab4.Size() == 100);

    uint8_t* buf3 = new uint8_t[100];
    ABuffer ab5(buf3, buf+0, 100);

    ABuffer ab6 = std::move(ab5);
    BOOST_CHECK(ab6.Size() == 100);

    ABuffer ab7(std::move(ab6));
    BOOST_CHECK(ab7.Size() == 100);
    ab7.Free();

    ABuffer ab8;
    ABuffer ab81(100);
    ab8.Swap(ab81);
    BOOST_CHECK(ab8.Size() == 100);
    ab8.MoveOffset(1);
    ab8.ResetOffset();
    ab8.CutTail(1);
    ab8.ResetTail();
    ab8.Reset();

    uint8_t* buf4 = new uint8_t[100];
    ABuffer ab9(buf4, 100);
    ABuffer ab91(200);
    BOOST_CHECK(!ab91.IsSame(ab9));
    BOOST_CHECK(ab9.OwnBuffer());

    std::string strstr(200, 'b');
    std::vector<uint8_t> vecvec{strstr.begin(), strstr.end()};
    ABuffer ab10 =  ABuffer::FromString(strstr);
    BOOST_CHECK(ab10.Size() == 200);

    ABuffer ab11 =  ABuffer::FromBytes(vecvec);

    ABuffer ab12 = ABuffer::DeepCopy(ab11);
    ABuffer ab13 = ABuffer::ShallowCopy(ab12);
    ABuffer ab14 = ABuffer::ShallowCopy(ab12, 200);

    ABuffer ab15(100);
    ABuffer ab16(100);
    ab16 = std::move(ab15);

    BOOST_CHECK(!ab13.Hex().empty());

    std::cout << "run case end ABufferTests0" << std::endl;

    CUBE_LOG_DEBUG("run case end ABufferTests0");
}

BOOST_AUTO_TEST_SUITE_END()
