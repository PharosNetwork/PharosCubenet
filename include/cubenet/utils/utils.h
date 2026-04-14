// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_UTILS_UTILS_H_
#define CUBE_NET_UTILS_UTILS_H_

#include <stdio.h>
#include <unistd.h>
#include <cstdint>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include <openssl/asn1.h>
#include <openssl/bio.h>
#include <openssl/conf.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <arpa/inet.h>

#include "include/cubenet/common/type_define.h"

namespace cubenet {

bool ReadFileContent(const std::string& file, bytes& content);
bool ReadFileContent(const std::string& file, std::string& content);
bool WriteFileContent(const std::string& file, const bytes& content);
bool WriteFileContent(const std::string& file, const std::string& content);
bool FileExists(const std::string& path);

int BytesToIntBig(bytes src, int offset);
uint32_t BytesToUInt32(const uint8_t* data);
void UInt32ToBytes(bytes* data, uint32_t n);

std::vector<std::string> Split(const std::string& s, char delimiter);
uint64_t GetCurrentTimestamp();
uint64_t GetCurrentNanoTimestamp();
uint64_t GetSteadyTimestamp();
ssize_t GetPassword(char* passwd, size_t len, FILE* stream);
bool GetPassword(std::string& passwd, const std::string& info);

bool SetCurrentThreadName(const char* name);
void SetCurrentThreadPriority(int prio);

std::string GetCurrentGmtTime();
std::string GetProgramName();

// used by base chain
uint64_t Readu64_be(const bytes& data);
uint64_t Readu64_be(const std::string& data);
uint32_t Readu32_be(const bytes& data);
uint32_t Readu32_be(const std::string& data);
uint16_t Readu16_be(const bytes& data);
void Writeu64_be(uint64_t val, bytes& data);
void Writeu64_be(uint64_t val, std::string& data);
void Writeu32_be(uint32_t val, bytes& data);
void Writeu32_be(uint32_t val, std::string& data);
void Writeu16_be(uint16_t val, bytes& data);

std::string GetProcessKey(const h256& id);

pid_t Gettid(void);

std::string IntToString(uint64_t a);
uint64_t StringToUInt64(std::string str);
bool StringToBool(std::string str);
uint16_t BytesToUInt16(const uint8_t* data);
std::string GetCurrentWorkingDir();

// string --> int,size_t,etc.
template <typename T>
T Convert(const std::string& s) {
    T t;
    std::stringstream stream;
    stream << s;
    stream >> t;
    return t;
}

// int,size_t,etc. -> string
template <typename T>
std::string Convert(T t) {
    std::ostringstream os;
    os << t;
    std::string result;
    std::istringstream is(os.str());
    is >> result;
    return result;
}

bool GetUidAndGid(const std::string& user, uid_t& uid, gid_t& gid);

int SetFdCloseOnExec(int fd);

template <typename T>
bool IsValidVector(const std::vector<T>& t) {
    return t.size() > 0;
}

uint64_t GetCurrentTimeMsec();
uint64_t GetCurrentTimeMicSec();
void TrimString(std::string& in_str);
void SleepUs(uint64_t time_us);
void SleepMs(uint64_t time_ms);

std::string RandomString(size_t size);
std::mt19937& random_number_generator();
std::mutex& random_number_generator_mutex();

int32_t RandomInt32();
uint32_t RandomUint32();
uint64_t RandomUint64();
uint16_t RandomUint16();

template <typename String>
String GetRandomString(size_t size) {
    std::uniform_int_distribution<> distribution(0, 255);
    String random_string(size, 0);
    {
        std::lock_guard<std::mutex> lock(random_number_generator_mutex());
        std::generate(random_string.begin(), random_string.end(),
                      [&] { return distribution(random_number_generator()); });
    }
    return random_string;
}

std::string RandomAscString(size_t size);

std::string HexEncodeBuf(const char* buf, uint32_t size);
std::string HexEncode(const std::string& str);
std::string HexDecode(const std::string& str);
std::string HexSubstr(const std::string& str);
std::string Base64Encode(const std::string& str);
std::string Base64Decode(const std::string& str);

std::string GetPubkeyFromX509(X509* cert);
std::string GetPubkeyFromCertFile(const std::string& cert_file);
std::string GetPubkeyFromCertStr(const std::string& cert_str);
std::string readFileIntoString(const std::string& path);

int CheckIpVersion(const char* src);
std::string resolveDomainIPv4(const std::string& domain);


bool isDomain(const std::string &domain);
bool isIPv4(const std::string &ip);
bool isIPv6(const std::string &ip);
std::string getCurrentThreadId();
std::vector<std::string> GetNetworkInterfaces();

template<class InputIt1, class InputIt2, class OutputIt, class Compare>
OutputIt cube_set_intersection(InputIt1 first1, InputIt1 last1,
                          InputIt2 first2, InputIt2 last2,
                          OutputIt d_first, Compare comp) {
    while (first1 != last1 && first2 != last2) {
        if (comp(*first1, *first2)) {
            ++first1;
        } else {
            if (!comp(*first2, *first1)) {
                *d_first++ = *first1++; // *first1 and *first2 are equivalent.
            }
            ++first2;
        }
    }
    return d_first;
}

// TCP state code mapping table
const std::unordered_map<std::string, std::string> g_tcp_states = {
    {"00", "UNKNOWN"},   {"01", "ESTABLISHED"}, {"02", "SYN_SENT"},
    {"03", "SYN_RECV"},  {"04", "FIN_WAIT1"},   {"05", "FIN_WAIT2"},
    {"06", "TIME_WAIT"}, {"07", "CLOSE"},       {"08", "CLOSE_WAIT"},
    {"09", "LAST_ACK"},  {"0A", "LISTEN"},      {"0B", "CLOSING"}
};
class network_metric_info {
public:
    network_metric_info() = default;
    ~network_metric_info() = default;
    uint32_t total_connections_{0};
    uint32_t total_tx_size_{0};
    uint32_t total_rx_size_{0};
    uint32_t total_retrnsmt_{0};
    std::unordered_map<std::string, int> state_counts_;
};
int analyze_tcp_connections(network_metric_info& out);

bool SafeDecrement(std::atomic<uint64_t>& atom);
bool SafeDecrement(std::atomic<uint32_t>& atom);

int64_t TimeTaking(std::chrono::time_point<std::chrono::system_clock> begin);

// Safe float parsing to prevent exception crashes from malformed input
// Returns true if parsing succeeded, false otherwise
// On failure, result is set to default_val
bool SafeParseFloat(const std::string& str, float& result, float default_val = 0.0f);

// ============================================================================
// Routing Signature Functions (for dual-confirmation mechanism)
// ============================================================================

namespace mycrypto {
class Keypair;
}

// Compute hash for edge signature: hash(node_a || node_b || weight || rtt || timestamp)
// Returns the hash as a bytes vector
bytes ComputeEdgeHash(const std::string& node_a, const std::string& node_b,
                      float weight, float rtt, uint64_t timestamp);

// Sign an edge using the node's keypair
// Returns true on success, false on failure
bool SignEdge(const mycrypto::Keypair& keypair,
              const std::string& node_a, const std::string& node_b,
              float weight, float rtt, uint64_t timestamp,
              bytes& signature,
              const std::string& app_version = "");

// Verify an edge signature
// Returns true if signature is valid, false otherwise
bool VerifyEdgeSignature(const std::string& pubkey,
                         const std::string& node_a, const std::string& node_b,
                         float weight, float rtt, uint64_t timestamp,
                         const bytes& signature,
                         const std::string& app_version = "");

// Sign endpoint for Ping/Pong message
// The signature covers: ip || port || protocol || address_type || timestamp
bool SignEndpoint(const mycrypto::Keypair& keypair,
                  const std::string& ip, uint32_t port,
                  uint32_t protocol, uint32_t address_type,
                  uint64_t timestamp,
                  bytes& signature);

// Verify endpoint signature
bool VerifyEndpointSignature(const std::string& pubkey,
                             const std::string& ip, uint32_t port,
                             uint32_t protocol, uint32_t address_type,
                             uint64_t timestamp,
                             const bytes& signature);

}  // namespace cubenet

#endif  // CUBE_NET_UTILS_UTILS_H_
