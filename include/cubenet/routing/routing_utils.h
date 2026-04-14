// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ROUTING_ROUTING_UTILS_H_
#define CUBENET_INCLUDE_ROUTING_ROUTING_UTILS_H_

#include <chrono>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace cubenet {

// meaning a very huge number
#define INF 999999.0
typedef float Weight;
// edge type in undirected graph
typedef std::string Vertex;
const Vertex NoneParent = "NONE_PARENT";

// meaning a route from {from_node} to {to_node} with some weight, also meaning a side in undirected
// graph this means {from_node} is connected with {to_node} directly
struct WeightPath {
public:
    virtual ~WeightPath() = default;
    WeightPath() {
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        timestamp_ = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    }
    WeightPath(const WeightPath& other) {
        from_node_ = other.from_node_;
        to_node_ = other.to_node_;
        wt_ = other.wt_;
        rtt_ = other.rtt_;
        timestamp_ = other.timestamp_;
    }
    WeightPath(const Vertex &from_node, const Vertex &to_node)
        : from_node_{from_node}, to_node_{to_node} {
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        timestamp_ = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    }
    WeightPath(const Vertex &from_node, const Vertex &to_node, const uint64_t &timestamp)
        : from_node_{from_node}, to_node_{to_node}, timestamp_(timestamp) {}
    WeightPath(const Vertex &from_node, const Vertex &to_node, Weight wt, float rtt)
        : from_node_{from_node}, to_node_{to_node}, wt_{wt}, rtt_{rtt} {
        std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        timestamp_ = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    }
    WeightPath(const Vertex &from_node, const Vertex &to_node, Weight wt, float rtt,
               const uint64_t &timestamp)
        : from_node_{from_node}, to_node_{to_node}, wt_{wt}, rtt_{rtt}, timestamp_(timestamp) {}

public:
    /*
        bool operator<(const WeightPath &other) const {
            return to_node_ < other.to_node_;
        }
    */
    bool operator==(const WeightPath &wp) const {
        if ((wp.from_node_ == from_node_) && (wp.to_node_ == to_node_) && (wp.wt_ == wt_)
            && (wp.rtt_ == rtt_) && (wp.timestamp_ == timestamp_)) {
            return true;
        }
        return false;
    }

    bool operator!=(const WeightPath &wp) const {
        if ((wp.from_node_ != from_node_) || (wp.to_node_ != to_node_) || (wp.wt_ != wt_)
            || (wp.rtt_ != rtt_) || (wp.timestamp_ != timestamp_)) {
            return true;
        }
        return false;
    }

public:
    Vertex from_node_;
    Vertex to_node_;
    // default weight is 1, also it can be set using other indicator, such as ping-time
    Weight wt_{1.0};
    float rtt_{1.0};
    uint64_t timestamp_{0};
};

// using to vertex to cmp
struct WeightPathCmpToVertexLesser {
    bool operator()(const WeightPath &pwa, const WeightPath &pwb) const {
        return pwa.to_node_ < pwb.to_node_;
    }
};

// using vertex to cmp
struct WeightPathCmpVertexLesser {
    bool operator()(const WeightPath &pwa, const WeightPath &pwb) const {
        return (pwa.from_node_ + pwa.to_node_) < (pwb.from_node_ + pwb.to_node_);
    }
};

// using weight to cmp
struct WeightPathCmpWeightGreater {
    bool operator()(const WeightPath &pwa, const WeightPath &pwb) const {
        return pwa.wt_ > pwb.wt_;
    }
};

// using weight to cmp
struct WeightPathCmpWeightLesser {
    bool operator()(const WeightPath &pwa, const WeightPath &pwb) const {
        return pwa.wt_ <= pwb.wt_;
    }
};

// using (from, to) to cmp, ignore order
struct WeightPathCmpFromToVertexIgnoreOrderLesser1 {
    bool operator()(const WeightPath &pwa, const WeightPath &pwb) const {
        std::string pwa_key;
        std::string pwb_key;
        if (pwa.from_node_ < pwa.to_node_) {
            pwa_key = pwa.from_node_ + pwa.to_node_;
        } else {
            pwa_key = pwa.to_node_ + pwa.from_node_;
        }

        if (pwb.from_node_ < pwb.to_node_) {
            pwb_key = pwb.from_node_ + pwb.to_node_;
        } else {
            pwb_key = pwb.to_node_ + pwb.from_node_;
        }

        return pwa_key < pwb_key;
    }
};

