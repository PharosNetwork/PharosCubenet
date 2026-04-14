// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_NAMESPACE_ALIASES_H_
#define CUBE_NET_LIGHTNET_NAMESPACE_ALIASES_H_

#include <boost/asio.hpp>
#include <boost/beast.hpp>

namespace cubenet {

namespace lightnet {

// Boost.Beast HTTP namespace alias
namespace Http = boost::beast::http;

// Boost.Asio type aliases
using IOCtx = boost::asio::io_context;
using Tcp = boost::asio::ip::tcp;
using Socket = Tcp::socket;
using Acceptor = Tcp::acceptor;
using EndPoint = boost::asio::ip::basic_endpoint<Tcp>;
using ProtocolType = EndPoint::protocol_type;
using Timer = boost::asio::steady_timer;
using ErrorCode = boost::system::error_code;

// Boost.Beast type aliases
using FlatBuffer = boost::beast::basic_flat_buffer<std::allocator<char>>;
using HttpRequest = Http::request<Http::string_body>;
using HttpResponse = Http::response<Http::string_body>;
using HttpRequestParser = Http::request_parser<Http::string_body>;
using WsStream = boost::beast::websocket::stream<Socket, true>;

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_NAMESPACE_ALIASES_H_
