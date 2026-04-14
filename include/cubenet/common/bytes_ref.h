// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_COMMON_BYTES_REF_H_
#define CUBE_NET_COMMON_BYTES_REF_H_

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace cubenet {

class bytes_ref_base {
public:
    ~bytes_ref_base() = default;
    bytes_ref_base() {
        data_.data = nullptr;
        count_ = 0;
    }
    bytes_ref_base(uint8_t* data, size_t count) {
        data_.data = data;
        count_ = count;
    }
    bytes_ref_base(const uint8_t* data, size_t count) {
        data_.cdata = data;
        count_ = count;
    }
    bytes_ref_base(std::vector<uint8_t>& data) {  // NOLINT(runtime/explicit)
        data_.data = data.data();
        count_ = data.size();
    }
    bytes_ref_base(const std::vector<uint8_t>& data) {  // NOLINT(runtime/explicit)
        data_.cdata = data.data();
        count_ = data.size();
    }
    bytes_ref_base(std::vector<uint8_t>* data) {  // NOLINT(runtime/explicit)
        if (data) {
            data_.data = data->data();
            count_ = data->size();
        } else {
            data_.data = nullptr;
            count_ = 0;
        }
    }
    bytes_ref_base(const std::vector<uint8_t>* data) {  // NOLINT(runtime/explicit)
        if (data) {
            data_.cdata = data->data();
            count_ = data->size();
        } else {
            data_.data = nullptr;
            count_ = 0;
        }
    }
    bytes_ref_base(std::string& data) {  // NOLINT(runtime/explicit)
        data_.data = reinterpret_cast<uint8_t*>(const_cast<char*>(data.data()));  // NOLINT(readability/casting)
        count_ = data.size();
    }
    bytes_ref_base(const std::string& data) {  // NOLINT(runtime/explicit)
        data_.cdata = reinterpret_cast<const uint8_t*>(data.data());  // NOLINT(readability/casting)
        count_ = data.size();
    }
    bytes_ref_base(std::string* data) {  // NOLINT(runtime/explicit)
        if (data) {
            data_.data = reinterpret_cast<uint8_t*>(const_cast<char*>(data->data()));  // NOLINT(readability/casting)
            count_ = data->size();
        } else {
            data_.data = nullptr;
            count_ = 0;
        }
    }
    bytes_ref_base(const std::string* data) {  // NOLINT(runtime/explicit)
        if (data) {
            data_.cdata = (const uint8_t*)data->data();  // NOLINT(readability/casting)
            count_ = data->size();
        } else {
            data_.data = nullptr;
            count_ = 0;
        }
    }

public:
    explicit operator std::vector<uint8_t>() const {
        return std::vector<uint8_t>(data_.data, data_.data + count_);
    }
    explicit operator std::string() const {
        return std::string((char const*)data_.data, ((char const*)data_.data) + count_);
    }
    explicit operator bool() const { return data_.data && count_; }
    bool empty() const { return !count_; }
    size_t size() const { return count_; }

    const uint8_t* data() const { return data_.cdata; }
    uint8_t const& operator[](size_t i) const {
        assert(data_.cdata);
        assert(i < count_);
        return data_.data[i];
    }

    uint8_t const* begin() const { return data_.cdata; }
    uint8_t const* end() const { return data_.cdata + count_; }

    void reset() {data_.data = nullptr; count_ = 0;}

public:
    std::string toString() const {
        return (std::string)*this;
    }
    std::vector<uint8_t> toBytes() const {
        return (std::vector<uint8_t>)*this;
    }

protected:
    bool compare(const uint8_t* data, size_t count) const {return data_.data == data && count_ == count;}

    bytes_ref_base sub_ref(size_t begin, size_t count) const {
        if (data_.data && begin <= count_ && count <= count_ && begin + count <= count_) {
            return bytes_ref_base(data_.data + begin, count == ~size_t(0) ? count_ - begin : count);
        } else {
            return bytes_ref_base();
        }
    }
    bytes_ref_base sub_ref(size_t begin) const {
        if (data_.data && begin <= count_) {
            return bytes_ref_base(data_.data + begin, count_ - begin);
        } else {
            return bytes_ref_base();
        }
    }

    void copy(uint8_t* dst_data, size_t dst_size) {
        size_t copy_len = std::min(dst_size, size());
        if (dst_data > data() && data()+copy_len > dst_data)  {
            memmove(dst_data, data(), copy_len);
        } else {
            memcpy(dst_data, data(), copy_len);
        }
    }

    void copy_and_zero_tailing(uint8_t* dst_data, size_t dst_size) {
        copy(dst_data, dst_size);
        if (dst_size > size()) {
            memset(dst_data+size(), 0, dst_size-size());
        }
    }

    union Data{
        uint8_t* data;
        const uint8_t* cdata;
    };
    Data data_;
    size_t count_;
};


class bytes_ref : public bytes_ref_base{
public:
    bytes_ref() = default;
    ~bytes_ref() = default;
    bytes_ref(uint8_t* data, size_t count) : bytes_ref_base(data, count) {}
    bytes_ref(std::vector<uint8_t>& data) : bytes_ref_base(data) {}  // NOLINT(runtime/explicit)
    bytes_ref(std::vector<uint8_t>* data) : bytes_ref_base(data) {}  // NOLINT(runtime/explicit)
    bytes_ref(std::string& data) : bytes_ref_base(data) {}  // NOLINT(runtime/explicit)
    bytes_ref(std::string* data) : bytes_ref_base(data) {}  // NOLINT(runtime/explicit)
    bytes_ref(bytes_ref_base& data) : bytes_ref_base(data.data(), data.size()) {}  // NOLINT(runtime/explicit)
    bytes_ref(const bytes_ref_base& data) : bytes_ref_base(data.data(), data.size()) {}  // NOLINT(runtime/explicit)
public:
    bool operator==(bytes_ref const& cmp) const { return compare(cmp.data(), cmp.size()); }
    bool operator!=(bytes_ref const& cmp) const { return !operator==(cmp); }

    const uint8_t* data() const { return bytes_ref_base::data(); }
    uint8_t const& operator[](size_t i) const { return  bytes_ref_base::operator[](i); }

    uint8_t const* begin() const { return bytes_ref_base::begin(); }
    uint8_t const* end() const { return bytes_ref_base::end(); }

    uint8_t* data() { return data_.data; }
    uint8_t& operator[](size_t i) {
        assert(data_.data);
        assert(i < count_);
        return data_.data[i];
    }

    uint8_t* begin() { return data_.data; }
    uint8_t* end() { return data_.data + count_; }

    void reset() { bytes_ref_base::reset(); }
    void reset(uint8_t* d, size_t s) { data_.data = d; count_ = s; }
    void reset(bytes_ref & t) { reset(t.data(), t.size()); }

public:
    void retarget(uint8_t* d, size_t s) { reset(d, s); }
    void retarget(bytes_ref & t) { reset(t); }
    bytes_ref cropped(size_t begin, size_t count) const { return bytes_ref(sub_ref(begin, count)); }
    bytes_ref cropped(size_t begin) const { return bytes_ref(sub_ref(begin)); }
    void copyTo(bytes_ref dst) { copy(dst.data(), dst.size()); }
    void populate(bytes_ref dst) { copy_and_zero_tailing(dst.data(), dst.size()); }
};


class const_bytes_ref : public bytes_ref_base{
public:
    const_bytes_ref() = default;
    ~const_bytes_ref() = default;
    const_bytes_ref(const uint8_t* data, size_t count) : bytes_ref_base(data, count) {}
    const_bytes_ref(const bytes_ref& data) : bytes_ref_base(data.data(), data.size()) {}  // NOLINT(runtime/explicit)
    const_bytes_ref(const std::vector<uint8_t>& data) : bytes_ref_base(data) {}  // NOLINT(runtime/explicit)
    const_bytes_ref(const std::vector<uint8_t>* data) : bytes_ref_base(data) {}  // NOLINT(runtime/explicit)
    const_bytes_ref(const std::string& data) : bytes_ref_base(data) {}  // NOLINT(runtime/explicit)
    const_bytes_ref(const std::string* data) : bytes_ref_base(data) {}  // NOLINT(runtime/explicit)
    const_bytes_ref(bytes_ref_base& data) : bytes_ref_base(data.data(), data.size()) {}  // NOLINT(runtime/explicit)
    const_bytes_ref(const bytes_ref_base& data) : bytes_ref_base(data.data(), data.size()) {}  // NOLINT(runtime/explicit)
public:
    bool operator==(const_bytes_ref const& cmp) const { return compare(cmp.data(), cmp.size()); }
    bool operator!=(const_bytes_ref const& cmp) const { return !operator==(cmp); }

    const uint8_t* data() const { return data_.cdata; }
    uint8_t const& operator[](size_t i) const {
        assert(data_.cdata);
        assert(i < count_);
        return data_.data[i];
    }

    uint8_t const* begin() const { return data_.cdata; }
    uint8_t const* end() const { return data_.cdata + count_; }

    void reset() { bytes_ref_base::reset(); }
    void reset(const uint8_t* d, size_t s) { data_.cdata = d; count_ = s; }
    void reset(const_bytes_ref const& t) { reset(t.data(), t.size()); }

public:
    void retarget(const uint8_t* d, size_t s) { reset(d, s); }
    void retarget(const_bytes_ref const& t) { reset(t); }
    const_bytes_ref cropped(size_t begin, size_t count) const { return const_bytes_ref(sub_ref(begin, count)); }
    const_bytes_ref cropped(size_t begin) const { return const_bytes_ref(sub_ref(begin)); }
    void copyTo(bytes_ref dst) { copy(dst.data(), dst.size()); }
    void populate(bytes_ref dst) { copy_and_zero_tailing(dst.data(), dst.size()); }
};

using bytesRef = bytes_ref;
using bytesConstRef = const_bytes_ref;


} // end namespace cubenet

#endif