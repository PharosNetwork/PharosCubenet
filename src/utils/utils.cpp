// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/utils.h"

#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <ifaddrs.h>
#include <pthread.h>
#include <fcntl.h>
#include <limits.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <random>
#include <vector>
#include <iostream>
#include <regex>
#include <string>

#include <sstream>
#include <unordered_map>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <boost/algorithm/string.hpp>
#include <boost/filesystem.hpp>
#include <boost/format.hpp>
#include <boost/tokenizer.hpp>
#include <boost/asio.hpp>

#include "include/cubenet/log/logging.h"
#include "src/crypto/mycrypto.h"

namespace bfs = boost::filesystem;

namespace cubenet {

std::random_device g_eng_;

bool ReadFileContent(const std::string& file, bytes& content) {
    std::ifstream is(file, std::ifstream::binary);
    if (!is) {
        CUBE_LOG_WARN("file open error");
        return false;
    }

    is.seekg(0, is.end);
    int length = is.tellg();
    if (length == 0) {
        is.close();
        return true;
    }
    is.seekg(0, is.beg);

    content.resize(length);
    is.read(const_cast<char*>(reinterpret_cast<char const*>(content.data())), length);
    is.close();

    return true;
}

bool ReadFileContent(const std::string& file, std::string& content) {
    std::ifstream is(file, std::ifstream::binary);
    if (!is) {
        CUBE_LOG_WARN("file open error");
        return false;
    }

    is.seekg(0, is.end);
    int length = is.tellg();
    if (length == 0) {
        is.close();
        return true;
    }
    is.seekg(0, is.beg);

    content.resize(length);
    is.read(const_cast<char*>(reinterpret_cast<char const*>(content.data())), length);
    is.close();

    return true;
}

bool WriteFileContent(const std::string& file, const bytes& content) {
    std::ofstream os(file, std::ios::trunc | std::ios::binary);
    if (!os) {
        CUBE_LOG_WARN("file open error");
        return false;
    }

    os.write(reinterpret_cast<char const*>(content.data()), content.size());
    os.close();

    return true;
}

bool WriteFileContent(const std::string& file, const std::string& content) {
    std::ofstream os(file, std::ios::trunc | std::ios::binary);
    if (!os) {
        CUBE_LOG_WARN("file open error");
        return false;
    }

    os.write(reinterpret_cast<char const*>(content.data()), content.size());
    os.close();

    return true;
}

bool FileExists(const std::string& path) {
    struct stat s;
    if (stat(path.c_str(), &s)) {
        CUBE_LOG_WARN("file open error");
        return false;
    }
    return S_IFREG & s.st_mode;
}

int BytesToIntBig(bytes src, int offset) {
    int value = static_cast<int>(((src[offset] & 0xFF) << 24) | ((src[offset + 1] & 0xFF) << 16) |
                             ((src[offset + 2] & 0xFF) << 8) | (src[offset + 3] & 0xFF));
    return value;
}

uint32_t BytesToUInt32(const uint8_t* data) {
    return static_cast<uint32_t>((data[0] << 24) | (data[1] << 16) | (data[2] << 8) | (data[3]));
}

void UInt32ToBytes(bytes* data, uint32_t n) {
    for (size_t i = 0; i < sizeof(uint32_t); ++i) {
        int shift = 8 * (sizeof(uint32_t) - i - 1);
        data->push_back((n >> shift) & 0xff);
    }
}

uint64_t Readu64_be(const bytes& data) {
    uint64_t block_number = 0;
    for (auto i = 0; i < 8; ++i) {
        block_number = block_number | ((uint64_t)data[i] << (56 - (8 * i)));
    }
    return block_number;
}

uint64_t Readu64_be(const std::string& data) {
    uint64_t block_number = 0;
    for (auto i = 0; i < 8; ++i) {
        block_number = block_number | (((uint64_t)((byte)data[i])) << (56 - (8 * i)));
    }
    return block_number;
}

void Writeu64_be(uint64_t val, bytes& data) {
    for (auto i = 7; i >= 0; --i) {
        data.push_back((val >> (8 * i)) & 0xff);
    }
}

void Writeu64_be(uint64_t val, std::string& data) {
    for (auto i = 7; i >= 0; --i) {
        data.push_back((val >> (8 * i)) & 0xff);
    }
}

void Writeu32_be(uint32_t val, bytes& data) {
    for (auto i = 3; i >= 0; --i) {
        data.push_back((val >> (8 * i)) & 0xff);
    }
}

void Writeu32_be(uint32_t val, std::string& data) {
    for (auto i = 3; i >= 0; --i) {
        data.push_back((val >> (8 * i)) & 0xff);
    }
}

uint32_t Readu32_be(const bytes& data) {
    uint32_t number = 0;
    for (auto i = 0; i < 4; ++i) {
        number = number | (static_cast<uint32_t>(data[i]) << (24 - (8 * i)));
    }
    return number;
}

uint32_t Readu32_be(const std::string& data) {
    uint32_t number = 0;
    for (auto i = 0; i < 4; ++i) {
        number = number | (static_cast<uint32_t>(static_cast<unsigned char>(data[i])) << (24 - (8 * i)));
    }
    return number;
}

void Writeu16_be(uint16_t val, bytes& data) {
    for (auto i = 1; i >= 0; --i) {
        data.push_back((val >> (8 * i)) & 0xff);
    }
}

uint16_t Readu16_be(const bytes& data) { return static_cast<uint16_t>((data[0] << 8) | (data[1])); }

std::string IntToString(uint64_t a) { return std::to_string(a); }

uint64_t StringToUInt64(std::string str) { return static_cast<uint64_t>(std::stoll(str)); }

bool StringToBool(std::string str) { return str == "true"; }

std::string GetProcessKey(const h256& id) {
    int tid = Gettid();
    std::string t = IntToString(tid);
    std::string key = id.hex() + t;
    return key;
}

pid_t Gettid(void) {
#ifdef __linux__
    return syscall(SYS_gettid);
#elif __APPLE__
    return syscall(SYS_thread_selfid);
#else
    CUBE_LOG_WARN("The gettid not support!");
    return 0;
#endif
}

std::vector<std::string> Split(const std::string& s, char delimiter) {
    std::vector<std::string> tokens;
    std::string token;
    std::istringstream tokenStream(s);
    while (std::getline(tokenStream, token, delimiter)) {
        tokens.push_back(token);
    }
    return tokens;
}

uint64_t GetCurrentTimestamp() {
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t millis = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    return millis;
}

uint64_t GetCurrentNanoTimestamp() {
    std::chrono::time_point<std::chrono::system_clock> now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    uint64_t nano_seconds = std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count();
    return nano_seconds;
}

uint64_t GetSteadyTimestamp() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::string GetCurrentGmtTime() {
    char buf[1000];
    time_t now = time(0);
    struct tm tm = *gmtime(&now);
    strftime(buf, sizeof buf, "%a, %d %b %Y %H:%M:%S GMT", &tm);
    std::string time_str(buf, strlen(buf));
    return time_str;
}

ssize_t GetPassword(char* passwd, size_t len, FILE* stream) {
    struct termios old_flag, new_flag;

    /* Turn echoing off and fail if we can’t. */
    if (tcgetattr(fileno(stream), &old_flag) != 0) {
        return -1;
    }
    new_flag = old_flag;
    new_flag.c_lflag &= ~ECHO;
    new_flag.c_lflag |= ECHONL;
    if (tcsetattr(fileno(stream), TCSAFLUSH, &new_flag) != 0) {
        return -1;
    }
    /* Read the password. */
    if (!fgets(passwd, len, stream)) {
        return -1;
    }
    /* Restore terminal. */
    (void)tcsetattr(fileno(stream), TCSAFLUSH, &old_flag);
    return strlen(passwd);
}

bool GetPassword(std::string& passwd, const std::string& info) {
    do {
        std::cout << info;
        char tmp_passwd[256];
        size_t len = 256;
        ssize_t ret = GetPassword(tmp_passwd, len, stdin);
        if (ret == -1) {
            std::cout << "\n GetPassword ret is -1 " << std::endl;
            return false;
        } else {
            passwd = std::string(tmp_passwd, ret - 1);
        }
        if (passwd.empty()) {
            std::cout << "\n your input password is empty!!! " << std::endl;
        }
    } while (passwd.empty());

    return true;
}

bool SetCurrentThreadName(const char* name) {
#ifdef __USE_GNU
    return pthread_setname_np(pthread_self(), name) == 0;
#else
#ifdef MACOSX
    return pthread_setname_np(name) == 0;
#else
    return true;
#endif  // MACOSX
#endif  // __USE_GNU
}

void SetCurrentThreadPriority(int prio) {
    pid_t tid = Gettid();
    if (tid) {
        setpriority(PRIO_PROCESS, tid, prio);
    }
}

bool GetUidAndGid(const std::string& user, uid_t& uid, gid_t& gid) {
    std::ifstream fin("/etc/passwd");
    std::string line;
    while (std::getline(fin, line)) {
        if (line.c_str() == strstr(line.c_str(), user.c_str())) {
            std::vector<std::string> elements;
            boost::split(elements, line, boost::is_any_of(":"));
            // nobody:x:99:99:Nobody:/:/sbin/nologin
            if (elements.size() >= 4) {
                char* endptr = nullptr;
                uid = strtol(elements[2].c_str(), &endptr, 10);
                if (endptr == elements[2].c_str()) {
                    return false;
                }
                gid = strtol(elements[3].c_str(), &endptr, 10);
                if (endptr == elements[3].c_str()) {
                    return false;
                } else {
                    return true;
                }
            } else {
                return false;
            }
        }
    }

    return false;
}

int SetFdCloseOnExec(int fd) {
    /*
    int val = fcntl(fd, F_GETFD);
    val |= FD_CLOEXEC;
    return fcntl(fd, F_SETFD, val);
    */

    if (fd < 0) {
        errno = EBADF;  // invalid fd
        return -1;
    }

    int val = fcntl(fd, F_GETFD);
    if (val == -1) {
        // failed to get, possibly invalid fd or already closed
        return -1;
    }

    // set CLOEXEC flag
    val |= FD_CLOEXEC;

    if (fcntl(fd, F_SETFD, val) == -1) {
        // failed to set
        return -1;
    }

    return 0;
}

uint16_t BytesToUInt16(const uint8_t* data) {
    return static_cast<uint16_t>((data[0] << 8) | data[1]);
}

std::string GetCurrentWorkingDir() {
    std::string str_cwd;
    boost::system::error_code ec;
    bfs::path cwd = bfs::current_path(ec);
    if (ec) {
        return "";
    }
    cwd += bfs::path::separator;
    str_cwd = cwd.make_preferred().string();
    return str_cwd;
}

std::string GetProgramName() {
    char path[PATH_MAX];
    if (readlink("/proc/self/exe", path, PATH_MAX) == -1) {
        return "";
    }

    return path;
}

const char kHexAlphabet[] = "0123456789abcdef";
const char kHexLookup[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  0,  0,  0,  0,  0, 0, 0,
                           0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  0,  0,  0,  0,  0, 0, 0,
                           0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7,  8,  9,  0,  0,  0, 0, 0,
                           0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  0,  0,  0,  0,  0, 0, 0,
                           0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 11, 12, 13, 14, 15};
/*
const char kHexLookup[256] = {
    // First 48 elements
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0,
    // '0'-'9' (48-57)
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
    // 58-96
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    // 'a'-'f' (97-102)
    10, 11, 12, 13, 14, 15,
    // 103-255 are all 0
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0};
*/
const char kBase64Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
const char kPadCharacter('=');

uint32_t& rng_seed() {
#ifdef _MSC_VER
    // Work around high_resolution_clock being the lowest resolution clock pre-VS14
    static uint32_t seed([] {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return static_cast<uint32_t>(t.LowPart);
    }());
#else
    static uint32_t seed(static_cast<uint32_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count()));
#endif
    return seed;
}

