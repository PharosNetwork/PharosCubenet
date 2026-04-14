// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_MANAGER_HPP
#define CUBELIBP2P_INCLUDE_LIBP2P_SECURITY_NOISE_CRYPTO_MANAGER_HPP

#include "include/cubenet/noise/common/outcome.h"

#include <functional>
#include <map>
#include <memory>

#include "include/cubenet/noise/common/crypto/error.hpp"
#include "include/cubenet/noise/crypto/interfaces.h"

namespace cubelibp2p::security::noise {
class NoiseCryptoManager {
  public:
    template <typename T>
    class DhRegister {
      public:
        DhRegister(const std::string& name) {
            NoiseCryptoManager::getInstance().dh_map_.emplace(name, [] {
                return std::make_shared<T>();
            });
        }
    };

    template <typename T>
    class HasherRegister {
      public:
        HasherRegister(const std::string& name) {
            NoiseCryptoManager::getInstance().hasher_map_.emplace(name, [] {
                return std::make_shared<T>();
            });
        }
    };

    template <typename T>
    class AEADRegister {
      public:
        AEADRegister(const std::string& name) {
            NoiseCryptoManager::getInstance().aead_map_.emplace(name, [] {
                return std::make_shared<T>();
            });
        }
    };

    static outcome::result<std::shared_ptr<DiffieHellman>> GetDh(const std::string& name) {
        if (NoiseCryptoManager::getInstance().dh_map_.find(name)
            == NoiseCryptoManager::getInstance().dh_map_.end()) {
            return crypto::CryptoProviderError::UNKNOWN_CRYPTO_ALGO;
        }

        return NoiseCryptoManager::getInstance().dh_map_[name]();
    }

    static outcome::result<std::shared_ptr<NamedHasher>> GetHasher(const std::string& name) {
        if (NoiseCryptoManager::getInstance().hasher_map_.find(name)
            == NoiseCryptoManager::getInstance().hasher_map_.end()) {
            return crypto::CryptoProviderError::UNKNOWN_CRYPTO_ALGO;
        }
        return NoiseCryptoManager::getInstance().hasher_map_[name]();
    }

    static outcome::result<std::shared_ptr<NamedAEADCipher>> GetAEAD(const std::string& name) {
        if (NoiseCryptoManager::getInstance().aead_map_.find(name)
            == NoiseCryptoManager::getInstance().aead_map_.end()) {
            return crypto::CryptoProviderError::UNKNOWN_CRYPTO_ALGO;
        }
        return NoiseCryptoManager::getInstance().aead_map_[name]();
    }

  private:
    NoiseCryptoManager(){};

    NoiseCryptoManager(const NoiseCryptoManager&) = delete;
    NoiseCryptoManager(NoiseCryptoManager&&) = delete;

    static NoiseCryptoManager& getInstance() {
        static NoiseCryptoManager instance_;
        return instance_;
    }

    std::map<std::string, std::function<std::shared_ptr<DiffieHellman>()>> dh_map_;
    std::map<std::string, std::function<std::shared_ptr<NamedHasher>()>> hasher_map_;
    std::map<std::string, std::function<std::shared_ptr<NamedAEADCipher>()>> aead_map_;
};

#define REGISTER_DH_ALGO(T, name)   static NoiseCryptoManager::DhRegister<T> reg_##T##_(name);
#define REGISTER_HASH_ALGO(T, name) static NoiseCryptoManager::HasherRegister<T> reg_##T##_(name);
#define REGISTER_AEAD_ALGO(T, name) static NoiseCryptoManager::AEADRegister<T> reg_##T##_(name);

}  // namespace cubelibp2p::security::noise

#endif