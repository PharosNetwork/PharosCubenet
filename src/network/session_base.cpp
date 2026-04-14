// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/session_base.h"

#include <chrono>
#include <sstream>
#include <string>
#include <atomic>


#include "src/crypto/mycrypto.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

const char session_id_prefix[] = "session_";

SessionId::SessionId() {
    static std::atomic<uint64_t> g_session_seq{RandomUint64()};
    std::stringstream ss;
    ss << session_id_prefix << g_session_seq.fetch_add(1, std::memory_order_relaxed);
    value_ = mycrypto::Digester::Digest(ss.str());
}

SessionId::SessionId(const SessionId& session_id) : value_(session_id.value_) {
}

SessionId::SessionId(const SessionId&& session_id) : value_(session_id.value_) {
}

SessionId& SessionId::operator=(const SessionId& session_id) {
    if (this != &session_id) {
        value_ = session_id.value_;
    }

    return *this;
}

bool SessionId::operator==(const SessionId& session_id) const {
    if (this == &session_id) {
        return true;
    }
    return value_ == session_id.value_;
}

bool SessionId::operator<(const SessionId& session_id) const {
    return value_ < session_id.value_;
}

}  // namespace cubenet
