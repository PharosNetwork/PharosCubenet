// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
//
// async_tcp_echo_client.cpp
// ~~~~~~~~~~~~~~~~~~~~~~~~~
//
// Copyright (c) 2003-2021 Christopher M. Kohlhoff (chris at kohlhoff dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/asio.hpp>
#include <cstdlib>
#include <iostream>
#include <memory>

using namespace boost;
using boost::asio::ip::tcp;

struct stats {
public:
    stats() {}

    stats& operator=(const stats& st) {
        if (this == &st) {
            return *this;
        }
        total_recv_packet_ = st.total_recv_packet_.load();
        total_recv_bytes_ = st.total_recv_bytes_.load();
        total_send_packet_ = st.total_send_packet_.load();
        total_send_bytes_ = st.total_send_bytes_.load();
        total_error_ = st.total_error_.load();
        return *this;
    }

    void PrintAndUpdate(std::shared_ptr<stats> new_st, uint32_t time_step) {
        PrintAndUpdate(*new_st, time_step);
    }

    void PrintAndUpdate(const stats& new_st, uint32_t time_step) {
        // recv MB/s
        auto step_recv_bytes = new_st.total_recv_bytes_ - total_recv_bytes_;
        auto rate_recv_bytes =
            static_cast<double>(step_recv_bytes) / 1024.0 / 1024.0 / time_step;  // MB/s

        // recv P/s
        auto step_recv_packet = new_st.total_recv_packet_ - total_recv_packet_;
        auto rate_recv_packet = static_cast<double>(step_recv_packet) / time_step;  // P/s

        // send MB/s
        auto step_send_bytes = new_st.total_send_bytes_ - total_send_bytes_;
        auto rate_send_bytes =
            static_cast<double>(step_send_bytes) / 1024.0 / 1024.0 / time_step;  // MB/s

        // send P/s
        auto step_send_packet = new_st.total_send_packet_ - total_send_packet_;
        auto rate_send_packet = static_cast<double>(step_send_packet) / time_step;  // P/s

        std::cout << "recv: " << rate_recv_bytes << " MB/s" << std::endl;
        std::cout << "recv: " << rate_recv_packet << " P/s" << std::endl;
        std::cout << "send: " << rate_send_bytes << " MB/s" << std::endl;
        std::cout << "send: " << rate_send_packet << " P/s" << std::endl;
        std::cout << "error: " << total_error_ << std::endl;
        std::cout << "############################" << std::endl;
        std::cout << std::endl;

        // update this old st
        total_recv_bytes_ = new_st.total_recv_bytes_.load();
        total_recv_packet_ = new_st.total_recv_packet_.load();
        total_send_bytes_ = new_st.total_send_bytes_.load();
        total_send_packet_ = new_st.total_send_packet_.load();
        total_error_ = new_st.total_error_.load();
    }

    std::atomic<uint32_t> total_recv_packet_{0};
    std::atomic<uint64_t> total_recv_bytes_{0};
    std::atomic<uint32_t> total_send_packet_{0};
    std::atomic<uint64_t> total_send_bytes_{0};
    std::atomic<uint32_t> total_error_{0};
};

class client : public std::enable_shared_from_this<client> {
public:
    client(asio::io_context& io_context, const std::string& server_ip, short server_port)
        : socket_(io_context, tcp::endpoint(tcp::v4(), 0)),
          server_ip_(server_ip),
          server_port_(server_port),
          timer_(io_context),
          old_mystat_(std::make_shared<stats>()),
          mystat_(std::make_shared<stats>()) {
        TimerCount();
        do_connect();
    }

private:
    void do_connect() {
        /*
                ip::address addr = ip::address::from_string(host_.c_str());
          TcpEndpoint ep(addr, port_);
          */
        tcp::endpoint server_endpoint(asio::ip::address::from_string(server_ip_), server_port_);
        socket_.async_connect(server_endpoint, [this](std::error_code ec) {
            if (!ec) {
                do_write();
            } else {
                std::cout << "connect error:" << ec.message() << std::endl;
            }
        });
    }

    void do_read() {
        socket_.async_read_some(asio::buffer(data_, max_length),
                                [this](std::error_code ec, std::size_t length) {
                                    if (!ec) {
                                        this->mystat_->total_recv_bytes_ += length;
                                        this->mystat_->total_recv_packet_ += 1;
                                        do_write(length);
                                    }
                                });
    }

    void do_write() {
        std::string str(max_length, 'c');
        std::memcpy(data_, str.data(), max_length);
        do_write(max_length, 0);
    }

    void do_write(std::size_t wlength, uint32_t offset = 0) {
        asio::async_write(socket_, asio::buffer(data_ + offset, wlength - offset),
                          [this, wlength, offset](std::error_code ec, std::size_t length) {
                              if (!ec) {
                                  this->mystat_->total_send_bytes_ += length;
                                  this->mystat_->total_send_packet_ += 1;
                                  if (offset + length < wlength) {
                                      // left part to write
                                      do_write(wlength, offset + length);
                                  } else {
                                      // write finished
                                      do_write(wlength, 0);
                                  }
                              }
                          });
    }

    void TimerCount() {
        timer_.expires_after(std::chrono::seconds(5));
        timer_.async_wait([this](const boost::system::error_code& error) {
            if (error) {
                std::cout << "timer error:" << error.message() << std::endl;
                return;
            }

            this->old_mystat_->PrintAndUpdate(this->mystat_, 5);

            this->TimerCount();
        });
    }

private:
    tcp::socket socket_;
    std::string server_ip_;
    uint16_t server_port_;
    enum { max_length = 63 * 1024 };
    char data_[max_length];
    boost::asio::steady_timer timer_;
    std::shared_ptr<stats> old_mystat_;
    std::shared_ptr<stats> mystat_;
};

int main(int argc, char* argv[]) {
    try {
        if (argc != 3) {
            std::cerr << "Usage: async_tcp_echo_client  <server_ip> <server_port>\n";
            return 1;
        }

        asio::io_context io_context;

        client s(io_context, argv[1], std::atoi(argv[2]));

        io_context.run();
    } catch (std::exception& e) {
        std::cerr << "Exception: " << e.what() << "\n";
    }

    return 0;
}