// using (from, to) to cmp, ignore order, WeightPathCmpFromToVertexIgnoreOrderLesser2 is better than
// WeightPathCmpFromToVertexIgnoreOrderLesser
struct WeightPathCmpFromToVertexIgnoreOrderLesser2 {
    bool operator()(const WeightPath &pwa, const WeightPath &pwb) const {
        if (pwa.from_node_ < pwa.to_node_) {
            if (pwb.from_node_ < pwb.to_node_) {
                auto prefix_cmp_value = pwa.from_node_.compare(pwb.from_node_);
                if (prefix_cmp_value != 0) {
                    return prefix_cmp_value < 0 ? true : false;
                }
                auto sufix_cmp_value = pwa.to_node_.compare(pwb.to_node_);
                return sufix_cmp_value < 0 ? true : false;
            } else {
                auto prefix_cmp_value = pwa.from_node_.compare(pwb.to_node_);
                if (prefix_cmp_value != 0) {
                    return prefix_cmp_value < 0 ? true : false;
                }
                auto sufix_cmp_value = pwa.to_node_.compare(pwb.from_node_);
                return sufix_cmp_value < 0 ? true : false;
            }
        }

        if (pwb.from_node_ < pwb.to_node_) {
            auto prefix_cmp_value = pwa.to_node_.compare(pwb.from_node_);
            if (prefix_cmp_value != 0) {
                return prefix_cmp_value < 0 ? true : false;
            }
            auto sufix_cmp_value = pwa.from_node_.compare(pwb.to_node_);
            return sufix_cmp_value < 0 ? true : false;
        } else {
            auto prefix_cmp_value = pwa.to_node_.compare(pwb.to_node_);
            if (prefix_cmp_value != 0) {
                return prefix_cmp_value < 0 ? true : false;
            }
            auto sufix_cmp_value = pwa.from_node_.compare(pwb.from_node_);
            return sufix_cmp_value < 0 ? true : false;
        }
    }
};

// using WeightPathCmpFromToVertexIgnoreOrderLesser = WeightPathCmpFromToVertexIgnoreOrderLesser1;
using WeightPathCmpFromToVertexIgnoreOrderLesser = WeightPathCmpFromToVertexIgnoreOrderLesser2;

class MstTable {
public:
    /*
    typedef typename std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser>::iterator
        iterator;
    typedef
        typename std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser>::const_iterator
            const_iterator;
    */

    typedef typename std::multiset<WeightPath, WeightPathCmpWeightLesser>::iterator iterator;
    typedef typename std::multiset<WeightPath, WeightPathCmpWeightLesser>::const_iterator
        const_iterator;

    MstTable() = default;
    ~MstTable() = default;

    /*
     // ++a
     iterator operator++() {
         return wp_set_.operator++();
     }

     // a++;
     iterator operator++(int) {
         int useless = 0;
         return wp_set_.operator++(useless);
     }

     // --a
     iterator operator--() {
         return wp_set_.operator--();
     }

     // a--;
     iterator operator--(int) {
         int useless = 0;
         return wp_set_.operator--(useless);
     }

    */

    iterator begin() { return wp_multiset_.begin(); }

    iterator end() { return wp_multiset_.end(); }

    const_iterator cbegin() { return wp_multiset_.cbegin(); }

    const_iterator cend() { return wp_multiset_.cend(); }

    size_t size() { return wp_set_.size(); }

    bool insert(const WeightPath &wp) {
        auto ifind = wp_set_.find(wp);
        if (ifind == wp_set_.end()) {
            // allow insert
            wp_set_.insert(wp);
            wp_multiset_.insert(wp);
            return true;
        }

        return false;
    }

    bool erase(const WeightPath &wp) {
        auto ifind = wp_set_.find(wp);
        if (ifind != wp_set_.end()) {
            wp_set_.erase(ifind);
        }

        auto mifind = wp_multiset_.find(wp);
        for (auto it = mifind; it != wp_multiset_.end();) {
            if ((*it).wt_ == wp.wt_) {
                // erase
                it = wp_multiset_.erase(it);
            } else {
                break;
            }
        }
        return true;
    }

    void clear() {
        wp_set_.clear();
        wp_multiset_.clear();
    }

private:
    // cmp by weight
    std::multiset<WeightPath, WeightPathCmpWeightLesser> wp_multiset_;
    // cmp by weigthpath,ignore order of from and to, make sure edge is unique
    std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser> wp_set_;
};

using WeightPathVec = std::vector<WeightPath>;
// using WeightPathSet = std::set<WeightPath, WeightPathCmpVertexLesser>;
// using WeightPathSet = std::set<WeightPath, WeightPathCmpFromToVertexIgnoreOrderLesser>;
using WeightPathSet = std::set<WeightPath, WeightPathCmpToVertexLesser>;
using DijkstraTableMap = std::map<Vertex, WeightPathSet>;
// using MstTable = std::set<WeightPath, WeightPathCmpLesser>;
using LimitMap = std::map<WeightPath, uint64_t, WeightPathCmpFromToVertexIgnoreOrderLesser>;



}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ROUTING_ROUTING_UTILS_H_
