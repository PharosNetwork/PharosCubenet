// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/asio/connect.hpp>
#include <boost/beast/http.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio.hpp>
#include <string>
#include <iostream>
#include <exception>

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace net = boost::asio;
using tcp = boost::asio::ip::tcp;

/**
 * Simple WebSocket test client (synchronous)
 * - Constructor automatically connects + performs handshake
 * - Supports multiple send / receive (convenient for repeated server testing)
 * - Gracefully closes on destruction
 * - Very simple to use
 */
class WsClient {
  public:
    /**
     * @param host Server address (IP or domain name)
     * @param port Port (as string)
     * @param path WebSocket path, defaults to "/"
     */
    explicit WsClient(const std::string& host, uint16_t port, const std::string& path = "/")
            : ioc_(), ws_(ioc_), host_(host), port_(port), path_(path) {
        connect_and_handshake();
    }

    // Send a message
    void send(const std::string& text) {
        ws_.write(net::buffer(text));
    }

    // Receive a message and return it as string
    std::string receive() {
        beast::flat_buffer buffer;
        ws_.read(buffer);
        return beast::buffers_to_string(buffer.data());
    }

    // Manually close (optional, destructor will call it automatically)
    void close() {
        if (ws_.is_open()) {
            ws_.close(websocket::close_code::normal);
        }
    }

    ~WsClient() {
        try {
            close();
        } catch (...) {}  // Prevent exceptions from escaping destructor
    }

  private:
    void connect_and_handshake() {
        tcp::resolver resolver{ioc_};
        auto const results = resolver.resolve(host_, std::to_string(port_));

        // Establish TCP connection
        auto ep = net::connect(ws_.next_layer(), results);

        // WebSocket handshake requires host with port
        host_ += ":" + std::to_string(ep.port());

        // Optional: Set User-Agent (helpful for server-side logging)
        //        /*
        //        ws_.set_option(websocket::stream_base::decorator([](websocket::request_type& req) {
        //            req.set(http::field::user_agent, std::string(BOOST_BEAST_VERSION_STRING) + "
        //            websocket-test-client");
        //        }));
        //        */

        // Perform handshake (path can be customized)
        ws_.handshake(host_, path_);
    }

    net::io_context ioc_;
    websocket::stream<tcp::socket> ws_;

    std::string host_;  // Automatically appends :port after connect
    uint16_t port_;
    std::string path_;
};

class TestWsClient {
  public:
    TestWsClient(const std::string& ip, uint16_t port) {
        endpoint_ = ip + ":" + std::to_string(port);
        ws_client_ = std::make_shared<WsClient>(ip, port);
    }

    bool Hello() {
        std::cout << "Example hello request to ws://" << endpoint_ << "/" << std::endl;

        ws_client_->send("hello");
        auto res = ws_client_->receive();
        if (res.size() > 0) {
            return true;
        }
        return false;
    }

    std::string Echo(const std::string& echo_str) {
        std::cout << "Example echo request to ws://" << endpoint_ << "/" << std::endl;

        ws_client_->send(echo_str);
        auto res = ws_client_->receive();
        return res;
    }

  private:
    std::string endpoint_;
    std::shared_ptr<WsClient> ws_client_;
};

/**
 * Async WebSocket test client
 * - Asynchronous non-blocking I/O using Boost.Beast
 * - Callback-based API for send/receive operations
 * - Manage event loop with run/run_one for processing events
 */
class WsClientAsync {
  public:
    using error_handler = std::function<void(const boost::system::error_code&)>;
    using send_handler = std::function<void(const boost::system::error_code&, std::size_t)>;
    using receive_handler = std::function<void(const boost::system::error_code&, std::size_t)>;
    using strand_type = boost::asio::strand<boost::asio::executor>;

    /**
     * @param io_context Required io_context for async operation
     * @param host Server address
     * @param port Port
     * @param path WebSocket path, default "/"
     */
    WsClientAsync(net::io_context& ioc, const std::string& host, uint16_t port, const std::string& path = "/")
            : ioc_(ioc),
              ws_(ioc),
              strand_(strand_type{ioc.get_executor()}),
              resolver_(ioc),
              host_(host),
              port_(port),
              path_(path),
              close_sent_(false) {}

