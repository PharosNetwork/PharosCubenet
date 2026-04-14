// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <iostream>
#include <list>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <utility>
#include <condition_variable>
#include <memory>

namespace cubenet {
using Mutex = std::mutex;
using RecursiveMutex = std::recursive_mutex;
using Condition = std::condition_variable;
using Guard = std::lock_guard<std::mutex>;
using UniqueGuard = std::unique_lock<std::mutex>;
using RecursiveGuard = std::lock_guard<std::recursive_mutex>;

template <typename key_t, typename value_t>
class lru_cache {
  public:
    typedef typename std::pair<key_t, value_t> key_value_pair_t;
    typedef typename std::list<key_value_pair_t>::iterator list_iterator_t;

    explicit lru_cache(uint32_t max_size) : _max_size(max_size) {}

    void put(const key_t& key, const value_t& value) {
        UniqueGuard lock(mtx_);

        auto it = _cache_items_map.find(key);
        _cache_items_list.push_front(key_value_pair_t(key, value));
        if (it != _cache_items_map.end()) {
            _cache_items_list.erase(it->second);
            _cache_items_map.erase(it);
        }
        _cache_items_map[key] = _cache_items_list.begin();

        if (_cache_items_map.size() > _max_size) {
            auto last = _cache_items_list.end();
            last--;
            _cache_items_map.erase(last->first);
            _cache_items_list.pop_back();
        }
    }


    bool pop(key_t& key, value_t& value) {
        UniqueGuard lock(mtx_);
        if (_cache_items_list.empty()) {
            return false;
        }

        auto last = _cache_items_list.end();
        last--;
        key = last->first;
        value = last->second;

        _cache_items_map.erase(key);
        _cache_items_list.pop_back();
        return true;
    }

    bool get(const key_t& key, value_t& value) {
        UniqueGuard lock(mtx_);

        auto it = _cache_items_map.find(key);
        if (it == _cache_items_map.end()) {
            return false;
        } else {
            if (it->second != _cache_items_list.begin()) {
                _cache_items_list.splice(_cache_items_list.begin(), _cache_items_list, it->second);
            }
            value = it->second->second;
            return true;
        }
    }

    // ! this method DO NOT update elements order
    bool get_last_without_update_order(key_t& key, value_t& value) {
        UniqueGuard lock(mtx_);
        if (_cache_items_list.size()) {
            auto last = _cache_items_list.end();
            last--;
            key = last->first;
            value = last->second;
            return true;
        }
        return false;
    }

    bool exists(const key_t& key) {
        UniqueGuard lock(mtx_);
        return _cache_items_map.find(key) != _cache_items_map.end();
    }

    uint32_t size() const {
        return _cache_items_map.size();
    }

    bool erase(const key_t& key) {
        UniqueGuard lock(mtx_);

        auto it = _cache_items_map.find(key);
        if (it == _cache_items_map.end()) {
            return false;  // not exist, erase failed
        }
        _cache_items_list.erase(it->second);
        _cache_items_map.erase(it);
        return true;
    }

    void clear() {
        UniqueGuard lock(mtx_);
        _cache_items_list.clear();
        _cache_items_map.clear();
    }

  private:
    std::list<key_value_pair_t> _cache_items_list;
    std::unordered_map<key_t, list_iterator_t> _cache_items_map;
    uint32_t _max_size;
    Mutex mtx_;
};

/*
int main() {
    using h256 = uint32_t;
    lru_cache<h256, std::string> cache(3);

    cache.put(h256(1), "test1");
    cache.put(h256(2), "test2");
    cache.put(h256(3), "test3");

    if (cache.exists(h256(1))){
      std::cout << "OK" << std::endl;
    }

    cache.put(h256(4), "test4");

    if (!cache.exists(h256(1)))  std::cout << "OK" << std::endl;

    std::string v;
    std::cout << cache.get(h256(2), v) << ":" << v << std::endl;

    cache.put(h256(5), "test5");

    if (!cache.exists(h256(3)))  std::cout << "OK" << std::endl;

    cache.get(h256(2), v);
    if (v == "test2") std::cout << "OK" << std::endl;
    cache.get(h256(4), v);
    if (v == "test4") std::cout << "OK" << std::endl;

    // get last element
    h256 last_key;
    std::string last_value;
    cache.get_last_without_update_order(last_key, last_value);
    if (last_key == h256(5)) std::cout << "OK" << std::endl;
    if (last_value == "test5") std::cout << "OK" << std::endl;
}
*/
}  // end namespace cubenet
