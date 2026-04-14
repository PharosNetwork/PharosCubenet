// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_CUBE_HTTP_REQUEST_H_
#define CUBENET_CUBE_HTTP_REQUEST_H_

#include <map>
#include <memory>
#include <string>
#include <optional>

namespace cubenet {

namespace lightnet {

class CubeHttpRequest {
  public:
    ~CubeHttpRequest() = default;

    // disable copy and move constructor
    CubeHttpRequest(const CubeHttpRequest&) = delete;
    CubeHttpRequest& operator=(const CubeHttpRequest&) = delete;
    CubeHttpRequest(CubeHttpRequest&&) = delete;
    CubeHttpRequest& operator=(CubeHttpRequest&&) = delete;

    std::string Method() const;
    std::string Target() const;
    // not include query string
    std::string Path() const;
    // major, minor
    std::pair<unsigned, unsigned> Version() const;

    // =======================================
    //  Headers
    // =======================================

    // get single header, if not exist, return ""
    std::string GetHeader(std::string_view name) const;
    bool HasHeader(std::string_view name) const;
    // get all headers
    const std::multimap<std::string, std::string>& Headers() const;
    std::string ContentType() const;
    std::string ContentLength() const;
    std::string Authorization() const;
    std::string UserAgent() const;
    std::string Accept() const;
    std::string Host() const;

    // =======================================
    //  Body
    // =======================================

    std::string Body() const;
    bool HasBody() const;
    size_t BodySize() const;

    // =======================================
    //  Query (?key=value...)
    // =======================================

    std::string GetQuery(std::string_view key) const;
    const std::multimap<std::string, std::string>& QueryParams() const;

    // =======================================
    //  Connection info
    // =======================================

    std::string RemoteAddress() const;
    uint16_t RemotePort() const;
    bool KeepAlive() const;

    // clear all status, ready for next request, usually for keep-alive
    void Clear();

    // Update based on the new parsing result (used when keep-alive is enabled for reuse)
    // Return whether it was successful (the object state remains unchanged in case of failure)
    bool AssignNewParsedRequest(void* parsed_beast_request);

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;

    explicit CubeHttpRequest(std::unique_ptr<Impl> impl);

    friend std::shared_ptr<CubeHttpRequest> MakeRequestFromBeast(void* parsed_request,
                                                                 const std::string& remote_address,
                                                                 uint16_t remote_port);
};

using CubeHttpRequestPtr = std::shared_ptr<CubeHttpRequest>;

std::shared_ptr<CubeHttpRequest> MakeRequestFromBeast(void* parsed_request,
                                                      const std::string& remote_address,
                                                      uint16_t remote_port);

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBENET_CUBE_HTTP_REQUEST_H_