    /**
     * Start asynchronous connect and handshake
     * Callbacks:
     *  - on_done: called after successful handshake (or error)
     *  - on_error: called immediately on error
     */
    void async_connect_and_handshake(std::function<void(bool success, const boost::system::error_code& ec)> on_done,
                                     error_handler on_error = nullptr) {
        tcp::resolver& resolver = resolver_;

        resolver.async_resolve(
            host_,
            std::to_string(port_),
            [this, on_done, on_error](const boost::system::error_code& ec, tcp::resolver::results_type results) {
                if (ec) {
                    if (on_error) {
                        on_error(ec);
                    }
                    if (on_done) {
                        on_done(false, ec);
                    }
                    return;
                }
                std::cout << "async_connect1" << std::endl;

                // Save endpoint before async_connect
                tcp::resolver::results_type::endpoint_type endpoint = *results.begin();

                // Connect to the list of results
                net::async_connect(ws_.next_layer(),
                                   results.begin(),
                                   results.end(),
                                   [this, on_done, on_error, endpoint](const boost::system::error_code& ec,
                                                                       tcp::resolver::results_type::iterator) {
                                       if (ec) {
                                           if (on_error) {
                                               on_error(ec);
                                           }
                                           std::cout << "async_connect2" << std::endl;
                                           if (on_done) {
                                               on_done(false, ec);
                                           }
                                           return;
                                       }
                                       std::cout << "async_connect4" << std::endl;

                                       // Update host with actual port
                                       host_ += ":" + std::to_string(endpoint.port());

                                       // WebSocket handshake
                                       ws_.async_handshake(
                                           host_,
                                           path_,
                                           [this, on_done, on_error](const boost::system::error_code& ec) {
                                               if (ec) {
                                                   if (on_error) {
                                                       on_error(ec);
                                                   }
                                                   std::cout << "async_connect5" << std::endl;
                                                   if (on_done) {
                                                       on_done(false, ec);
                                                   }
                                                   return;
                                               }
                                               std::cout << "async_connect6" << std::endl;
                                               if (on_done) {
                                                   on_done(true, {});
                                               }
                                           });
                                   });
            });
    }

    /**
     * Asynchronously send a message
     * Callback: on_sent(error_code, bytes_sent)
     */
    void async_send_text(const std::string& message, send_handler on_sent = nullptr) {
        net::post(strand_, [this, message, on_sent]() {
            ws_.async_write(net::buffer(message),
                            [this, on_sent](const boost::system::error_code& ec, std::size_t bytes_transferred) {
                                if (on_sent) {
                                    on_sent(ec, bytes_transferred);
                                }
                            });
        });
    }

    // Async receive data
    void async_receive(receive_handler on_receive = nullptr) {
        net::post(strand_, [this, on_receive]() {
            buffer_.consume(buffer_.size());  // Clear buffer first
            ws_.async_read(buffer_,
                           [this, on_receive](const boost::system::error_code& ec, std::size_t bytes_transferred) {
                               if (on_receive) {
                                   on_receive(ec, bytes_transferred);
                               }
                           });
        });
    }

    /**
     * Complete callback data
     */
    std::string get_received_message() {
        return beast::buffers_to_string(buffer_.data());
    }

    beast::flat_buffer& get_buffer() {
        return buffer_;
    }

    /**
     * Helper: Async send+receive with single callback
     */
    void async_send_and_receive(
        const std::string& message,
        std::function<void(bool success, const std::string& response, const boost::system::error_code& ec)> on_done) {
        ws_.async_write(net::buffer(message), [this, on_done](const boost::system::error_code& send_ec, std::size_t) {
            if (send_ec) {
                on_done(false, "", send_ec);
                return;
            }
            async_receive([on_done, this](const boost::system::error_code& recv_ec, std::size_t) {
                if (recv_ec) {
                    on_done(false, "", recv_ec);
                    return;
                }
                std::string response = beast::buffers_to_string(buffer_.data());
                on_done(true, response, {});
            });
        });
    }

    /**
     * Asynchronously close the connection
     * Callback: on_close(error_code)
     */
    void async_close(error_handler on_close = nullptr) {
        if (close_sent_) {
            if (on_close) {
                on_close(boost::system::errc::make_error_code(boost::system::errc::invalid_argument));
            }
            return;
        }
        close_sent_ = true;

        net::post(strand_, [this, on_close]() {
            ws_.async_close(websocket::close_code::normal, [this, on_close](const boost::system::error_code& ec) {
                if (ec && ec != websocket::error::closed) {
                    if (on_close) {
                        on_close(ec);
                    }
                    return;
                }
                // Gracefully shut down for cleanup
                beast::error_code shutdown_ec;
                ws_.next_layer().shutdown(net::ip::tcp::socket::shutdown_both, shutdown_ec);
                if (on_close) {
                    on_close(ec);
                }
            });
        });
    }