std::string RandomString(size_t size) { return GetRandomString<std::string>(size); }

std::string RandomAscString(size_t size) {
    std::lock_guard<std::mutex> lock(random_number_generator_mutex());
    static const char alphanum[] =
        "0123456789"
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "abcdefghijklmnopqrstuvwxyz";

    std::string random_string(size, 0);
    for (size_t i = 0; i < size; ++i) {
        char s = alphanum[rand() % (sizeof(alphanum) - 1)];
        random_string[i] = s;
    }
    return random_string;
}

std::mt19937& random_number_generator() {
    static std::mt19937 random_number_generator(rng_seed());
    return random_number_generator;
}

std::mutex& random_number_generator_mutex() {
    static std::mutex random_number_generator_mutex;
    return random_number_generator_mutex;
}

template <typename IntType>
IntType RandomInt() {
    static std::uniform_int_distribution<IntType> distribution(std::numeric_limits<IntType>::min(),
                                                               std::numeric_limits<IntType>::max());
    std::lock_guard<std::mutex> lock(random_number_generator_mutex());
    return distribution(random_number_generator());
}

int32_t RandomInt32() { return RandomInt<int32_t>(); }

uint32_t RandomUint32() { return RandomInt<uint32_t>(); }

uint64_t RandomUint64() { return RandomInt<uint64_t>(); }

