// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <vector>
#include <atomic>

// Thread-safe queue
template<typename T>
class SafeQueue {
private:
    std::queue<T> queue_;
    mutable std::mutex mutex_;
    std::condition_variable cond_;
    std::atomic<bool> stop_{false};

public:
    // Enqueue
    void push(T value) {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push(std::move(value));
        cond_.notify_one();  // Notify one waiting consumer
    }

    // Dequeue
    bool pop(T& value) {
        std::unique_lock<std::mutex> lock(mutex_);
        // Wait until queue is not empty or stop signal
        cond_.wait(lock, [this] { 
            return !queue_.empty() || stop_; 
        });
        
        if (queue_.empty() && stop_) {
            return false;
        }
        
        value = std::move(queue_.front());
        queue_.pop();
        return true;
    }

    // Try to dequeue, wait at most specified milliseconds
    bool try_pop(T& value, int milliseconds) {
        std::unique_lock<std::mutex> lock(mutex_);
        // Wait until queue is not empty or stop signal, at most specified milliseconds
        if (cond_.wait_for(lock, std::chrono::milliseconds(milliseconds), [this] { 
            return !queue_.empty() || stop_; 
        })) {
            if (queue_.empty() && stop_) {
                return false;
            }

            value = std::move(queue_.front());
            queue_.pop();
            return true;
        }
        return false;
    }

    // Stop signal
    void stop() {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
        cond_.notify_all();  // Notify all waiting consumers
    }

    bool empty() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.empty();
    }
};