    bool is_open() const {
        return ws_.is_open();
    }

    ~WsClientAsync() {
        /*
        - Open stream not closed: WsClientAsync destructor calls async_close but doesn't wait for completion
        - Risk: Resources may not be properly cleaned up
        - Fix: Add timeout or use synchronous close in destructor
        */
        try {
            if (ws_.is_open()) {
                boost::system::error_code ec;
                async_close([ec](const boost::system::error_code& e) {});
                ioc_.poll(ec);
                ioc_.stop();
            }
        } catch (...) {}
    }

  private:
    net::io_context& ioc_;
    websocket::stream<tcp::socket> ws_;
    strand_type strand_;
    beast::flat_buffer buffer_;
    tcp::resolver resolver_;

    std::string host_;
    uint16_t port_;
    std::string path_;
    bool close_sent_;
};

/**
 * Simplified async test client with built-in callback chaining
 */
class TestWsClientAsync {
  public:
    TestWsClientAsync(net::io_context& ioc, const std::string& ip, uint16_t port)
            : ioc_(ioc), endpoint_(ip + ":" + std::to_string(port)) {
        ws_client_ = std::make_shared<WsClientAsync>(ioc, ip, port);
    }

    // Callback type definitions
    using done_handler =
        std::function<void(bool success, const std::string& response, const boost::system::error_code& ec)>;
    using error_handler2 = std::function<void(const boost::system::error_code& ec)>;

    /**
     * Connect and perform hello
     * on_done(success, response, ec):
     *  - success=true: operation succeeded, response contains result
     *  - success=false: operation failed, ec contains error code, response contains error message
     * on_error: optional callback for low-level async errors
     */
    void hello(done_handler on_done, error_handler2 on_error = nullptr) {
        std::cout << "Example hello request to ws://" << endpoint_ << "/" << std::endl;
        ws_client_->async_connect_and_handshake(
            [this, on_done, on_error](bool success, const boost::system::error_code& ec) {
                if (!success) {
                    on_done(false, "connect_failed", ec);
                    if (on_error) {
                        on_error(ec);
                    }
                    return;
                }
                send_and_receive("hello", on_done, on_error);
            },
            on_error);
    }

    /**
     * Execute echo request-response
     */
    void echo(const std::string& message, done_handler on_done, error_handler2 on_error = nullptr) {
        std::cout << "Example echo request to ws://" << endpoint_ << "/" << std::endl;
        ws_client_->async_connect_and_handshake(
            [this, message, on_done, on_error](bool success, const boost::system::error_code& ec) {
                if (!success) {
                    on_done(false, "connect_failed", ec);
                    if (on_error) {
                        on_error(ec);
                    }
                    return;
                }
                send_and_receive(message, on_done, on_error);
            },
            on_error);
    }

    /**
     * Connect and perform hello (simplified callback - no ec)
     * Deprecated: use overload with done_handler instead
     */
    void hello(std::function<void(bool success, const std::string& response)> on_done) {
        hello([on_done](bool success, const std::string& response, const boost::system::error_code& ec) {
            on_done(success, response);
        });
    }

    /**
     * Execute echo request-response (simplified callback - no ec)
     * Deprecated: use overload with done_handler instead
     */
    void echo(const std::string& message, std::function<void(bool success, const std::string& response)> on_done) {
        echo(message, [on_done](bool success, const std::string& response, const boost::system::error_code& ec) {
            on_done(success, response);
        });
    }

  private:
    void send_and_receive(const std::string& message, done_handler on_done, error_handler2 on_error = nullptr) {
        ws_client_->async_send_text(
            message,
            [this, message, on_done, on_error](const boost::system::error_code& send_ec, std::size_t bytes_sent) {
                if (send_ec) {
                    if (on_error) {
                        on_error(send_ec);
                    }
                    on_done(false, "send_error: " + send_ec.message(), send_ec);
                    return;
                }
                ws_client_->async_receive(
                    [this, on_done, on_error](const boost::system::error_code& receive_ec, std::size_t bytes_recv) {
                        if (receive_ec) {
                            if (on_error) {
                                on_error(receive_ec);
                            }
                            on_done(false, "receive_error: " + receive_ec.message(), receive_ec);
                            return;
                        }
                        std::string response = beast::buffers_to_string(ws_client_->get_buffer().data());
                        on_done(true, response, {});
                    });
            });
    }

    net::io_context& ioc_;
    std::string endpoint_;
    std::shared_ptr<WsClientAsync> ws_client_;
};