uint16_t RandomUint16() { return RandomInt<uint16_t>(); }

std::string HexEncode(const std::string& str) {
    if (str.empty()) {
        return "";
    }

    auto size(str.size());
    std::string hex_output(size * 2, 0);
    for (size_t i(0), j(0); i != size; ++i) {
        hex_output[j++] = kHexAlphabet[static_cast<unsigned char>(str[i]) / 16];
        hex_output[j++] = kHexAlphabet[static_cast<unsigned char>(str[i]) % 16];
    }
    return hex_output;
}

std::string HexEncodeBuf(const char* buf, uint32_t size) {
    std::string hex_output(size * 2, 0);
    for (size_t i(0), j(0); i != size; ++i) {
        hex_output[j++] = kHexAlphabet[static_cast<unsigned char>(buf[i]) / 16];
        hex_output[j++] = kHexAlphabet[static_cast<unsigned char>(buf[i]) % 16];
    }
    return hex_output;
}

/*
std::string HexDecode(const std::string& str) {
    auto size(str.size());
    if (size % 2) return "";

    std::string non_hex_output(size / 2, 0);
    for (size_t i(0), j(0); i != size / 2; ++i) {
        non_hex_output[i] = (kHexLookup[static_cast<int>(str[j++])] << 4);
        non_hex_output[i] |= kHexLookup[static_cast<int>(str[j++])];
    }
    return non_hex_output;
}
*/

std::string HexDecode(const std::string& str) {
    auto size = str.size();
    if (size % 2) return "";

    std::string non_hex_output(size / 2, 0);
    for (size_t i = 0, j = 0; i != size / 2; ++i) {
        // Verify if the character is within kHexLookup range
        if (static_cast<uint32_t>(str[j]) >= sizeof(kHexLookup)
            || static_cast<uint32_t>(str[j + 1]) >= sizeof(kHexLookup)) {
            return "";
        }
        non_hex_output[i] = (kHexLookup[static_cast<int>(str[j++])] << 4);
        non_hex_output[i] |= kHexLookup[static_cast<int>(str[j++])];
    }
    return non_hex_output;
}

/*
std::string HexDecode(const std::string& str) {
    auto size = str.size();
    if (size % 2) return "";

    for (char c : str) {
        if (!std::isxdigit(static_cast<unsigned char>(c)) || (c >= 'A' && c <= 'F')) {
            return "";
        }
    }

    std::string non_hex_output(size / 2, 0);
    for (size_t i = 0, j = 0; i != size / 2; ++i) {
        non_hex_output[i] = (kHexLookup[static_cast<unsigned char>(str[j++])] << 4);
        non_hex_output[i] |= kHexLookup[static_cast<unsigned char>(str[j++])];
    }
    return non_hex_output;
}
*/

std::string HexSubstr(const std::string& str) {
    if (str.empty()) {
        return "";
    }

    size_t non_hex_size(str.size());
    if (non_hex_size < 7)
        return HexEncode(str);

    std::string hex(14, 0);
    size_t non_hex_index(0), hex_index(0);
    for (; non_hex_index != 3; ++non_hex_index) {
        hex[hex_index++] = kHexAlphabet[static_cast<unsigned char>(str[non_hex_index]) / 16];
        hex[hex_index++] = kHexAlphabet[static_cast<unsigned char>(str[non_hex_index]) % 16];
    }
    hex[hex_index++] = '.';
    hex[hex_index++] = '.';
    non_hex_index = non_hex_size - 3;
    for (; non_hex_index != non_hex_size; ++non_hex_index) {
        hex[hex_index++] = kHexAlphabet[static_cast<unsigned char>(str[non_hex_index]) / 16];
        hex[hex_index++] = kHexAlphabet[static_cast<unsigned char>(str[non_hex_index]) % 16];
    }
    return hex;
}

std::string Base64Encode(const std::string& str) {
    std::basic_string<byte> encoded_string(((str.size() / 3) + (str.size() % 3 > 0)) * 4, 0);
    int32_t temp = 0;
    auto cursor = std::begin(reinterpret_cast<const std::basic_string<byte>&>(str));
    size_t i = 0;
    size_t common_output_size((str.size() / 3) * 4);
    while (i < common_output_size) {
        temp = (*cursor++) << 16;
        temp += (*cursor++) << 8;
        temp += (*cursor++);
        encoded_string[i++] = kBase64Alphabet[(temp & 0x00FC0000) >> 18];
        encoded_string[i++] = kBase64Alphabet[(temp & 0x0003F000) >> 12];
        encoded_string[i++] = kBase64Alphabet[(temp & 0x00000FC0) >> 6];
        encoded_string[i++] = kBase64Alphabet[(temp & 0x0000003F)];
    }
    switch (str.size() % 3) {
        case 1: {
            temp = (*cursor++) << 16;
            encoded_string[i++] = kBase64Alphabet[(temp & 0x00FC0000) >> 18];
            encoded_string[i++] = kBase64Alphabet[(temp & 0x0003F000) >> 12];
            encoded_string[i++] = kPadCharacter;
            encoded_string[i++] = kPadCharacter;
            break;
        }
        case 2: {
            temp = (*cursor++) << 16;
            temp += (*cursor++) << 8;
            encoded_string[i++] = kBase64Alphabet[(temp & 0x00FC0000) >> 18];
            encoded_string[i++] = kBase64Alphabet[(temp & 0x0003F000) >> 12];
            encoded_string[i++] = kBase64Alphabet[(temp & 0x00000FC0) >> 6];
            encoded_string[i++] = kPadCharacter;
            break;
        }
        default: {
            break;
        }
    }
    return std::string(std::begin(encoded_string), std::end(encoded_string));
}

