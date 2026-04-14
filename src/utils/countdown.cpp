// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/countdown.h"

namespace cubenet {

CountDownLatch::CountDownLatch(int count) : mutex_(), count_(count) {}

void CountDownLatch::Wait() {
    UniqueGuard lock(mutex_);
    while (count_ > 0) {
        condition_.wait(lock);
    }
}

void CountDownLatch::CountDown() {
    UniqueGuard lock(mutex_);
    --count_;
    if (count_ <= 0) {
        condition_.notify_all();
    }
}

int CountDownLatch::GetCount() const {
    UniqueGuard lock(mutex_);
    return count_;
}

DynamicCountDownLatch::DynamicCountDownLatch(int count) : CountDownLatch(count) {}

int DynamicCountDownLatch::FetchAdd(int val) {
    return count_.fetch_add(val, std::memory_order_relaxed);
}

int DynamicCountDownLatch::Increment() {
    return FetchAdd(1);
}

}  // namespace cubenet
