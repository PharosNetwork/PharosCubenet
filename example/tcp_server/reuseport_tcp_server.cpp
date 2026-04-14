// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

//
// async_tcp_echo_server.cpp
// ~~~~~~~~~~~~~~~~~~~~~~~~~
//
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

class session {
public:
    session(tcp::socket socket)
        : socket_(std::move(socket)),
          timer_(socket.get_executor()),
          old_mystat_(std::make_shared<stats>()),
          mystat_(std::make_shared<stats>()) {
        server_ip_ = socket_.local_endpoint().address().to_string();
        server_port_ = socket_.local_endpoint().port();
        client_ip_ = socket_.remote_endpoint().address().to_string();
        client_port_ = socket_.remote_endpoint().port();

        std::cout << "create tcp server session server:" << server_ip_ << ":" << server_port_
                  << " client:" << client_ip_ << ":" << client_port_ << std::endl;
    }

    void start() {
        TimerCount();
        do_read();
    }

private:
    void do_read() {
        socket_.async_read_some(
            asio::buffer(data_, max_length), [this](std::error_code ec, std::size_t length) {
                if (!ec) {
                    this->mystat_->total_recv_bytes_ += length;
                    this->mystat_->total_recv_packet_ += 1;
                    do_write(length);
                } else {
                    std::cout << "read error:" << ec.message()
                              << " tcp server session server:" << server_ip_ << ":" << server_port_
                              << " client:" << client_ip_ << ":" << client_port_ << std::endl;
                }
            });
    }

    void do_write(std::size_t length) {
        asio::async_write(socket_, asio::buffer(data_, length),
                          [this](std::error_code ec, std::size_t length) {
                              if (!ec) {
                                  this->mystat_->total_send_bytes_ += length;
                                  this->mystat_->total_send_packet_ += 1;
                                  do_read();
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

    tcp::socket socket_;
    enum { max_length = 1 * 1024 };
    char data_[max_length];
    boost::asio::steady_timer timer_;
    std::shared_ptr<stats> old_mystat_;
    std::shared_ptr<stats> mystat_;
    std::string server_ip_;
    uint16_t server_port_;
    std::string client_ip_;
    uint16_t client_port_;
};

class server {
public:
    server(asio::io_context& io_context, short port) : acceptor_(io_context) {
        acceptor_.open(tcp::v4());
        // set_option not work
        // boost::asio::socket_base::reuse_address option(true);
        // acceptor_.set_option(option);
        int one = 1;
        setsockopt(acceptor_.native_handle(), SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &one,
                   sizeof(one));
        boost::asio::ip::tcp::endpoint ep(tcp::v4(), port);
        acceptor_.bind(ep);
        acceptor_.listen();

        do_accept();
    }

private:
    void do_accept() {
        acceptor_.async_accept([this](std::error_code ec, tcp::socket socket) {
            if (!ec) {
                auto s = std::make_shared<session>(std::move(socket));
                session_vec_.push_back(s);
                s->start();
            }

            do_accept();
        });
    }

private:
    tcp::acceptor acceptor_;
    std::vector<std::shared_ptr<session>> session_vec_;
};

int main(int argc, char* argv[]) {
    try {
        if (argc != 2) {
            std::cerr << "Usage: reuseport_tcp_server <port1,port2...>\n";
            return 1;
        }

        std::string server_ports = argv[1];
        std::vector<uint16_t> server_port_list;
        auto sp = server_ports;
        while (true) {
            auto pos = sp.find_first_of(',');
            if (pos == std::string::npos) {
                auto port = std::atoi(sp.c_str());
                server_port_list.push_back(port);
                break;
            }
            auto port = std::atoi(sp.substr(0, pos).c_str());
            server_port_list.push_back(port);
            if (pos == sp.size() - 1) {
                break;
            }
            sp = sp.substr(pos + 1);
        }

        asio::io_context io_context;
        std::vector<std::shared_ptr<server>> server_vec;

        for (const auto server_port : server_port_list) {
            auto s = std::make_shared<server>(io_context, server_port);
            server_vec.push_back(s);
        }

        io_context.run();
    } catch (std::exception& e) {
        std::cerr << "Exception: " << e.what() << "\n";
    }

    return 0;
}