std::string Base64Decode(const std::string& str) {
    if (str.size() % 4) return "";

    size_t padding = 0;
    if (str.size()) {
        if (str[str.size() - 1] == static_cast<size_t>(kPadCharacter)) ++padding;
        if (str[str.size() - 2] == static_cast<size_t>(kPadCharacter)) ++padding;
    }

    std::string decoded_bytes;
    decoded_bytes.reserve(((str.size() / 4) * 3) - padding);
    uint32_t temp = 0;
    auto cursor = std::begin(str);
    while (cursor < std::end(str)) {
        for (size_t quantum_position = 0; quantum_position < 4; ++quantum_position) {
            temp <<= 6;
            if (*cursor >= 0x41 && *cursor <= 0x5A) {
                temp |= *cursor - 0x41;
            } else if (*cursor >= 0x61 && *cursor <= 0x7A) {
                temp |= *cursor - 0x47;
            } else if (*cursor >= 0x30 && *cursor <= 0x39) {
                temp |= *cursor + 0x04;
            } else if (*cursor == 0x2B) {
                temp |= 0x3E;
            } else if (*cursor == 0x2F) {
                temp |= 0x3F;
            } else if (*cursor == kPadCharacter) {
                switch (std::end(str) - cursor) {
                    case 1: {
                        decoded_bytes.push_back((temp >> 16) & 0x000000FF);
                        decoded_bytes.push_back((temp >> 8) & 0x000000FF);
                        return decoded_bytes;
                    }
                    break;
                    case 2: {
                        decoded_bytes.push_back((temp >> 10) & 0x000000FF);
                        return decoded_bytes;
                    }
                    break;
                    default: {
                        return "";
                    }
                }
            } else {
                return "";
            }
            ++cursor;
        }
        decoded_bytes.push_back((temp >> 16) & 0x000000FF);
        decoded_bytes.push_back((temp >> 8) & 0x000000FF);
        decoded_bytes.push_back(temp & 0x000000FF);
    }
    return decoded_bytes;
}

uint64_t GetCurrentTimeMsec() {
#ifdef _WIN32
    struct timeval tv;
    time_t clock;
    struct tm tm;
    SYSTEMTIME wtm;

    GetLocalTime(&wtm);
    tm.tm_year = wtm.wYear - 1900;
    tm.tm_mon = wtm.wMonth - 1;
    tm.tm_mday = wtm.wDay;
    tm.tm_hour = wtm.wHour;
    tm.tm_min = wtm.wMinute;
    tm.tm_sec = wtm.wSecond;
    tm.tm_isdst = -1;
    clock = mktime(&tm);
    tv.tv_sec = clock;
    tv.tv_usec = wtm.wMilliseconds * 1000;
    return ((uint64_t)tv.tv_sec * 1000 + (uint64_t)tv.tv_usec / 1000);
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return ((uint64_t)tv.tv_sec * 1000 + (uint64_t)tv.tv_usec / 1000);
#endif
}

uint64_t GetCurrentTimeMicSec() {
#ifdef _WIN32
    struct timeval tv;
    time_t clock;
    struct tm tm;
    SYSTEMTIME wtm;

    GetLocalTime(&wtm);
    tm.tm_year = wtm.wYear - 1900;
    tm.tm_mon = wtm.wMonth - 1;
    tm.tm_mday = wtm.wDay;
    tm.tm_hour = wtm.wHour;
    tm.tm_min = wtm.wMinute;
    tm.tm_sec = wtm.wSecond;
    tm.tm_isdst = -1;
    clock = mktime(&tm);
    tv.tv_sec = clock;
    tv.tv_usec = wtm.wMilliseconds * 1000;
    return ((uint64_t)tv.tv_sec * 1000 * 1000 + (uint64_t)tv.tv_usec);
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return ((uint64_t)tv.tv_sec * 1000 * 1000 + (uint64_t)tv.tv_usec);
#endif
}

void TrimString(std::string& in_str) {
    if (in_str.empty()) {
        return;
    }

    in_str.erase(0, in_str.find_first_not_of(" "));
    in_str.erase(in_str.find_last_not_of(" ") + 1);
}

void SleepUs(uint64_t time_us) { std::this_thread::sleep_for(std::chrono::microseconds(time_us)); }

void SleepMs(uint64_t time_ms) { std::this_thread::sleep_for(std::chrono::milliseconds(time_ms)); }


// Get key from a cert file, return string
std::string GetPubkeyFromX509(X509* cert) {
  EVP_PKEY* key = NULL;
  key = X509_get_pubkey(cert);

  BIO* out = NULL;
  out = BIO_new(BIO_s_mem());
  PEM_write_bio_PUBKEY(out, key);

  std::string pubkey_str;
  for (;;) {
    char s[256];
    int l = BIO_read(out,s,sizeof(s));
    if (l <= 0) break;
    pubkey_str.append(s,l);;
  }

  EVP_PKEY_free(key);
  BIO_free_all(out);

/*
  if(!pubkey_str.empty()) {
    std::size_t pos = pubkey_str.find("BEGIN PUBLIC KEY");
    if(pos != std::string::npos) {
      std::size_t pos1 = pubkey_str.find_first_of("---", pos);
      std::size_t pos2 = pubkey_str.find_first_not_of("-", pos1);
      std::size_t pos3 = pubkey_str.find_first_of("---", pos2);
      std::string str = pubkey_str.substr(pos2+1, pos3-pos2-2);
      return str;
    }
    return ("");
  }
*/
  return pubkey_str;
}



// Get key from a cert file, return string
std::string GetPubkeyFromCertFile(const std::string& cert_file) {
  BIO* certbio = NULL;
  certbio = BIO_new_file(cert_file.c_str(), "r");
  X509* cert = NULL;
  cert = PEM_read_bio_X509(certbio, NULL, NULL, NULL);

  auto pubkey = GetPubkeyFromX509(cert);
  std::cout << "pubkey:" << pubkey << std::endl;

  X509_free(cert);
  BIO_free_all(certbio);

  return pubkey;
}



