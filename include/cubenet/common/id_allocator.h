// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_COMMON_ID_ALLOCATOR_H_
#define CUBE_NET_COMMON_ID_ALLOCATOR_H_

#include <atomic>

#include <boost/serialization/singleton.hpp>

namespace cubenet {

class UniqueIdAllocator : public boost::serialization::singleton<UniqueIdAllocator> {
public:
    UniqueIdAllocator() = default;
    ~UniqueIdAllocator() = default;

public:
    uint64_t Id() {
        return ++s_id;
    }

private:
    std::atomic<uint64_t> s_id{0};
};

class UniqueId32Allocator : public boost::serialization::singleton<UniqueId32Allocator> {
public:
    UniqueId32Allocator() = default;
    ~UniqueId32Allocator() = default;

public:
    uint32_t Id() {
        return ++s_id;
    }

private:
   std::atomic<uint32_t> s_id{0};
};

}  // namespace cubenet

#endif  // CUBE_NET_COMMON_ID_ALLOCATOR_H_
