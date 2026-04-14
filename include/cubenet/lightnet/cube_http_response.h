// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_CUBE_HTTP_RESPONSE_H_
#define CUBENET_CUBE_HTTP_RESPONSE_H_

#include <memory>
#include <string>
#include <string_view>
#include <cstdint>
#include <optional>
#include <map>
#include <vector>

namespace cubenet {

namespace lightnet {

// opaque for  application layer
struct InternalHttpResponse;

class CubeHttpResponse {
  public:
    CubeHttpResponse();
    ~CubeHttpResponse();

    // disable copy and move
    CubeHttpResponse(const CubeHttpResponse&) = delete;
    CubeHttpResponse& operator=(const CubeHttpResponse&) = delete;
    CubeHttpResponse(CubeHttpResponse&&) = delete;
    CubeHttpResponse& operator=(CubeHttpResponse&&) = delete;

    // =======================================
    // clear status for keep-alive
    // =======================================
    void Clear();

    // =======================================
    // status info
    // =======================================

    // set status code
    CubeHttpResponse& Status(unsigned code);

    // get status code
    unsigned Status() const;

    // get reason phrase
    std::string Reason() const;

    // set reason, usually auto-generated, but still can be set mannual
    CubeHttpResponse& Reason(std::string_view phrase);

    // set http version, default  1.1
    CubeHttpResponse& Version(unsigned major, unsigned minor);

    std::pair<unsigned, unsigned> Version() const;

    // =======================================
    // Headers
    // =======================================

    CubeHttpResponse& SetHeader(std::string_view name, std::string_view value);
    CubeHttpResponse& InsertHeader(std::string_view name, std::string_view value);
    CubeHttpResponse& RemoveHeader(std::string_view name);
    bool HasHeader(std::string_view name) const;
    // get header, if exist more than one, return the first
    std::string GetHeader(std::string_view name) const;
    // get all headers
    const std::multimap<std::string, std::string>& Headers() const;

    CubeHttpResponse& SetContentType(std::string_view type);
    CubeHttpResponse& SetJsonContentType();
    CubeHttpResponse& SetTextContentType();
    CubeHttpResponse& SetHtmlContentType();

    // =======================================
    // Body
    // =======================================

    // set whole body(generate Content-Length auto)
    CubeHttpResponse& Body(const std::string& body);
    CubeHttpResponse& Body(std::string&& body) noexcept;

    std::string Body() const;
    size_t BodySize() const;
    bool HasBody() const;

    // set Content-Length(usually do not call, will handle auto)
    void Prepare();

    bool HasContentLength() const;
    bool HasChunkedEncoding() const;

    // return opaque obj, application layer do not need know
    InternalHttpResponse ReleaseInternal() &&;

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;

    explicit CubeHttpResponse(std::unique_ptr<Impl> impl);

    friend InternalHttpResponse ReleaseBeastResponse(CubeHttpResponse&&);
};

InternalHttpResponse ReleaseBeastResponse(CubeHttpResponse&&);

using CubeHttpResponsePtr = std::shared_ptr<CubeHttpResponse>;

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBENET_CUBE_HTTP_RESPONSE_H_
