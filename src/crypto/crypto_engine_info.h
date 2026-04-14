// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef __CRYPTO_ENGINE_INFO_H__
#define __CRYPTO_ENGINE_INFO_H__

#include <map>
#include <memory>
#include <climits>

namespace cubenet {
namespace mycrypto {

class CryptoEngineInfo {
public:
    enum Name : uint32_t {
        Soft = 0,
        AntCard_V1 = 1,
        Invalid = UINT32_MAX
    };

    virtual ~CryptoEngineInfo() = default;
    CryptoEngineInfo() = default;

    static void SetName(CryptoEngineInfo::Name name) {
        CryptoEngineInfo::name_ = name;
    }

    static CryptoEngineInfo::Name GetName(void) {
        return CryptoEngineInfo::name_;
    }

    static Name name_;
};

}  // namespace mycrypto
}  // namespace cubenet

#endif
