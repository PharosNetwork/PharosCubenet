// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include <iostream>
#include <fstream>
#include <string>

#include <boost/test/unit_test.hpp>

#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"
#include "test/test_utils/test_utils.h"
#include "include/cubenet/common/const_define.h"
#include <third_party/cityhash/city.h>
// #include <third_party/farmhash/farmhash.h>

using namespace std;
using namespace cubenet;
BOOST_AUTO_TEST_SUITE(HashTests)

// using uint128_t = NAMESPACE_FOR_HASH_FUNCTIONS::uint128_t;

BOOST_AUTO_TEST_CASE(HashTestsCityHash) {
    CUBE_LOG_DEBUG("run case begin HashTestsCityHash");

    std::string random_str = RandomString(1024);

    uint32_t hash32 = CityHash32(random_str.data(), random_str.size());
    uint64_t hash64 = CityHash64(random_str.data(), random_str.size());

    // inline uint64 Uint128Low64(const uint128& x) { return x.first; }
    // inline uint64 Uint128High64(const uint128& x) { return x.second; }
    // Calculate 128-bit hash
    uint128 hash128 =  CityHash128(random_str.data(), random_str.size());

    std::cout << hash32 << std::endl;
    std::cout << hash64 << std::endl;
    std::cout << Uint128High64(hash128) << Uint128Low64(hash128) << std::endl;

    CUBE_LOG_DEBUG("run case end SnappyCompressTest");
}

