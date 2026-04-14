// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/lightnet/cube_http_response.h"

#include <utility>

#include <boost/beast/http.hpp>
#include <boost/beast/version.hpp>

#include "include/cubenet/lightnet/cube_http_internal.h"

namespace cubenet {

namespace lightnet {

class CubeHttpResponse::Impl {
  public:
    BeastResponse res_;

    Impl() {
        res_.version(11);
        res_.result(http::status::ok);
        res_.set(http::field::server, "CubeNetServer/1.0");
        res_.set(http::field::content_type, "text/plain; charset=utf-8");
    }

    ~Impl() = default;

    void Clear() {
        // set init status
        res_ = BeastResponse{};
        res_.version(11);
        res_.result(http::status::ok);
        res_.set(http::field::server, "CubeNetServer/1.0");
        res_.set(http::field::content_type, "text/plain; charset=utf-8");
        // Beast recommends calling
        res_.prepare_payload();
    }
};

InternalHttpResponse ReleaseBeastResponse(CubeHttpResponse&& resp) {
    if (!resp.impl_) {
        return {BeastResponse{http::status::internal_server_error, 11}};
    }

    // move
    InternalHttpResponse result;
    result.res_ = std::move(resp.impl_->res_);
    resp.impl_.reset();
    return result;
}

CubeHttpResponse::CubeHttpResponse() : impl_(std::make_unique<Impl>()) {}

CubeHttpResponse::~CubeHttpResponse() = default;

void CubeHttpResponse::Clear() {
    if (!impl_) {
        // maybe moved-from status, re-create
        impl_ = std::make_unique<Impl>();
        return;
    }

    impl_->Clear();
}

CubeHttpResponse& CubeHttpResponse::Status(unsigned code) {
    impl_->res_.result(static_cast<http::status>(code));
    return *this;
}

unsigned CubeHttpResponse::Status() const {
    return impl_->res_.result_int();
}

std::string CubeHttpResponse::Reason() const {
    auto sv = impl_->res_.reason();
    return {sv.data(), sv.size()};
}

CubeHttpResponse& CubeHttpResponse::Reason(std::string_view phrase) {
    impl_->res_.reason(beast::string_view{phrase.data(), phrase.size()});
    return *this;
}

CubeHttpResponse& CubeHttpResponse::Version(unsigned major, unsigned minor) {
    impl_->res_.version(major * 10 + minor);
    return *this;
}

std::pair<unsigned, unsigned> CubeHttpResponse::Version() const {
    auto v = impl_->res_.version();
    return {v / 10, v % 10};
}

CubeHttpResponse& CubeHttpResponse::SetHeader(std::string_view name, std::string_view value) {
    impl_->res_.set(beast::string_view{name.data(), name.size()}, beast::string_view{value.data(), value.size()});
    return *this;
}

CubeHttpResponse& CubeHttpResponse::InsertHeader(std::string_view name, std::string_view value) {
    impl_->res_.insert(beast::string_view{name.data(), name.size()}, beast::string_view{value.data(), value.size()});
    return *this;
}

CubeHttpResponse& CubeHttpResponse::RemoveHeader(std::string_view name) {
    impl_->res_.erase(beast::string_view{name.data(), name.size()});
    return *this;
}

bool CubeHttpResponse::HasHeader(std::string_view name) const {
    return impl_->res_.find(beast::string_view{name.data(), name.size()}) != impl_->res_.end();
}

std::string CubeHttpResponse::GetHeader(std::string_view name) const {
    auto it = impl_->res_.find(beast::string_view{name.data(), name.size()});
    if (it == impl_->res_.end()) {
        return "";
    }
    auto beast_value = it->value();
    return std::string{beast_value.data(), beast_value.size()};
}

const std::multimap<std::string, std::string>& CubeHttpResponse::Headers() const {
    // return const multimap, and maybe called from multi-thread
    thread_local std::multimap<std::string, std::string> tl_headers;

    tl_headers.clear();

    for (auto const& field : impl_->res_) {
        std::string name{field.name_string()};
        std::string value{field.value()};

        // std::transform(name.begin(), name.end(), name.begin(), ::tolower);

        tl_headers.emplace(std::move(name), std::move(value));
    }

    return tl_headers;
}

CubeHttpResponse& CubeHttpResponse::SetContentType(std::string_view type) {
    return SetHeader("Content-Type", type);
}

CubeHttpResponse& CubeHttpResponse::SetJsonContentType() {
    return SetContentType("application/json; charset=utf-8");
}

CubeHttpResponse& CubeHttpResponse::SetTextContentType() {
    return SetContentType("text/plain; charset=utf-8");
}

CubeHttpResponse& CubeHttpResponse::SetHtmlContentType() {
    return SetContentType("text/html; charset=utf-8");
}

CubeHttpResponse& CubeHttpResponse::Body(const std::string& body) {
    impl_->res_.body() = body;
    // set Content-Length  auto
    impl_->res_.prepare_payload();
    return *this;
}

CubeHttpResponse& CubeHttpResponse::Body(std::string&& body) noexcept {
    impl_->res_.body() = std::move(body);
    impl_->res_.prepare_payload();
    return *this;
}

std::string CubeHttpResponse::Body() const {
    return impl_->res_.body();
}

size_t CubeHttpResponse::BodySize() const {
    return impl_->res_.body().size();
}

bool CubeHttpResponse::HasBody() const {
    return !impl_->res_.body().empty();
}

void CubeHttpResponse::Prepare() {
    impl_->res_.prepare_payload();
}

bool CubeHttpResponse::HasContentLength() const {
    return impl_->res_.count(http::field::content_length) > 0;
}

bool CubeHttpResponse::HasChunkedEncoding() const {
    return impl_->res_.count(http::field::transfer_encoding) > 0
           && impl_->res_[http::field::transfer_encoding] == "chunked";
}

}  // namespace lightnet

}  // namespace cubenet
