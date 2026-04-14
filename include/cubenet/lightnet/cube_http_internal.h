// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_CUBE_HTTP_INTERNAL_H_
#define CUBE_NET_LIGHTNET_CUBE_HTTP_INTERNAL_H_

#include <boost/beast/http.hpp>

#include "include/cubenet/lightnet/cube_http_request.h"
#include "include/cubenet/lightnet/cube_http_response.h"

namespace cubenet {

namespace lightnet {

namespace beast = boost::beast;
namespace http = beast::http;

using BeastRequest = http::request<http::string_body>;
using BeastResponse = http::response<http::string_body>;

// Opaque structure definition (visible only here and in the .cpp file)
struct InternalHttpResponse {
    BeastResponse res_;
};

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_CUBE_HTTP_INTERNAL_H_
