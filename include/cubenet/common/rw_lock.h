// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_COMMON_RW_LOCK_H_
#define CUBE_NET_COMMON_RW_LOCK_H_

#include <condition_variable>
#include <mutex>

namespace cubenet {

class ReadWriteLock {
public:
    ReadWriteLock() {}
    ~ReadWriteLock() = default;
    void LockRead() {
        std::unique_lock<std::mutex> lock(mutex_rw_);
        if (write_cnt_ > 0) {
            try {
                read_condv_.wait(lock, [=] { return 0 == write_cnt_; });
            } catch (...) {  // until c++ 14;
                ++read_cnt_;
                return;
            }
        }
        ++read_cnt_;
    }
    void UnlockRead() {
        std::unique_lock<std::mutex> lock(mutex_rw_);
        if ((--read_cnt_ == 0) && (write_cnt_ > 0)) {
            lock.unlock();
            write_condv_.notify_one();
        }
    }
    void LockWrite() {
        std::unique_lock<std::mutex> lock(mutex_rw_);
        ++write_cnt_;
        if (is_writting_ || read_cnt_ > 0) {
            try {
                write_condv_.wait(lock, [=] { return (!is_writting_) && (0 == read_cnt_); });
            } catch (...) {  // until c++ 14;
                is_writting_ = true;
                return;
            }
        }
        is_writting_ = true;
    }
    void UnlockWrite() {
        std::unique_lock<std::mutex> lock(mutex_rw_);
        if (--write_cnt_ == 0) {
            is_writting_ = false;
            lock.unlock();
            read_condv_.notify_all();
        } else {
            is_writting_ = false;
            lock.unlock();
            write_condv_.notify_one();
        }
    }

private:
    volatile uint32_t read_cnt_ = 0;
    volatile uint32_t write_cnt_ = 0;
    volatile bool is_writting_ = false;
    std::mutex mutex_rw_;
    std::condition_variable read_condv_;
    std::condition_variable write_condv_;
};

class RLockGuard {
public:
    explicit RLockGuard(ReadWriteLock& lock) : rw_lock_(lock) { rw_lock_.LockRead(); }
    ~RLockGuard() { rw_lock_.UnlockRead(); }
    RLockGuard() = delete;
    RLockGuard(const RLockGuard&) = delete;
    RLockGuard(const RLockGuard&&) = delete;
    RLockGuard& operator=(const RLockGuard&) = delete;
    RLockGuard& operator=(const RLockGuard&&) = delete;

private:
    ReadWriteLock& rw_lock_;
};

class WLockGuard {
public:
    explicit WLockGuard(ReadWriteLock& lock) : rw_lock_(lock) { rw_lock_.LockWrite(); }
    ~WLockGuard() { rw_lock_.UnlockWrite(); }
    WLockGuard() = delete;
    WLockGuard(const WLockGuard&) = delete;
    WLockGuard(const WLockGuard&&) = delete;
    WLockGuard& operator=(const WLockGuard&) = delete;
    WLockGuard& operator=(const WLockGuard&&) = delete;

private:
    ReadWriteLock& rw_lock_;
};

}  // namespace cubenet

#endif  // CUBE_NET_COMMON_RW_LOCK_H_

