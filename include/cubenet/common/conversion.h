// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_COMMON_CONVERSION_H_
#define CUBE_NET_COMMON_CONVERSION_H_

#include <string>
#include <vector>
#include <cstdint>

#include "include/cubenet/common/bytes_ref.h"

namespace cubenet {

using byte = uint8_t;
using bytes = std::vector<byte>;

inline byte HexCharToHex(const char& c) noexcept {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return 0xff;
}

inline bool HexCharToHex(const char& cl, const char& ch, byte& hex) noexcept {
    byte bl = HexCharToHex(cl);
    if (bl == 0xff) {
        return false;
    }
    byte bh = HexCharToHex(ch);
    if (bh == 0xff) {
        return false;
    }
    hex = bh << 4 | bl;
    return true;
}

inline bytes fromHex(const std::string & data) {
    bool has_prefix = data.size() >= 2 && data[0] == '0' && data[1] == 'x';
    uint32_t off = 0;
    if (has_prefix) {
        off = 2;
    }

    bytes ret;
    if (data.size() % 2) {
        int h = HexCharToHex(data[off++]);
        if (h != 0xff) {
            ret.push_back(h);
        } else {
            return bytes();
        }
    }

    for (auto i = off; i < data.size(); i += 2) {
        byte hex;
        if (HexCharToHex(data[i+1], data[i], hex)) {
            ret.push_back(hex);
        } else {
            return bytes();
        }
    }
    return ret;
}

inline std::string toHex(const bytesConstRef& data) {
    std::string hex;
    hex.reserve(data.size() << 1);
    static const char * hexdigits = "0123456789abcdef";
    for (auto it = data.begin(); it != data.end(); ++it) {
        auto h = (*it >> 4) & 0x0f;
        auto l = *it & 0x0f;
        // if (h > 15 || l > 15) {
        //     return std::string();
        // }
        hex.push_back(hexdigits[h]);
        hex.push_back(hexdigits[l]);
    }

    return hex;
}

inline std::string toHex(const bytes& data) {
    return toHex(bytesConstRef(data));
}

inline std::string toHex(const std::string& data) {
    return toHex(bytesConstRef(data));
}

inline std::string asString(const bytesConstRef& data) {
    return std::string(data.begin(), data.end());
}

inline std::string asString(const bytesRef& data) {
    return std::string(data.begin(), data.end());
}

inline std::string asString(const bytes& data) {
    return std::string(data.begin(), data.end());
}

inline bytes asBytes(const std::string& data) {
    return bytes(data.begin(), data.end());
}

inline bytes& operator+=(bytes& lhs, const bytes& rhs) {
    for (auto const& i : rhs) {
        lhs.push_back(i);
    }
    return lhs;
}

inline bytes operator+(const bytes& lhs, const bytes& rhs) {
    bytes ret;
    for (auto const& i : lhs) {
        ret.push_back(i);
    }
    for (auto const& i : rhs) {
        ret.push_back(i);
    }
    return ret;
}

} // end namespace cubenet

#endif  // CUBE_NET_COMMON_CONVERSION_H_
