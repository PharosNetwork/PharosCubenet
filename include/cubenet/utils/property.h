// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>

#include <map>
#include <string>

namespace cubenet {
class Properties {
public:
    ~Properties() = default;
    Properties() = default;
    Properties(const Properties& rhs);
    Properties& operator = (const Properties& rhs);
    bool Read(int argc, char** argv);
    bool Read(const std::string& path);
    bool Write(const std::string& path);

    bool GetProperty(const std::string& key, std::string& t) const;
    bool GetProperty(const std::string& key, uint64_t& t) const;
    bool GetProperty(const std::string& key, int64_t& t) const;
    bool GetProperty(const std::string& key, bool& t) const;

    std::string GetPropertyWithDefault(const std::string& key, const std::string& t) const;
    uint64_t GetPropertyWithDefault(const std::string& key, uint64_t t) const;
    int64_t GetPropertyWithDefault(const std::string& key, int64_t t) const;
    bool GetPropertyWithDefault(const std::string& key, bool t) const;

    bool SetProperty(const std::string& key, const std::string& t);
    bool SetProperty(const std::string& key, uint64_t t);
    bool SetProperty(const std::string& key, int64_t t);
    bool SetProperty(const std::string& key, bool t);

    bool AddProperty(const std::string& key, const std::string& t);
    bool UpdateProperty(const std::string& key, const std::string& t);
    bool DeleteProperty(const std::string& key);

    void Dump() const;
    void CopyTo(Properties& properties) const;

    const std::map<std::string, std::string>& GetProperties() const;

private:
    std::map<std::string, std::string> properties_;
};

} // namespace cubenet

