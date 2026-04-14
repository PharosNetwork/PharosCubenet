// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include <iostream>
#include <string>

#include <boost/filesystem.hpp>
#include <boost/regex.hpp>
#include <boost/test/unit_test.hpp>

#include "include/cubenet/bloom_filter/bloom_filter.h"
#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;

class BloomFilterExt: public BloomFilter {
  public:
    explicit BloomFilterExt(const BloomParameters& p) : BloomFilter(p) {
    }
    void testFunc() {
      generate_unique_salt();
    }
};

BOOST_AUTO_TEST_SUITE(BloomFilterTests)

BOOST_AUTO_TEST_CASE(BloomFilterTestsTest1) {

    CUBE_LOG_DEBUG("run case begin BloomFilterTestsTest1");

    std::cout << "run case begin BloomFilterTestsTest1" << std::endl;


    auto bloom_param1 = std::make_shared<BloomParameters>();
    BOOST_CHECK(bloom_param1);
    bloom_param1->projected_element_count_ = 100;
    bloom_param1->false_positive_probability_ = 0.01;
    bloom_param1->random_seed_ = 0xA5A6A5A5;
    bloom_param1->optimal_parameters_.table_size_ = 100;

    auto bloom_param2 = std::make_shared<BloomParameters>();
    BOOST_CHECK(bloom_param2);
    bloom_param2->projected_element_count_ = 200;
    bloom_param2->false_positive_probability_ = 0.1;
    bloom_param2->random_seed_ = 0xA5A6A5A5;

    BOOST_CHECK(bloom_param1 != bloom_param2);
    BOOST_CHECK(bloom_param2->compute_optimal_parameters());

    BloomParameters bloom_param3;
    bloom_param3.projected_element_count_ = 300;
    bloom_param3.false_positive_probability_ = 0.01;
    bloom_param3.random_seed_ = 0xA5A6A5A5;
    bool s = !bloom_param3;
    BOOST_CHECK(!s);
    bloom_param3.compute_optimal_parameters();

    // Instantiate Bloom Filter
    BloomFilter filter1(bloom_param3);
    filter1.insert(std::string("node0"));
    filter1.insert(std::string("node1"));
    filter1.insert(std::string("node2"));
    filter1.insert(std::string("node2"));
    filter1.insert(std::string("node3"));
    filter1.insert(std::string("node3"));
    filter1.insert(std::string("node4"));
    for (uint32_t i = 0; i < 700; ++i) {
        filter1.insert(RandomString(RandomUint32() % 100 + 100));
    }
    BOOST_CHECK(filter1.size() > 0);

    bloom_param3.optimal_parameters_.number_of_hashes_ = 129;
    BloomFilter filter2(bloom_param3);
    filter2.insert(std::string("node0"));
    filter2.insert(std::string("node1"));
    filter2.insert(std::string("node2"));
    filter2.insert(std::string("node2"));
    filter2.insert(std::string("node3"));
    filter2.insert(std::string("node3"));
    filter2.insert(std::string("node4"));
    BOOST_CHECK(filter2.size() > 0);

    std::cout << "run case end BloomFilterTestsTest1" << std::endl;

    CUBE_LOG_DEBUG("run case end BloomFilterTestsTest1");
}

BOOST_AUTO_TEST_CASE(BloomFilterTestsTest2) {

    CUBE_LOG_DEBUG("run case begin BloomFilterTestsTest2");

    std::cout << "run case begin BloomFilterTestsTest2" << std::endl;


    auto bloom_param1 = std::make_shared<BloomParameters>();
    BOOST_CHECK(bloom_param1);
    bloom_param1->projected_element_count_ = 100;
    bloom_param1->false_positive_probability_ = 0.01;
    bloom_param1->random_seed_ = 0xA5A6A5A5;
    bloom_param1->optimal_parameters_.table_size_ = 100;

    auto bloom_param2 = std::make_shared<BloomParameters>();
    BOOST_CHECK(bloom_param2);
    bloom_param2->projected_element_count_ = 200;
    bloom_param2->false_positive_probability_ = 0.1;
    bloom_param2->random_seed_ = 0xA5A6A5A5;

    BOOST_CHECK(bloom_param1 != bloom_param2);
    BOOST_CHECK(bloom_param2->compute_optimal_parameters());

    BloomParameters bloom_param3;
    bloom_param3.projected_element_count_ = 300;
    bloom_param3.false_positive_probability_ = 0.01;
    bloom_param3.random_seed_ = 0xA5A6A5A5;
    bool s = !bloom_param3;
    BOOST_CHECK(!s);
    bloom_param3.compute_optimal_parameters();

    // Instantiate Bloom Filter
    BloomFilterExt filter1(bloom_param3);
    filter1.insert(std::string("node0"));
    filter1.insert(std::string("node1"));
    filter1.insert(std::string("node2"));
    filter1.insert(std::string("node2"));
    filter1.insert(std::string("node3"));
    filter1.insert(std::string("node3"));
    filter1.insert(std::string("node4"));
    for (uint32_t i = 0; i < 700; ++i) {
        filter1.insert(RandomString(RandomUint32() % 100 + 100));
    }
    filter1.testFunc();
    BOOST_CHECK(filter1.size() > 0);

    bloom_param3.optimal_parameters_.number_of_hashes_ = 129;
    BloomFilter filter2(bloom_param3);
    filter2.insert(std::string("node0"));
    filter2.insert(std::string("node1"));
    filter2.insert(std::string("node2"));
    filter2.insert(std::string("node2"));
    filter2.insert(std::string("node3"));
    filter2.insert(std::string("node3"));
    filter2.insert(std::string("node4"));
    BOOST_CHECK(filter2.size() > 0);

    std::cout << "run case end BloomFilterTestsTest1" << std::endl;

    CUBE_LOG_DEBUG("run case end BloomFilterTestsTest2");
}

BOOST_AUTO_TEST_SUITE_END()