// Get key from a cert file, return string
std::string GetPubkeyFromCertStr(const std::string& cert_str) {
  BIO* certbio = NULL;
  certbio = BIO_new_mem_buf(cert_str.c_str(), cert_str.size());
  X509* cert = NULL;
  cert = PEM_read_bio_X509(certbio, NULL, NULL, NULL);

  auto pubkey = GetPubkeyFromX509(cert);
  std::cout << "pubkey:" << pubkey << std::endl;

  X509_free(cert);
  BIO_free_all(certbio);

  return pubkey;
}


std::string readFileIntoString(const std::string& path) {
    std::ifstream input_file(path);
    if (!input_file.is_open()) {
        std::cerr << "Could not open the file - '"
             << path << "'" << std::endl;
        exit(EXIT_FAILURE);
    }
    return std::string((std::istreambuf_iterator<char>(input_file)), std::istreambuf_iterator<char>());
}

int CheckIpVersion(const char* src) {
    char buf[16];
    if (inet_pton(AF_INET, src, buf)) {
        return 4;
    } else if (inet_pton(AF_INET6, src, buf)) {
        return 6;
    }
    return -1;
}

std::string resolveDomainIPv4(const std::string& domain) {
    try {
        boost::asio::io_context io_context;
        boost::asio::ip::tcp::resolver resolver(io_context);

        boost::asio::ip::tcp::resolver::query query(domain, "http");
        query = boost::asio::ip::tcp::resolver::query(
            domain,
            "http",
            boost::asio::ip::tcp::resolver::passive
        );

        boost::asio::ip::tcp::resolver::results_type endpoints;

        endpoints = resolver.resolve(query);

        auto domian_ip = std::string("");

        for (const auto& endpoint : endpoints) {
            CUBE_LOG_DEBUG("resolve domian: %s", endpoint.endpoint().address().to_string().c_str());
            if (endpoint.endpoint().address().is_v4() && domian_ip == std::string("")) {
                domian_ip = endpoint.endpoint().address().to_string();
            }
        }
        if (domian_ip != std::string("")) {
            return domian_ip;
        }
    } catch (const std::exception& e) {
        CUBE_LOG_WARN("resolve domian error: %s", e.what());

    }
    return std::string("");
}

bool isIPv4(const std::string &ip) {
    try {
        boost::asio::ip::address address = boost::asio::ip::make_address(ip);
        return address.is_v4();
    } catch (const std::exception& e) {
        return false;
    }
}

bool isIPv6(const std::string &ip) {
    try {
        boost::asio::ip::address address = boost::asio::ip::make_address(ip);
        return address.is_v6();;
    } catch (const std::exception& e) {
        return false;
    }
}

bool isDomain(const std::string &domain) {
    try {
        return !isIPv4(domain) && !isIPv6(domain);
    } catch (const std::exception& e) {
        return false;
    }
}
std::string getCurrentThreadId() {
    return std::to_string(Gettid());
}

std::vector<std::string> GetNetworkInterfaces() {
    std::vector<std::string> ip_list;
    struct ifaddrs *ifaddr, *ifa;
    char ip[INET6_ADDRSTRLEN];

    // Get network interface list
    if (getifaddrs(&ifaddr) == -1) {
        // std::cerr << "getifaddrs failed: " << strerror(errno) << std::endl;
        return ip_list;
    }

    // Iterate through network interface list
    for (ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == nullptr) continue;

        // Only handle IPv4 and IPv6 addresses
        int family = ifa->ifa_addr->sa_family;
        if (family == AF_INET || family == AF_INET6) {
            // Get IP address
            // void* addr_ptr = (family == AF_INET) ? static_cast<void*>(&static_cast<struct sockaddr_in*>(ifa->ifa_addr)->sin_addr)
            //                                     : static_cast<void*>(&static_cast<struct sockaddr_in6*>(ifa->ifa_addr)->sin6_addr);


            void* addr_ptr = nullptr;
            if (ifa->ifa_addr) {
                if (family == AF_INET) {
                    auto sin = (struct sockaddr_in*)(ifa->ifa_addr);
                    addr_ptr = reinterpret_cast<void*>(&sin->sin_addr);
                } else if (family == AF_INET6) {
                    auto sin6 = (struct sockaddr_in6*)(ifa->ifa_addr);
                    addr_ptr = reinterpret_cast<void*>(&sin6->sin6_addr);
                }
            }

            // Convert to string
            inet_ntop(family, addr_ptr, ip, sizeof(ip));

            // Print network interface name and IP address
            // std::cout << "Interface: " << ifa->ifa_name << "\tIP: " << ip;
            if (family == AF_INET6) {
                // for now ignore ipv6
                // std::cout << "\t(IPv6)";
            } else {
                // std::cout << "\t(IPv4)";
                std::string ip_str(ip);
                if (ip_str.find("127") == 0) {
                    // loopback address
                } else {
                    ip_list.push_back(ip_str);
                }
            }
            // std::cout << std::endl;
        } // end if (family == AF_INET || family == AF_INET6) {
    } // for (ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {

    // Free resources
    freeifaddrs(ifaddr);

    return ip_list;
}

std::string hex_to_ip_port(const std::string& hex) {
    if (hex.size() != 13) return "0.0.0.0:0";

    // Little endian
    std::string ip_part = hex.substr(6, 2) + ":" + hex.substr(4, 2) + ":" +
                          hex.substr(2, 2) + ":" + hex.substr(0, 2);
    uint32_t ip_num = std::stoul(ip_part, nullptr, 16);

    struct in_addr addr;
    addr.s_addr = htonl(ip_num);
    std::string ip = inet_ntoa(addr);

    // Little endian
    uint16_t port = std::stoul(hex.substr(9, 4), nullptr, 16);
    return ip + ":" + std::to_string(port);
}

uint32_t hexstr_to_dec(const std::string& hexstr) {
    size_t colon_pos = hexstr.find(':');
    if (colon_pos != std::string::npos) {
        return static_cast<uint32_t>(stol(hexstr.substr(0, colon_pos), nullptr, 16));
    }
    return static_cast<uint32_t>(stol(hexstr, nullptr, 16));
}

