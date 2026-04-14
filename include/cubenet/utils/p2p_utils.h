// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cassert>
#include <chrono>
#include <cstring>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "include/cubenet/utils/p2p_utils_struct.h"

namespace cubenet {
using byte = uint8_t;
using bytes = std::vector<byte>;

std::string KadKeyPrefixToString(const KadKeyPrefix& kadkey_prefix);
std::string KadKeyNidToString(const KadKeyNid& kadkey_nid);
std::string GetNidFromXid(const std::string& xid);
bool IsBroadcastAddr(const std::string& xid);
KadKey CreateBroadcastAddr(const KadKey& other);

// kadkey_prefix is struct KadKeyPrefix;
// src_nid is NID_SIZE(32) bytes, belong to uplevel
using MessageHandlerFunc = std::function<void(const KadKeyPrefix& kadkey_prefix,
                                            const bytes& src_nid,
                                            std::shared_ptr<bytes> raw_data)>;

}  // namespace cubenet
