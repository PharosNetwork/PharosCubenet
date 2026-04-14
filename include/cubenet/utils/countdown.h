// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_UTILS_COUNTDOWN_H_
#define CUBE_NET_UTILS_COUNTDOWN_H_

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

#include "include/cubenet/utils/macro_helper.h"

namespace cubenet {

using Mutex = std::mutex;
using RecursiveMutex = std::recursive_mutex;
using Condition = std::condition_variable;

using Guard = std::lock_guard<std::mutex>;
using ScopedLock = std::scoped_lock<std::mutex>;
using UniqueGuard = std::unique_lock<std::mutex>;
using RecursiveGuard = std::lock_guard<std::recursive_mutex>;

class CountDownLatch {
  public:
    explicit CountDownLatch(int count);
    ~CountDownLatch() = default;
    void Wait();
    void CountDown();
    int GetCount() const;

  protected:
    mutable Mutex mutex_;
    Condition condition_;
    std::atomic_int count_;
};
POINTER(CountDownLatch)

class CountDownLatchGuard {
  public:
    explicit CountDownLatchGuard(CountDownLatch& latch) : latch_(latch) {}

    ~CountDownLatchGuard() {
        latch_.CountDown();
    }

  private:
    CountDownLatch& latch_;
};

class DynamicCountDownLatch : public CountDownLatch {
  public:
    explicit DynamicCountDownLatch(int count);
    ~DynamicCountDownLatch() = default;
    int FetchAdd(int val);
    int Increment();
};

}  // namespace cubenet

#endif  // CUBE_NET_UTILS_COUNTDOWN_H_
