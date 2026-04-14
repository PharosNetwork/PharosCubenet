// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/metrics/metrics.h"

#include <ifaddrs.h>
#include <sys/socket.h>

#include <string>
#include <sstream>
#include <fstream>
#include <cstring>
#include <stdexcept>

#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "include/cubenet/log/logging.h"
#include "pamir/cetina/cetina.h"

bool Metrics::enable_cetina_ = false;

void Metrics::InitCetina(const cubenet::Properties& prop) {
    CUBE_LOG_DEBUG("dump props");
    prop.Dump();
    auto job_name = prop.GetPropertyWithDefault("property.cetina.job_name", std::string("cubenet"));
    auto instance_name = prop.GetPropertyWithDefault("property.cetina.instance_name", std::string("detault_instance"));
    auto remote_host =
        prop.GetPropertyWithDefault("property.cetina.remote_host", std::string(""));
    auto remote_port = prop.GetPropertyWithDefault("property.cetina.remote_port", std::string("80"));
    auto push_interval = prop.GetPropertyWithDefault("property.cetina.push_interval_sec", uint64_t(1));
    auto enable_cetina = prop.GetPropertyWithDefault("property.cetina.enable", false);
    if (remote_host.empty()) {
        enable_cetina = false;
    }
    auto monitor_process = prop.GetPropertyWithDefault("property.cetina.monitor_process", true);
    CUBE_LOG_INFO(
        "metrics >> job_name: %s instance: %s remote_host: %s remote_port: %s push_interval: %lu enable_cetina: %s "
        "monitor_process: %s",
        job_name.c_str(),
        instance_name.c_str(),
        remote_host.c_str(),
        remote_port.c_str(),
        push_interval,
        enable_cetina ? "true" : "false",
        monitor_process ? "true" : "false");

    enable_cetina_ = enable_cetina;
    if (enable_cetina_) {
        pamir::cetina::CetinaOption option(job_name,
                                           instance_name,
                                           remote_host,
                                           remote_port,
                                           push_interval,
                                           enable_cetina,
                                           monitor_process);
        pamir::cetina::InitCetina(option);
    }
    CUBE_LOG_INFO("metrics InitCetina finished");
}

void Metrics::UninitCetina() {
    CUBE_LOG_INFO("metrics UninstallCetina");
    if (enable_cetina_) {
        pamir::cetina::UninitCetina();
    }
}

double Metrics::GetDuration(const SteadyTimePoint& start) {
    auto end = std::chrono::steady_clock::now();
    return std::abs(std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()) / 1e9;
}

double Metrics::GetDurationMS(const SteadyTimePoint& start) {
    auto end = std::chrono::steady_clock::now();
    return std::abs(std::chrono::duration_cast<std::chrono::microseconds>(end - start).count()) / 1e3;
}

uint32_t Metrics::GetDurationMS(const uint32_t& start) {
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    auto end_time = static_cast<uint32_t>(timestamp & 0xFFFFFFFF);
    return (start > end_time) ? (start - end_time) : (end_time - start);
}

/*
std::string Metrics::GetLocalIP() {
    std::system(
        "ip addr | grep inet |grep -v inet6 | grep -v 127.0.0.1 | awk '{print $2}' | awk -F '/' '{print $1}'| head -1 "
        "> tmp_ip");
    std::stringstream ss;
    ss << std::ifstream("tmp_ip").rdbuf();
    std::string ret = ss.str();
    auto it = ret.find('\t');
    if (it != std::string::npos) {
        ret.erase(it);
    }
    auto it2 = ret.find('\n');
    if (it2 != std::string::npos) {
        ret.erase(it2);
    }
    return ret;
}
*/

std::string Metrics::GetLocalIP() {
    struct ifaddrs* ifaddr = nullptr;
    if (getifaddrs(&ifaddr) == -1) {
        // can throw exception or return empty based on your error handling strategy
        return "";
    }
    std::string ip;
    for (struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == nullptr) {
            continue;
        }
        // only care about IPv4
        if (ifa->ifa_addr->sa_family != AF_INET) {
            continue;
        }
        // skip loopback (127.0.0.1)
        if (ifa->ifa_flags & IFF_LOOPBACK) {
            continue;
        }
// prefer interfaces that are "up" with address (more reliable)
// if you want strictly "default route" interface, can combine with getroute etc, but for most scenarios this is enough
        if (!(ifa->ifa_flags & IFF_UP)) {
            continue;
        }
        auto* sa = reinterpret_cast<struct sockaddr_in*>(ifa->ifa_addr);
        char addr_buf[INET_ADDRSTRLEN] = {0};

        if (inet_ntop(AF_INET, &sa->sin_addr, addr_buf, sizeof(addr_buf)) != nullptr) {
            std::string candidate(addr_buf);
// common strategy: take the first non-loopback IPv4 address (usually the primary network card)
// if you have multiple NIC requirements, can change to return vector<string> or sort by interface name
            if (ip.empty()) {
                ip = std::move(candidate);
// break;   // uncomment if you only want the "first" one
            }
        }
    }
    freeifaddrs(ifaddr);
    return ip;  // if not found, return empty string
}
