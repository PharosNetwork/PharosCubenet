// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/cube_http_request.h"

#include <utility>
#include <map>
#include <optional>

#include <boost/beast/http.hpp>
#include <boost/beast/version.hpp>

#include "include/cubenet/lightnet/cube_http_internal.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {

namespace lightnet {

class CubeHttpRequest::Impl {
  public:
    Impl() = default;

    explicit Impl(BeastRequest r) : req_(std::move(r)) {
        ParseQuery();
    }

    ~Impl() = default;

    void ParseQuery() {
        query_params_.clear();
        auto target = std::string_view{req_.target().data(), req_.target().size()};
        size_t pos = target.find('?');
        if (pos == std::string_view::npos) {
            return;
        }

        std::string_view query_str = target.substr(pos + 1);
        size_t start = 0;
        while (start < query_str.size()) {
            size_t end = query_str.find('&', start);
            if (end == std::string_view::npos) {
                end = query_str.size();
            }

            std::string_view pair = query_str.substr(start, end - start);
            size_t eq = pair.find('=');
            if (eq != std::string_view::npos) {
                std::string key{pair.substr(0, eq)};
                std::string val{pair.substr(eq + 1)};
                // simple percent decode, Perhaps it is necessary to strengthen
                DecodePercent(key);
                DecodePercent(val);
                query_params_.emplace(std::move(key), std::move(val));
            }
            start = end + 1;
        }
    }

    static void DecodePercent(std::string& s) {
        size_t pos = 0;
        while ((pos = s.find('%', pos)) != std::string::npos) {
            if (pos + 2 < s.size()) {
                char hex[3] = {s[pos + 1], s[pos + 2], '\0'};
                char c = static_cast<char>(std::stoi(hex, nullptr, 16));
                s.replace(pos, 3, 1, c);
                ++pos;
            } else {
                ++pos;
            }
        }
    }

    void UpdateCachedHeaders() const {
        if (headers_cached_) {
            return;
        }
        cached_headers_.clear();
        for (auto const& field : req_) {
            std::string name{field.name_string()};
            std::string value{field.value()};
            std::transform(name.begin(), name.end(), name.begin(), ::tolower);
            cached_headers_.emplace(std::move(name), std::move(value));
        }
        headers_cached_ = true;
    }

    void Clear() {
        req_ = BeastRequest{};
        query_params_.clear();
        cached_headers_.clear();
        headers_cached_ = false;
        // remote_adfdr_ and remote_port_ belong to connection level, do not clear
    }

  public:
    BeastRequest req_;
    // query params after parse
    std::multimap<std::string, std::string> query_params_;
    std::string remote_addr_;
    uint16_t remote_port_ = 0;
    // cache headers(instead generated every time)
    mutable std::multimap<std::string, std::string> cached_headers_;
    mutable bool headers_cached_ = false;
};

std::shared_ptr<CubeHttpRequest> MakeRequestFromBeast(void* parsed_request,
                                                      const std::string& remote_address,
                                                      uint16_t remote_port) {
    auto* beast_req = static_cast<BeastRequest*>(parsed_request);
    if (!beast_req) {
        return nullptr;
    }

    auto impl = std::make_unique<CubeHttpRequest::Impl>(std::move(*beast_req));
    impl->remote_addr_ = remote_address;
    impl->remote_port_ = remote_port;

    return std::shared_ptr<CubeHttpRequest>(new CubeHttpRequest(std::move(impl)));
}

CubeHttpRequest::CubeHttpRequest(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

bool CubeHttpRequest::AssignNewParsedRequest(void* parsed) {
    auto* beast_req = static_cast<BeastRequest*>(parsed);
    if (!beast_req) {
        return false;
    }

    Clear();
    impl_->req_ = std::move(*beast_req);
    impl_->query_params_.clear();
    // re-parse query
    impl_->ParseQuery();

    return true;
}

std::string CubeHttpRequest::Method() const {
    return {impl_->req_.method_string().begin(), impl_->req_.method_string().end()};
}

std::string CubeHttpRequest::Target() const {
    return {impl_->req_.target().begin(), impl_->req_.target().end()};
}

std::string CubeHttpRequest::Path() const {
    auto tgt = Target();
    auto pos = tgt.find('?');
    return pos == std::string::npos ? tgt : tgt.substr(0, pos);
}

std::pair<unsigned, unsigned> CubeHttpRequest::Version() const {
    auto v = impl_->req_.version();
    return {v / 10, v % 10};
}

std::string CubeHttpRequest::GetHeader(std::string_view name) const {
    std::string lower_name{name};
    std::transform(lower_name.begin(), lower_name.end(), lower_name.begin(), ::tolower);
    impl_->UpdateCachedHeaders();
    auto range = impl_->cached_headers_.equal_range(std::string{lower_name});
    if (range.first == range.second) {
        return "";
    }
    return range.first->second;
}

bool CubeHttpRequest::HasHeader(std::string_view name) const {
    impl_->UpdateCachedHeaders();
    std::string lower_name{name};
    std::transform(lower_name.begin(), lower_name.end(), lower_name.begin(), ::tolower);

    auto range = impl_->cached_headers_.equal_range(lower_name);
    return range.first != range.second;
}

const std::multimap<std::string, std::string>& CubeHttpRequest::Headers() const {
    impl_->UpdateCachedHeaders();
    return impl_->cached_headers_;
}

std::string CubeHttpRequest::ContentType() const {
    return GetHeader("Content-Type");
}

std::string CubeHttpRequest::ContentLength() const {
    return GetHeader("Content-Length");
}

std::string CubeHttpRequest::Authorization() const {
    return GetHeader("Authorization");
}

std::string CubeHttpRequest::UserAgent() const {
    return GetHeader("User-Agent");
}

std::string CubeHttpRequest::Accept() const {
    return GetHeader("Accept");
}

std::string CubeHttpRequest::Host() const {
    return GetHeader("Host");
}

std::string CubeHttpRequest::Body() const {
    return impl_->req_.body();
}

bool CubeHttpRequest::HasBody() const {
    return !impl_->req_.body().empty();
}

size_t CubeHttpRequest::BodySize() const {
    return impl_->req_.body().size();
}

std::string CubeHttpRequest::GetQuery(std::string_view key) const {
    auto range = impl_->query_params_.equal_range(std::string{key});
    if (range.first == range.second) {
        return "";
    }
    return range.first->second;
}

const std::multimap<std::string, std::string>& CubeHttpRequest::QueryParams() const {
    return impl_->query_params_;
}

std::string CubeHttpRequest::RemoteAddress() const {
    return impl_->remote_addr_;
}

uint16_t CubeHttpRequest::RemotePort() const {
    return impl_->remote_port_;
}

bool CubeHttpRequest::KeepAlive() const {
    return impl_->req_.keep_alive();
}

void CubeHttpRequest::Clear() {
    impl_->Clear();
}

}  // namespace lightnet

}  // namespace cubenet
