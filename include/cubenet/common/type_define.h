// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_COMMON_TYPE_DEFINE_H_
#define CUBE_NET_COMMON_TYPE_DEFINE_H_

#include <array>
#include <condition_variable>
#include <memory>
#include <map>
#include <set>
#include <unordered_set>
#include <vector>
#include <string>
#include <mutex>
#include <thread>

#include <boost/asio.hpp>
#include <boost/functional/hash.hpp>
#include <boost/multiprecision/cpp_int.hpp>

#include "include/cubenet/common/array_helper.h"

namespace cubenet {

// ArrayHelper
using u256 = boost::multiprecision::uint256_t;

using h32 = ArrayHelper<4>;
using h64 = ArrayHelper<8>;
using h96 = ArrayHelper<12>;
using h160 = ArrayHelper<20>;
using h256 = ArrayHelper<32>;
using h512 = ArrayHelper<64>;
using h520 = ArrayHelper<65>;
using h2048 = ArrayHelper<256>;

using Identity = h256;
using PrivateKey = bytes;
using PublicKey = bytes;
using Signature = bytes;

using NodeId = h256;

using Mutex = std::mutex;
using RecursiveMutex = std::recursive_mutex;
using Condition = std::condition_variable;

using Guard = std::lock_guard<std::mutex>;
using UniqueGuard = std::unique_lock<std::mutex>;
using RecursiveGuard = std::lock_guard<std::recursive_mutex>;

using IoContext = boost::asio::io_context;
using Duration = boost::asio::steady_timer::duration;
using TimePoint = boost::asio::steady_timer::time_point;

} // end namespace cubenet

#endif   // CUBE_NET_COMMON_TYPE_DEFINE_H_
