// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBELIBP2P_P2P_COMMON_TYPES_HPP
#define CUBELIBP2P_P2P_COMMON_TYPES_HPP

#include <array>
#include <cstdint>
#include <vector>

namespace cubelibp2p::common {

/**
 * Sequence of bytes
 */
using ByteArray = std::vector<uint8_t>;

template <typename Collection, typename Item>
void append(Collection& c, Item&& g) {
    c.insert(c.end(), g.begin(), g.end());
}

template <typename Collection>
void append(Collection& c, char g) {
    c.push_back(g);
}

/// Hash256 as a sequence of 32 bytes
using Hash256 = std::array<uint8_t, 32u>;
/// Hash512 as a sequence of 64 bytes
using Hash512 = std::array<uint8_t, 64u>;
}  // namespace cubelibp2p::common

#endif  // CUBELIBP2P_P2P_COMMON_TYPES_HPP
