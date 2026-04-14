// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_COMMON_ARRAY_HELPER_H_
#define CUBE_NET_COMMON_ARRAY_HELPER_H_

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>

#include <boost/functional/hash.hpp>
#include <boost/multiprecision/cpp_int.hpp>

#include "include/cubenet/common/bytes_ref.h"
#include "include/cubenet/common/conversion.h"

namespace cubenet {

using u256 = boost::multiprecision::uint256_t;

template <unsigned N>
class ArrayHelper {
public:
    enum { size = N };
    ArrayHelper(const ArrayHelper& rhs) { memcpy(data_, rhs.data(), N); }

    ArrayHelper() { clear(); }
    ~ArrayHelper() = default;

    explicit ArrayHelper(uint64_t _u) {   // NOLINT(runtime/explicit)
        for (auto i = N; i != 0; _u >>= 8, i--) {
            uint64_t v = _u & (uint64_t)0xff;
            data_[i - 1] = (uint8_t)v;
        }
    }
    explicit ArrayHelper(u256  _u) {   // NOLINT(runtime/explicit)
        for (auto i = N; i != 0; _u >>= 8, i--) {
            u256 v = _u & (u256)0xff;
            data_[i - 1] = (uint8_t)v;
        }
    }

    explicit ArrayHelper(bytes const& _b) {   // NOLINT(runtime/explicit)
        clear();
        unsigned m = _b.size();
        for (unsigned i = 0; i < std::min(m, N); ++i) {
            data_[N-1-i] = _b[m-1-i];
        }
    }

    explicit ArrayHelper(bytesConstRef _b) {   // NOLINT(runtime/explicit)
        clear();
        unsigned m = _b.size();
        for (unsigned i = 0; i < std::min(m, N); ++i) {
            data_[N-1-i] = _b[m-1-i];
        }
    }

    explicit ArrayHelper(bytesRef _b) : ArrayHelper(bytesConstRef(_b.data(), _b.size())) {   // NOLINT(runtime/explicit)
    }

    template <unsigned M>
    ArrayHelper(ArrayHelper<M> const& _h) {   // NOLINT(runtime/explicit)
        clear();
        for (unsigned i = 0; i < std::min(M, N); ++i) {
            data_[N-1-i] = _h[M-1-i];
        }
    }
    explicit ArrayHelper(byte const* _bs, bool pointer) {   // NOLINT(runtime/explicit)
        memcpy(data_, _bs, N);
    }

    explicit ArrayHelper(std::string const& _s) {   // NOLINT(runtime/explicit)
        bytes tmp = fromHex(_s);

        clear();
        unsigned m = tmp.size();
        for (unsigned i = 0; i < std::min<unsigned>(m, N); ++i) {
            data_[N-1-i] = tmp[m-1-i];
        }
    }
    int assign(byte const* data, size_t size) {
        clear();
        size_t s = std::min<unsigned>(size, N);
        memcpy(data_, data, s);
        return s;
    }
    std::string abridged() const {
        return toHex(ref().cropped(0, 4)) + "\342\200\246";
    }

    explicit operator bool() const {
        for (unsigned i = 0; i < N; ++i) {
            if (data_[i]) {
                return true;
            }
        }
        return false;
    }

    ArrayHelper& operator=(ArrayHelper const& _c) {
        if (this == &_c) {
            return *this;
        }

        memcpy(data_, _c.data(), N);
        return *this;
    }
    operator u256() const {
        u256 ret = 0;
        for (unsigned i = 0; i < N; ++i) {
            ret = (u256)(ret << 8) | (byte)data_[i];
        }
        return ret;
    }
    ArrayHelper& operator|=(ArrayHelper const& _c) {
        for (unsigned i = 0; i < N; ++i) {
            data_[i] |= _c.data_[i];
        }
        return *this;
    }
    bool operator==(ArrayHelper const& _c) const {
        return !memcmp(data_, _c.data_, N);
    }
    bool operator!=(ArrayHelper const& _c) const {
        return !operator==(_c);
    }
    bool operator<(ArrayHelper const& _c) const {
        for (unsigned i = 0; i < N; ++i) {
            if (data_[i] < _c.data_[i]) {
                return true;
            } else if (data_[i] > _c.data_[i]) {
                return false;
            }
        }

        return false;
    }
    bool operator>=(ArrayHelper const& _c) const {
        return !operator<(_c);
    }
    bool operator<=(ArrayHelper const& _c) const {
        return operator==(_c) || operator<(_c);
    }
    bool operator>(ArrayHelper const& _c) const {
        return !operator<=(_c);
    }
    byte& operator[](unsigned _i) {
        assert(_i < N);
        return data_[_i];
    }

    byte operator[](unsigned _i) const {
        assert(_i < N);
        return data_[_i];
    }

    const byte* begin() const {
        return data_;
    }

    const byte* end() const {
        return data_+N;
    }

    byte* data() {
        return reinterpret_cast<byte *>(data_);
    }

    byte const* data() const {
        return reinterpret_cast<byte const*>(data_);
    }

    bytes asBytes() const {
        return bytes(data(), data() + N);
    }

    bool contains(ArrayHelper const& _c) const {
        for (size_t i = 0; i < N; ++i) {
            if ((data_[i] & _c[i]) != _c[i]) {
                return false;
            }
        }
        return false;
    }

    std::string hex() const {
        return toHex(ref());
    }

    std::string asString() const {
        return std::string{reinterpret_cast<const char*>(data()), N};  // NOLINT
    }

    bytesRef ref() {
        return bytesRef(data_, N);
    }

    bytesConstRef ref() const {
        return bytesConstRef(data_, N);
    }
    void clear() {
        memset(data_, 0, N);
    }

private:
    byte data_[N];  ///< The binary data.
};

} // end namespace cubenet

template <unsigned N>
inline std::string toHex(cubenet::ArrayHelper<N> const& _h) {
    return toHex(_h.ref());
}
#ifndef TEE_T
template <unsigned N>
inline std::ostream& operator<<(std::ostream& _out, cubenet::ArrayHelper<N> const& _h) {
    _out << toHex(_h);
    return _out;
}
#endif
namespace std {
template<> struct hash<cubenet::ArrayHelper<64>> {
    size_t operator()(cubenet::ArrayHelper<64> const& value) const {
        uint64_t const* data = reinterpret_cast<uint64_t const*>(value.data());
        return boost::hash_range(data, data + 8);
    }
};
template<> struct hash<cubenet::ArrayHelper<32>> {
    size_t operator()(cubenet::ArrayHelper<32> const &  value) const {
        uint64_t const* data = reinterpret_cast<uint64_t const*>(value.data());
        return boost::hash_range(data, data + 4);
            // return boost::hash_range(value.data(), value.data()+32);
}
};
template<> struct hash<cubenet::ArrayHelper<20>> {
        size_t operator()(cubenet::ArrayHelper<20> const &  value) const {
        return boost::hash_range(value.data(), value.data()+20);
    }
};
} // namespace std

#endif

