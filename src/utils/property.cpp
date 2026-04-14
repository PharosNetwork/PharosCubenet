// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/property.h"

#include <fstream>
#include <iostream>
#include <boost/algorithm/string.hpp>
#include <boost/filesystem.hpp>
#include "include/cubenet/log/logging.h"


namespace cubenet {


Properties::Properties(const Properties& rhs) {
    for (auto it = rhs.properties_.begin(); it != rhs.properties_.end(); ++it) {
        properties_[it->first] = it->second;
    }
}

Properties& Properties::operator = (const Properties& rhs) {
    if (this == &rhs) {
        return *this;
    }
    for (auto it = rhs.properties_.begin(); it != rhs.properties_.end(); ++it) {
        properties_[it->first] = it->second;
    }
    return *this;
}

bool ParseCommandLine(std::string& line, std::string& key, std::string& val) {
    auto pos = line.find('=');
    if (pos == std::string::npos) {
        key = line[0] == '-' ? line.substr(1) : line;
        val = "1";
        return true;
    }

    std::string k = line.substr(0, pos);
    std::string v = line.substr(pos+1);
    if (k.size() < 2 || k[0] != '-') {
        CUBE_LOG_ERROR("k.size is lower 2 or k[0] != -");
        return false;
    }

    key = k.substr(1);
    val = v.empty() ? "1" : v;
    return true;
}

bool Properties::Read(int argc, char** argv) {
    for (int i = 0; i < argc; ++i) {
        std::string line = argv[i];
        std::string key;
        std::string val;
        if (true == ParseCommandLine(line, key, val)) {
            properties_[key] = val;
        } else {
            CUBE_LOG_ERROR("ParseCommandLine Error");
            return false;
        }
    }

    // Dump();
    return true;
}

bool ParseLine(std::string& line, std::string& key, std::string& val) {
    boost::trim(line);
    if (line.empty() || line[0] == '#') {
        return true;
    }

    auto pos = line.find('=');
    if (pos == std::string::npos) {
        CUBE_LOG_ERROR("pos is npos");
        return false;
    }

    std::string k = line.substr(0, pos);
    std::string v = line.substr(pos+1);
    boost::trim(k);
    boost::trim(v);
    if (k.empty() /*|| val.empty()*/) {
        CUBE_LOG_ERROR("k is empty.");
        return false;
    }

    key = k;
    val = v;
    return true;
}

bool Properties::Read(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        CUBE_LOG_INFO("Properties read, open path %s fail", path.c_str());
        return false;
    }
    uint32_t index = 0;
    std::string line;
    while (getline(in, line)) {
        std::string key, val;
        if (true == ParseLine(line, key, val)) {
            if (!key.empty()) {
                properties_[key] = val;
            } else {
                CUBE_LOG_INFO("Properties format key is empty! index %u : %s", index, line.c_str());
            }
        } else {
            CUBE_LOG_INFO("Properties format error! index %u : %s", index, line.c_str());
            return false;
        }
        ++index;
    }

    // Dump();
    return true;
}

bool Properties::Write(const std::string& property_path) {
    boost::filesystem::create_directories(boost::filesystem::path(property_path).parent_path());
    std::ofstream out(property_path);
    if (!out) {
        CUBE_LOG_INFO("Properties write, open path %s fail", property_path.c_str());
        return false;
    }
    for (auto it = properties_.begin(); it != properties_.end(); ++it) {
        out << it->first << "=" << it->second << std::endl;
    }
    return true;
}

void Properties::Dump() const {
    for (auto it = properties_.begin(); it != properties_.end(); ++it) {
        std::cout << it->first << "=" << it->second << std::endl;
        CUBE_LOG_INFO("%s = %s", it->first.c_str(), it->second.c_str());
    }
}


bool Properties::GetProperty(const std::string& key, std::string& t) const {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return false;
    } else {
        t = it->second;
    }
    return true;
}

std::string Properties::GetPropertyWithDefault(const std::string& key, const std::string& t) const {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return t;
    } else {
        return it->second;
    }
}


bool Properties::GetProperty(const std::string& key, uint64_t& t) const {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return false;
    } else {
        try {
            t = std::stoull(it->second);
        } catch (...) {
            return false;
        }
    }
    return true;
}

uint64_t Properties::GetPropertyWithDefault(const std::string& key, uint64_t t) const {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return t;
    } else {
        try {
            return std::stol(it->second);
        } catch (...) {
            return false;
        }
    }
}


bool Properties::GetProperty(const std::string& key, int64_t& t) const {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return false;
    } else {
        try {
            t = std::stoll(it->second);
        } catch (...) {
            return false;
        }
    }
    return true;
}

int64_t Properties::GetPropertyWithDefault(const std::string& key, int64_t t) const {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return t;
    } else {
        try {
            return std::stoll(it->second);
        } catch (...) {
            return t;
        }
    }
}

bool Properties::GetProperty(const std::string& key, bool& t) const {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return false;
    } else {
        t = it->second == std::string("true") ? true:false;
    }
    return true;
}

bool Properties::GetPropertyWithDefault(const std::string& key, bool t) const {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return t;
    } else {
        return it->second == std::string("true") ? true:false;
    }
}


bool Properties::SetProperty(const std::string& key, const std::string& t) {
    properties_[key] = t;
    return true;
}

bool Properties::SetProperty(const std::string& key, uint64_t t) {
    properties_[key] = std::to_string(t);
    return true;
}

bool Properties::SetProperty(const std::string& key, int64_t t) {
    properties_[key] = std::to_string(t);
    return true;
}

bool Properties::SetProperty(const std::string& key, bool t) {
    properties_[key] = t ? "true":"false";
    return true;
}

bool Properties::AddProperty(const std::string& key, const std::string& t) {
    auto it = properties_.find(key);
    if (it != properties_.end()) {
        return false;
    } else {
        properties_[key] = t;
        return true;
    }
}

bool Properties::UpdateProperty(const std::string& key, const std::string& t) {
    auto it = properties_.find(key);
    if (it == properties_.end()) {
        return false;
    } else {
        properties_[key] = t;
        return true;
    }
}

bool Properties::DeleteProperty(const std::string& key) {
    auto it = properties_.find(key);
    if (it != properties_.end()) {
        properties_.erase(it);
    }

    return true;
}

void Properties::CopyTo(Properties& properties) const {
    for (auto it = properties_.begin(); it != properties_.end(); ++it) {
        if (properties.properties_.find(it->first) == properties.properties_.end()) {
            properties.properties_[it->first] = it->second;
        }
    }
}

const std::map<std::string, std::string>& Properties::GetProperties() const {
    return properties_;
}

}  // namespace cubenet