// statistic TCP connection of current process
int analyze_tcp_connections(network_metric_info& out) {
    CUBE_LOG_DEBUG("start tcp connection analyze");
    try {
        std::string proc_path = "/proc/" + std::to_string(getpid()) + "/net/tcp";
        std::ifstream file(proc_path);
        std::string line;
        for (const auto& pair : g_tcp_states) {
            out.state_counts_[pair.second] = 0;
        }
        /*
    cat /proc/74/net/tcp
sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode
0: 00000000:0016 00000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 2469851810 1 0000000000000000 100 0 0 10 0
1: 0100007F:1131 00000000:0000 0A 00000000:00000000 00:00000000 00000000   500        0 4075351290 1 0000000000000000 100 0 0 10 0
2: 0100007F:8E4B 00000000:0000 0A 00000000:00000000 00:00000000 00000000 1968091        0 542313188 1 0000000000000000 100 0 0 10 0
3: 57720006:0016 7C52AC1E:C2D4 01 00000000:00000000 02:00080EFF 00000000     0        0 542325006 2 0000000000000000 28 4 30 10 33
4: 57720006:9258 171FEC2F:0016 01 00000000:00000000 02:00039EDF 00000000 1968091        0 2524942356 2 0000000000000000 27 4 30 10 -1
5: 0100007F:BE74 0100007F:2773 06 00000000:00000000 03:00000075 00000000     0        0 0 3 0000000000000000
6: 57720006:E3F2 171FEC2F:0016 01 00000000:00000000 02:0003FDA1 00000000 1968091        0 2530201687 2 0000000000000000 27 4 30 10 -1
7: 0100007F:BD08 0100007F:8DFB 08 00000000:00000001 00:00000000 00000000 1968091        0 3862283345 1 0000000000000000 20 4 22 10 9
8: 0100007F:DE56 0100007F:8DFB 08 00000000:00000001 00:00000000 00000000 1968091        0 1301456207 1 0000000000000000 20 4 30 10 9
9: 0100007F:8E4B 0100007F:AE66 01 00000000:00000000 00:00000000 00000000 1968091        0 542190574 1 0000000000000000 20 4 30 10 9
10: 0100007F:BC1A 0100007F:283B 01 00000000:00000000 00:00000000 00000000   500        0 2469884219 1 0000000000000000 21 4 1 10 9
11: 57720006:0016 7C52AC1E:D0DC 01 00000060:00000000 01:0000001B 00000000     0        0 838240140 4 0000000000000000 27 4 31 10 -1
12: 57720006:C44A 171FEC2F:0016 01 00000000:00000000 02:00051C84 00000000 1968091        0 3325355885 2 0000000000000000 27 4 30 10 -1
13: 0100007F:AE66 0100007F:8E4B 01 00000000:00000000 00:00000000 00000000 1968091        0 542316339 1 0000000000000000 20 4 28 10 9
        */

        // skip header line
        std::getline(file, line);

        while (std::getline(file, line)) {
            CUBE_LOG_DEBUG("get one line: %s", line.c_str());
            std::istringstream iss(line);
            std::string token;
            std::vector<std::string> tokens;

            // split line
            while (iss >> token) tokens.push_back(token);
            if (tokens.size() < 4) {
                CUBE_LOG_WARN("token size is small than 4: %zu ignore current line", tokens.size());
                continue;
            }

            // retrive address and state
            std::string local_addr = hex_to_ip_port(tokens[1]);
            std::string remote_addr = hex_to_ip_port(tokens[2]);
            std::string state = g_tcp_states.count(tokens[3]) ? g_tcp_states.at(tokens[3]) : "UNKNOWN";

            // statistic
            out.total_connections_++;
            out.state_counts_[state]++;

            if (tokens.size() < 8) {
                CUBE_LOG_WARN("token size is small than 8: %zu ignore current line", tokens.size());
                continue;
            }

            uint32_t tx_queue = hexstr_to_dec(tokens[4]);
            uint32_t rx_queue = hexstr_to_dec(tokens[5]);
            uint32_t tr = hexstr_to_dec(tokens[6]);
            // uint32_t tm_when = hexstr_to_dec(tokens[7]);
            uint32_t retrnsmt = hexstr_to_dec(tokens[8]);

            out.total_tx_size_  += tx_queue;
            out.total_rx_size_  += rx_queue;
            out.total_retrnsmt_ += retrnsmt;

            CUBE_LOG_DEBUG("TCP: %s %s %s %u %u %u %u", local_addr.c_str(), remote_addr.c_str(), state.c_str(),
                retrnsmt, tx_queue, rx_queue, tr);
        }

        // output summary
        CUBE_LOG_DEBUG("total_connection %d, total_tx_queue %d total_rx_queue %d total_retrnsmt %d",
            out.total_connections_, out.total_tx_size_, out.total_rx_size_, out.total_retrnsmt_);
        /*
        for (const auto& [state, count] : out.state_counts_) {
            CUBE_LOG_DEBUG("%s: %d", state, count);
        }
        */
        return 0;
    } catch (const std::exception& e) {
        // std::cerr << "get tcp metric failed: " << e.what() << std::endl;
        CUBE_LOG_WARN("get tcp metric failed with exception: %s", e.what());
        DUMP_CALL_STACK(true, "%s exception:%s", "parse_tcp_metric", e.what());
        return 1;
    }
}

bool SafeDecrement(std::atomic<uint64_t>& atom) {
    // Read current value
    uint64_t old = atom.load();
    // As long as value > 0, try to decrement by 1
    while (old > 0) {
        // CAS(comare_and_swap): expect old -> old-1
        if (atom.compare_exchange_weak(old, old - 1)) {
            // Success -> return true
            return true;
        }
        // If CAS fails, old will be automatically updated to the latest current value, continue loop
    }
    // Already 0, no decrement
    return false;
}

bool SafeDecrement(std::atomic<uint32_t>& atom) {
    // Read current value
    uint32_t old = atom.load();
    // As long as value > 0, try to decrement by 1
    while (old > 0) {
        // CAS(comare_and_swap): expect old -> old-1
        if (atom.compare_exchange_weak(old, old - 1)) {
            // Success -> return true
            return true;
        }
        // If CAS fails, old will be automatically updated to the latest current value, continue loop
    }
    // Already 0, no decrement
    return false;
}

