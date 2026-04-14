// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#include "include/cubenet/noise/common/hexutil.h"

#include <ios>

#include <boost/algorithm/hex.hpp>
#include <gsl/span>

OUTCOME_CPP_DEFINE_CATEGORY(cubelibp2p::common, UnhexError, e) {
    using cubelibp2p::common::UnhexError;
    std::string ret = "Unknown error";
    switch (e) {
        case UnhexError::NON_HEX_INPUT: {
            ret = "Input contains non-hex characters";
            break;
        }
        case UnhexError::NOT_ENOUGH_INPUT: {
            ret ="Input contains odd number of characters";
            break;
        }
        default: {
            break;
        }
    }
    return ret;
}

namespace cubelibp2p::common {

std::string int_to_hex(uint64_t n, size_t fixed_width) noexcept {
    std::stringstream result;
    result.width(static_cast<std::streamsize>(fixed_width));
    result.fill('0');
    result << std::hex << std::uppercase << n;
    auto str = result.str();
    if (str.length() % 2 != 0) {
        str.push_back('\0');
        for (int64_t i = static_cast<int64_t>(str.length()) - 2; i >= 0; --i) {
            str[i + 1] = str[i];
        }
        str[0] = '0';
    }
    return str;
}

std::string hex_upper(const gsl::span<const uint8_t> bytes) noexcept {
    std::string res(bytes.size() * 2, '\x00');
    boost::algorithm::hex(bytes.begin(), bytes.end(), res.begin());
    return res;
}

std::string hex_lower(const gsl::span<const uint8_t> bytes) noexcept {
    std::string res(bytes.size() * 2, '\x00');
    boost::algorithm::hex_lower(bytes.begin(), bytes.end(), res.begin());
    return res;
}

outcome::result<std::vector<uint8_t>> unhex(std::string_view hex) {
    std::vector<uint8_t> blob;
    blob.reserve((hex.size() + 1) / 2);

    try {
        boost::algorithm::unhex(hex.begin(), hex.end(), std::back_inserter(blob));
        return blob;

    } catch (const boost::algorithm::not_enough_input& e) {
        return UnhexError::NOT_ENOUGH_INPUT;

    } catch (const boost::algorithm::non_hex_input& e) {
        return UnhexError::NON_HEX_INPUT;

    } catch (const std::exception& e) {
        return UnhexError::UNKNOWN;
    }
}
}  // namespace cubelibp2p::common
