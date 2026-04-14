// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef P2P_SERVICE_SRC_LIBRARIES_CRYPTO_ALGO_REGISTRY_H_
#define P2P_SERVICE_SRC_LIBRARIES_CRYPTO_ALGO_REGISTRY_H_

#include <functional>
#include <map>
#include <utility>

#include "src/crypto/algo_id.h"

namespace cubenet {
namespace mycrypto {

#define REGISTRY_CTOR(Base, Derived) \
  []() -> Base* { return new Derived(); }

#define REGISTER_ALGORITHM(Base, Derived, Identifier) \
      cubenet::mycrypto::AlgoRegistry<Base>::Register(Identifier, \
          REGISTRY_CTOR(Base, Derived));

template<typename T, typename ... Pack>
class AlgoRegistry {
public:
    using ctor_t = std::function<T*(Pack...)>;
    using map_t = std::map<AlgoId, ctor_t>;

    AlgoRegistry() = delete;
    AlgoRegistry(const AlgoRegistry& other) = delete;
    AlgoRegistry& operator=(const AlgoRegistry& other) = delete;

public:
    template<typename ... Args>
    static T* Create(const AlgoId algo_id, Args &&... pack) {
        if (ctors().count(algo_id) == 1) {
            return ctors()[algo_id](std::forward<Args>(pack)...);
        }
        return nullptr;
    }

    static bool Register(const AlgoId algo_id, const ctor_t& ctor) {
        ctors()[algo_id] = ctor;
        return true;
    }

    static bool IsRegistered(const AlgoId algo_id) {
        return ctors().count(algo_id) == 1;
    }

    static void Unregister(const AlgoId algo_id) {
        ctors().erase(algo_id);
    }

private:
    static map_t& ctors() {
        static map_t ctor_map;
        return ctor_map;
    }
};

}  // namespace mycrypto
}  // namespace cubenet

#endif  // P2P_SERVICE_SRC_LIBRARIES_CRYPTO_ALGO_REGISTRY_H_