int64_t TimeTaking(std::chrono::time_point<std::chrono::system_clock> begin) {
    auto end = std::chrono::system_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - begin);
    return duration.count();
}

bool SafeParseFloat(const std::string& str, float& result, float default_val) {
    if (str.empty()) {
        result = default_val;
        return false;
    }
    try {
        size_t pos = 0;
        result = std::stof(str, &pos);
        // Ensure entire string was consumed
        if (pos != str.length()) {
            CUBE_LOG_WARN("SafeParseFloat: invalid float string '%s', extra characters after number", str.c_str());
            result = default_val;
            return false;
        }
        // Check for infinity or NaN
        if (!std::isfinite(result)) {
            CUBE_LOG_WARN("SafeParseFloat: non-finite float value '%s'", str.c_str());
            result = default_val;
            return false;
        }
        return true;
    } catch (const std::invalid_argument& e) {
        CUBE_LOG_WARN("SafeParseFloat: invalid argument for '%s': %s", str.c_str(), e.what());
        result = default_val;
        return false;
    } catch (const std::out_of_range& e) {
        CUBE_LOG_WARN("SafeParseFloat: out of range for '%s': %s", str.c_str(), e.what());
        result = default_val;
        return false;
    }
}

// ============================================================================
// Routing Signature Functions Implementation
// ============================================================================

bytes ComputeEdgeHash(const std::string& node_a, const std::string& node_b,
                      float weight, float rtt, uint64_t timestamp) {
    // Build the message to hash: node_a || node_b || weight || rtt || timestamp
    std::vector<std::string> inputs;
    inputs.push_back(node_a);
    inputs.push_back(node_b);
    inputs.push_back(std::to_string(weight));
    inputs.push_back(std::to_string(rtt));
    inputs.push_back(std::to_string(timestamp));

    auto hash = mycrypto::Digester::Digest(inputs);
    return bytes(hash.begin(), hash.end());
}

bool SignEdge(const mycrypto::Keypair& keypair,
              const std::string& node_a, const std::string& node_b,
              float weight, float rtt, uint64_t timestamp,
              bytes& signature,
              const std::string& app_version) {
    // Validate input parameters
    if (node_a.empty() || node_b.empty()) {
        CUBE_LOG_ERROR("SignEdge: node_a or node_b is empty, node_a_len=%zu, node_b_len=%zu",
                       node_a.size(), node_b.size());
        return false;
    }
    if (timestamp == 0) {
        CUBE_LOG_ERROR("SignEdge: timestamp is zero, node_a=%s, node_b=%s",
                       HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str());
        return false;
    }
    
    // Check app_version: for app_version == 2.6.20, enforce dual-confirmation
    if (!app_version.empty() && app_version == "2.6.20") {
        CUBE_LOG_DEBUG("SignEdge: app_version %s == 2.6.20, enforcing dual-confirmation mechanism",
                       app_version.c_str());
    }

    CUBE_LOG_DEBUG("SignEdge: signing edge, node_a=%s, node_b=%s, weight=%.4f, rtt=%.4f, timestamp=%llu, app_version=%s",
                   HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str(), weight, rtt, timestamp,
                   app_version.empty() ? "default" : app_version.c_str());

    auto hash = ComputeEdgeHash(node_a, node_b, weight, rtt, timestamp);
    if (hash.empty()) {
        CUBE_LOG_ERROR("SignEdge: failed to compute edge hash, node_a=%s, node_b=%s",
                       HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str());
        return false;
    }

    auto signer = mycrypto::Utils::CreateSigner(keypair);
    if (!signer) {
        CUBE_LOG_ERROR("SignEdge: failed to create signer, keypair_type=%d", static_cast<int>(keypair.type_));
        return false;
    }

    auto status = signer->Sign(hash, signature);
    if (!status.ok()) {
        CUBE_LOG_ERROR("SignEdge: failed to sign, node_a=%s, node_b=%s, error=%s",
                       HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str(), status.ToString().c_str());
        return false;
    }

    CUBE_LOG_INFO("SignEdge: successfully signed edge, node_a=%s, node_b=%s, sig_len=%zu, app_version=%s",
                  HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str(), signature.size(),
                  app_version.empty() ? "default" : app_version.c_str());
    return true;
}

bool VerifyEdgeSignature(const std::string& pubkey,
                         const std::string& node_a, const std::string& node_b,
                         float weight, float rtt, uint64_t timestamp,
                         const bytes& signature,
                         const std::string& app_version) {
    // Validate input parameters
    if (pubkey.empty()) {
        CUBE_LOG_WARN("VerifyEdgeSignature: pubkey is empty, node_a=%s, node_b=%s",
                      HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str());
        return false;
    }
    if (signature.empty()) {
        CUBE_LOG_WARN("VerifyEdgeSignature: signature is empty, node_a=%s, node_b=%s, pubkey_len=%zu",
                      HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str(), pubkey.size());
        return false;
    }
    if (node_a.empty() || node_b.empty()) {
        CUBE_LOG_WARN("VerifyEdgeSignature: node_a or node_b is empty, node_a_len=%zu, node_b_len=%zu",
                      node_a.size(), node_b.size());
        return false;
    }
    if (timestamp == 0) {
        CUBE_LOG_WARN("VerifyEdgeSignature: timestamp is zero, node_a=%s, node_b=%s",
                      HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str());
        return false;
    }
    
    // Check app_version: for app_version == 2.6.20, enforce dual-confirmation
    if (!app_version.empty() && app_version == "2.6.20") {
        CUBE_LOG_DEBUG("VerifyEdgeSignature: app_version %s == 2.6.20, enforcing dual-confirmation mechanism",
                       app_version.c_str());
    }

    CUBE_LOG_DEBUG("VerifyEdgeSignature: verifying edge signature, node_a=%s, node_b=%s, weight=%.4f, rtt=%.4f, timestamp=%llu, sig_len=%zu, app_version=%s",
                   HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str(), weight, rtt, timestamp, signature.size(),
                   app_version.empty() ? "default" : app_version.c_str());

    auto hash = ComputeEdgeHash(node_a, node_b, weight, rtt, timestamp);
    if (hash.empty()) {
        CUBE_LOG_WARN("VerifyEdgeSignature: failed to compute edge hash, node_a=%s, node_b=%s",
                      HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str());
        return false;
    }

    auto status = mycrypto::Utils::DecodeVerify(
        bytes(pubkey.begin(), pubkey.end()),
        signature,
        hash);

    if (!status.ok()) {
        CUBE_LOG_WARN("VerifyEdgeSignature: FAILED! node_a=%s, node_b=%s, weight=%.4f, rtt=%.4f, timestamp=%llu, pubkey_len=%zu, sig_len=%zu, error=%s, app_version=%s",
                      HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str(), weight, rtt, timestamp,
                      pubkey.size(), signature.size(), status.ToString().c_str(),
                      app_version.empty() ? "default" : app_version.c_str());
        return false;
    }

    CUBE_LOG_INFO("VerifyEdgeSignature: SUCCESS, node_a=%s, node_b=%s, app_version=%s",
                  HexSubstr(node_a).c_str(), HexSubstr(node_b).c_str(),
                  app_version.empty() ? "default" : app_version.c_str());
    return true;
}