BOOST_AUTO_TEST_CASE(HashTestsCityHashBench) {

    CUBE_LOG_DEBUG("run case begin HashTestsCityHashBench");

    std::cout << "run case begin HashTestsCityHashBench" << std::endl;

    auto boost_hash_callback = [](bool use_uint64, bool more_random)-> std::string {
        uint32_t total_count = 0;
        uint32_t ii = 50;
        uint32_t jj = 10000;
        for (uint32_t i = 0; i < ii; ++i) {
            if (use_uint64) {
                std::map<uint64_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    boost::hash<std::string> string_hash;
                    uint64_t msg_hash = 0;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = string_hash(s);
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = string_hash(s);
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        // std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;
            } else {
                // use uint32_t 
                std::map<uint32_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    boost::hash<std::string> string_hash;
                    uint32_t msg_hash = 0;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = string_hash(s);
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = string_hash(s);
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        //std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;
            }

        }
        uint32_t avg_hash_count = total_count / ii;
        std::ostringstream oss;
        oss << "string_hash use_uint64_t:" << use_uint64 <<  " more_random:" << more_random << " found same hash, avg hash_count:" << avg_hash_count << std::endl;
        return oss.str();
    };

    auto city_hash_callback = [](uint32_t return_type, bool more_random)-> std::string {
        uint32_t total_count = 0;
        uint32_t ii = 50;
        uint32_t jj = 10000;
        for (uint32_t i = 0; i < ii; ++i) {
            if (return_type == 64) {
                std::map<uint64_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    uint64_t msg_hash = 0;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = CityHash64(s.data(), s.size());
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = CityHash64(s.data(), s.size());
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        // std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;
            } else if (return_type == 32) {
                // use uint32_t 
                std::map<uint32_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    uint32_t msg_hash = 0;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = CityHash32(s.data(), s.size());
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = CityHash32(s.data(), s.size());
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        // std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;

            } else if (return_type == 128) {
                // use uint32_t 
                std::map<uint128, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    uint128 msg_hash;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = CityHash128(s.data(), s.size());
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = CityHash128(s.data(), s.size());
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        // std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;
            }


        }
        uint32_t avg_hash_count = total_count / ii;
        std::ostringstream oss;
        oss << "cityhash return_type:" << return_type <<  " more_random:" << more_random << " found same hash, avg hash_count:" << avg_hash_count << std::endl;
        return oss.str();
    };

    // std::cout << boost_hash_callback(false, false) << std::endl;
    // std::cout << boost_hash_callback(false, true) << std::endl;
    // std::cout << boost_hash_callback(true, false) << std::endl;
    // std::cout << boost_hash_callback(true, true) << std::endl;

    // std::cout << city_hash_callback(32, false) << std::endl;
    // std::cout << city_hash_callback(32, true) << std::endl;
    // std::cout << city_hash_callback(64, false) << std::endl;
    // std::cout << city_hash_callback(64, true) << std::endl;
    // std::cout << city_hash_callback(128, false) << std::endl;
    // std::cout << city_hash_callback(128, true) << std::endl;

    std::vector<std::thread> ths;
    ths.emplace_back([&](){ std::cout << boost_hash_callback(false, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << boost_hash_callback(false, true) << std::endl;});
    ths.emplace_back([&](){ std::cout << boost_hash_callback(true, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << boost_hash_callback(true, true) << std::endl;});

    ths.emplace_back([&](){ std::cout << city_hash_callback(32, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << city_hash_callback(32, true) << std::endl;});
    ths.emplace_back([&](){ std::cout << city_hash_callback(64, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << city_hash_callback(64, true) << std::endl;});
    ths.emplace_back([&](){ std::cout << city_hash_callback(128, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << city_hash_callback(128, true) << std::endl;});

    for (auto& t : ths) {
        t.join();
    }

    std::cout << "run case end HashTestsCityHashBench" << std::endl;

    CUBE_LOG_DEBUG("run case end HashTestsCityHashBench");
}

BOOST_AUTO_TEST_CASE(HashTestsFarmHash) {
    CUBE_LOG_DEBUG("run case begin HashTestsFarmHash");
    /*

    auto hash_to_hex = [](const uint64_t* hash, size_t length) -> std::string {
        std::stringstream ss;
        for (size_t i = 0; i < length; ++i) {
            ss << std::hex << std::setw(16) << std::setfill('0') << hash[i];
        }
        return ss.str();
    };

    std::string random_str = RandomString(1024);

    uint32_t hash32 = NAMESPACE_FOR_HASH_FUNCTIONS::Hash32(random_str.data(), random_str.size());
    uint64_t hash64 = NAMESPACE_FOR_HASH_FUNCTIONS::Hash64(random_str.data(), random_str.size());

    NAMESPACE_FOR_HASH_FUNCTIONS::uint128_t hash128 = NAMESPACE_FOR_HASH_FUNCTIONS::Hash128(random_str.data(), random_str.size());
    uint64_t high64 = NAMESPACE_FOR_HASH_FUNCTIONS::Uint128High64(hash128);
    uint64_t low64 = NAMESPACE_FOR_HASH_FUNCTIONS::Uint128Low64(hash128);

    std::cout << hash32 << std::endl;
    std::cout << hash64 << std::endl;
    std::cout << high64 << low64 << std::endl;

    */
    CUBE_LOG_DEBUG("run case end HashTestsFarmHash");
}

BOOST_AUTO_TEST_CASE(HashTestsFarmHashBench) {

    CUBE_LOG_DEBUG("run case begin HashTestsFarmHashBench");

    std::cout << "run case begin HashTestsFarmHashBench" << std::endl;

    /*

    auto boost_hash_callback = [](bool use_uint64, bool more_random)-> std::string {
        uint32_t total_count = 0;
        uint32_t ii = 50;
        uint32_t jj = 10000;
        for (uint32_t i = 0; i < ii; ++i) {
            if (use_uint64) {
                std::map<uint64_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    boost::hash<std::string> string_hash;
                    uint64_t msg_hash = 0;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = string_hash(s);
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = string_hash(s);
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        // std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;
            } else {
                // use uint32_t 
                std::map<uint32_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    boost::hash<std::string> string_hash;
                    uint32_t msg_hash = 0;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = string_hash(s);
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = string_hash(s);
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        //std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;
            }

        }
        uint32_t avg_hash_count = total_count / ii;
        std::ostringstream oss;
        oss << "string_hash use_uint64_t:" << use_uint64 <<  " more_random:" << more_random << " found same hash, avg hash_count:" << avg_hash_count << std::endl;
        return oss.str();
    };

    auto farm_hash_callback = [](uint32_t return_type, bool more_random)-> std::string {
        uint32_t total_count = 0;
        uint32_t ii = 50;
        uint32_t jj = 10000;
        for (uint32_t i = 0; i < ii; ++i) {
            if (return_type == 64) {
                std::map<uint64_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    boost::hash<std::string> string_hash;
                    uint64_t msg_hash = 0;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = NAMESPACE_FOR_HASH_FUNCTIONS::Hash64(s.data(), s.size());
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = NAMESPACE_FOR_HASH_FUNCTIONS::Hash64(s.data(), s.size());
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        // std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;
            } else if (return_type == 32) {
                // use uint32_t 
                std::map<uint32_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    uint32_t msg_hash = 0;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = NAMESPACE_FOR_HASH_FUNCTIONS::Hash32(s.data(), s.size());
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = NAMESPACE_FOR_HASH_FUNCTIONS::Hash32(s.data(), s.size());
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        // std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;

            } else if (return_type == 128) {
                // use uint32_t 
                std::map<uint128_t, uint32_t> hash_map;
                uint32_t max_count = 0;
                for (uint32_t msg_id = 0; msg_id < jj; ++msg_id) {
                    uint128_t msg_hash;
                    if (more_random) {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32());
                        msg_hash = NAMESPACE_FOR_HASH_FUNCTIONS::Hash128(s.data(), s.size());
                    } else {
                        auto s = std::to_string(msg_id) + CreateNid(0) + std::to_string(RandomUint32() % 1024);
                        msg_hash = NAMESPACE_FOR_HASH_FUNCTIONS::Hash128(s.data(), s.size());
                    }

                    auto result = hash_map.insert({msg_hash, msg_id});
                    if (result.second) {
                        // insert ok, not exist
                    } else {
                        // already exist
                        // std::cout << "found same hash, old value:" << result.first->second << " new value:" << msg_id << " hash:" << result.first->first << std::endl;
                        max_count = msg_id;
                        break;
                    }
                }

                if (max_count == 0) {
                    max_count = jj;
                }
                total_count += max_count;
            }


        }
        uint32_t avg_hash_count = total_count / ii;
        std::ostringstream oss;
        oss << "farmhash return_type:" << return_type <<  " more_random:" << more_random << " found same hash, avg hash_count:" << avg_hash_count << std::endl;
        return oss.str();
    };

    // auto boost_hash_callback = [](bool use_uint64, bool more_random)-> std::string {
    // std::cout << boost_hash_callback(false, false) << std::endl;
    // std::cout << boost_hash_callback(false, true) << std::endl;
    // std::cout << boost_hash_callback(true, false) << std::endl;
    // std::cout << boost_hash_callback(true, true) << std::endl;

    // std::cout << farm_hash_callback(32, false) << std::endl;
    // std::cout << farm_hash_callback(32, true) << std::endl;
    // std::cout << farm_hash_callback(64, false) << std::endl;
    // std::cout << farm_hash_callback(64, true) << std::endl;
    // std::cout << farm_hash_callback(128, false) << std::endl;
    // std::cout << farm_hash_callback(128, true) << std::endl;

    std::vector<std::thread> ths;
    ths.emplace_back([&](){ std::cout << boost_hash_callback(false, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << boost_hash_callback(false, true) << std::endl;});
    ths.emplace_back([&](){ std::cout << boost_hash_callback(true, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << boost_hash_callback(true, true) << std::endl;});

    ths.emplace_back([&](){ std::cout << farm_hash_callback(32, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << farm_hash_callback(32, true) << std::endl;});
    ths.emplace_back([&](){ std::cout << farm_hash_callback(64, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << farm_hash_callback(64, true) << std::endl;});
    ths.emplace_back([&](){ std::cout << farm_hash_callback(128, false) << std::endl;});
    ths.emplace_back([&](){ std::cout << farm_hash_callback(128, true) << std::endl;});

    for (auto& t : ths) {
        t.join();
    }

    */

    std::cout << "run case end HashTestsFarmHashBench" << std::endl;

    CUBE_LOG_DEBUG("run case end HashTestsFarmHashBench");
}

BOOST_AUTO_TEST_SUITE_END()
