// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "src/crypto/mycrypto.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "include/cubenet/common/conversion.h"
#include "include/cubenet/common/type_define.h"
#include "include/cubenet/log/logging.h"

#include "./local/ossl_digest.h"

namespace cubenet {

static std::atomic<bool> digest_type_initialized(false);
static mycrypto::DigestType default_digest_type = mycrypto::DigestType::SHA256;

namespace mycrypto {

// the global variable is set when initializing chain plugin.
// no lock is required since we only do this once (except in test cases)
void Digester::SetDefaultDigestType(DigestType dt, bool force) {
    // std::unique_lock<std::shared_mutex> lock(default_digest_type_mutex_);
    if (force || !digest_type_initialized.load()) {
        default_digest_type = dt;
        digest_type_initialized.store(true);
    }
}

// read global and get digest type in string
DigestType Digester::GetDefaultDigestType() {
    assert(digest_type_initialized.load());
    return default_digest_type;
}

bool Digester::IsDigestTypeInit() {
    return digest_type_initialized.load();
}

bool Digester::Digest(bytesConstRef input, bytesRef output) {
    bool result = false;
    // bytes output_bytes;
    if (default_digest_type == DigestType::SHA256) {
        result = Sha256::Digest(bytesConstRef(input.toBytes()), output);
    } else if (default_digest_type == DigestType::SM3) {
        result = Sm3_256::Digest(bytesConstRef(input.toBytes()), output);
    } else if (default_digest_type == DigestType::KECCAK256) {
        result = Keccak256::Digest(bytesConstRef(input.toBytes()), output);
    }

    return result;
}

h256 Digester::Digest(bytesConstRef input) {
    h256 res;
    Digest(input, res.ref());
    return res;
}

h256 Digester::Digest(const bytes &input) {
    return Digest(bytesConstRef(&input));
}

h256 Digester::Digest(const std::string &input) {
    return Digest(bytesConstRef(input));
}

std::string Digester::Digest(const std::string &input, bool is_nibbles) {
    return asString((is_nibbles ? Digest(fromHex(input)) : Digest(bytesConstRef(&input))).asBytes());
}

h256 Digester::Digest(std::vector<std::string> const &inputs) {
    bool result = false;
    bytes output_bytes;

    if (default_digest_type == DigestType::SHA256) {
        result = Sha256::Digest(inputs, output_bytes);
    } else if (default_digest_type == DigestType::SM3) {
        result = Sm3_256::Digest(inputs, output_bytes);
    }

    if (result) {
        return h256(output_bytes);
    } else {
        return h256{};
    }
}

bool Digester::DigestWithType(bytesConstRef input, bytesRef output, DigestType dt) {
    bool result = false;
    // bytes output_bytes;
    if (dt == DigestType::SHA256) {
        result = Sha256::Digest(bytesConstRef(input.toBytes()), output);
    } else if (dt == DigestType::SM3) {
        result = Sm3_256::Digest(bytesConstRef(input.toBytes()), output);
    } else if (dt == DigestType::KECCAK256) {
        result = Keccak256::Digest(bytesConstRef(input.toBytes()), output);
    }

    return result;
}

h256 Digester::DigestWithType(bytesConstRef input, DigestType dt) {
    h256 res;
    DigestWithType(input, res.ref(), dt);
    return res;
}

h256 Digester::DigestWithType(const bytes &input, DigestType dt) {
    return DigestWithType(bytesConstRef(&input), dt);
}

h256 Digester::DigestWithType(const std::string &input, DigestType dt) {
    return DigestWithType(bytesConstRef(input), dt);
}

std::string Digester::DigestWithType(const std::string &input, bool is_nibbles, DigestType dt) {
    return asString((is_nibbles ? DigestWithType(fromHex(input), dt) : DigestWithType(bytesConstRef(&input), dt)).asBytes());
}

h256 Digester::DigestWithType(std::vector<std::string> const &inputs, DigestType dt) {
    bool result = false;
    bytes output_bytes;
    if (dt == DigestType::SHA256) {
        result = Sha256::Digest(inputs, output_bytes);
    } else if (dt == DigestType::SM3) {
        result = Sm3_256::Digest(inputs, output_bytes);
    }

    if (result) {
        return h256(output_bytes);
    } else {
        return h256{};
    }
}

} // namespace mycrypto
}    // namespace cubenet