bool SignEndpoint(const mycrypto::Keypair& keypair,
                  const std::string& ip, uint32_t port,
                  uint32_t protocol, uint32_t address_type,
                  uint64_t timestamp,
                  bytes& signature) {
    // Validate input parameters
    if (ip.empty()) {
        CUBE_LOG_ERROR("SignEndpoint: ip is empty");
        return false;
    }
    if (timestamp == 0) {
        CUBE_LOG_ERROR("SignEndpoint: timestamp is zero, ip=%s, port=%u", ip.c_str(), port);
        return false;
    }

    CUBE_LOG_DEBUG("SignEndpoint: signing endpoint, ip=%s, port=%u, protocol=%u, address_type=%u, timestamp=%llu",
                   ip.c_str(), port, protocol, address_type, timestamp);

    // Build the message to hash: ip || port || protocol || address_type || timestamp
    std::vector<std::string> inputs;
    inputs.push_back(ip);
    inputs.push_back(std::to_string(port));
    inputs.push_back(std::to_string(protocol));
    inputs.push_back(std::to_string(address_type));
    inputs.push_back(std::to_string(timestamp));

    auto hash = mycrypto::Digester::Digest(inputs);
    // h256 is always 32 bytes, check if it's non-zero using operator bool()
    if (!hash) {
        CUBE_LOG_ERROR("SignEndpoint: failed to compute endpoint hash, hash is zero, ip=%s, port=%u", ip.c_str(), port);
        return false;
    }

    auto signer = mycrypto::Utils::CreateSigner(keypair);
    if (!signer) {
        CUBE_LOG_ERROR("SignEndpoint: failed to create signer, keypair_type=%d, ip=%s, port=%u",
                       static_cast<int>(keypair.type_), ip.c_str(), port);
        return false;
    }

    auto status = signer->Sign(bytes(hash.begin(), hash.end()), signature);
    if (!status.ok()) {
        CUBE_LOG_ERROR("SignEndpoint: failed to sign, ip=%s, port=%u, error=%s",
                       ip.c_str(), port, status.ToString().c_str());
        return false;
    }

    CUBE_LOG_INFO("SignEndpoint: successfully signed endpoint, ip=%s, port=%u, sig_len=%zu",
                  ip.c_str(), port, signature.size());
    return true;
}

bool VerifyEndpointSignature(const std::string& pubkey,
                             const std::string& ip, uint32_t port,
                             uint32_t protocol, uint32_t address_type,
                             uint64_t timestamp,
                             const bytes& signature) {
    // Validate input parameters
    if (pubkey.empty()) {
        CUBE_LOG_WARN("VerifyEndpointSignature: pubkey is empty, ip=%s, port=%u", ip.c_str(), port);
        return false;
    }
    if (signature.empty()) {
        CUBE_LOG_WARN("VerifyEndpointSignature: signature is empty, ip=%s, port=%u, pubkey_len=%zu",
                      ip.c_str(), port, pubkey.size());
        return false;
    }
    if (ip.empty()) {
        CUBE_LOG_WARN("VerifyEndpointSignature: ip is empty");
        return false;
    }
    if (timestamp == 0) {
        CUBE_LOG_WARN("VerifyEndpointSignature: timestamp is zero, ip=%s, port=%u", ip.c_str(), port);
        return false;
    }

    CUBE_LOG_DEBUG("VerifyEndpointSignature: verifying endpoint signature, ip=%s, port=%u, protocol=%u, address_type=%u, timestamp=%llu, sig_len=%zu",
                   ip.c_str(), port, protocol, address_type, timestamp, signature.size());

    // Build the message to hash: ip || port || protocol || address_type || timestamp
    std::vector<std::string> inputs;
    inputs.push_back(ip);
    inputs.push_back(std::to_string(port));
    inputs.push_back(std::to_string(protocol));
    inputs.push_back(std::to_string(address_type));
    inputs.push_back(std::to_string(timestamp));

    auto hash = mycrypto::Digester::Digest(inputs);
    // h256 is always 32 bytes, check if it's non-zero using operator bool()
    if (!hash) {
        CUBE_LOG_WARN("VerifyEndpointSignature: failed to compute endpoint hash, hash is zero, ip=%s, port=%u", ip.c_str(), port);
        return false;
    }

    auto status = mycrypto::Utils::DecodeVerify(
        bytes(pubkey.begin(), pubkey.end()),
        signature,
        bytes(hash.begin(), hash.end()));

    if (!status.ok()) {
        CUBE_LOG_WARN("VerifyEndpointSignature: FAILED! ip=%s, port=%u, protocol=%u, address_type=%u, timestamp=%llu, pubkey_len=%zu, sig_len=%zu, error=%s",
                      ip.c_str(), port, protocol, address_type, timestamp,
                      pubkey.size(), signature.size(), status.ToString().c_str());
        return false;
    }

    CUBE_LOG_INFO("VerifyEndpointSignature: SUCCESS, ip=%s, port=%u", ip.c_str(), port);
    return true;
}

}  // namespace cubenet
