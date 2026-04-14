// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

//
// async_tcp_echo_client.cpp
// ~~~~~~~~~~~~~~~~~~~~~~~~~
//
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/asio.hpp>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>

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
    client(asio::io_context& io_context, const std::string& server_ip, short server_port,
           uint32_t client_index = 0)
        : server_ip_(server_ip),
          server_port_(server_port),
          socket_(io_context, tcp::endpoint(tcp::v4(), 0)),
          timer_(io_context),
          old_mystat_(std::make_shared<stats>()),
          mystat_(std::make_shared<stats>()) {
        uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::system_clock::now().time_since_epoch())
                                 .count();
        client_id_ = std::to_string(timestamp) + "_client_" + std::to_string(client_index);
        std::string str(max_length - client_id_.size(), 'c');
        std::string str2 = client_id_ + str;
        std::memcpy(data_, str2.data(), max_length);
        TimerCount();
        do_connect();
    }

private:
    void do_connect() {
        tcp::endpoint server_endpoint(asio::ip::address::from_string(server_ip_), server_port_);
        socket_.async_connect(server_endpoint, [this](std::error_code ec) {
            int one = 1;
            setsockopt(socket_.native_handle(), SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));

            this->client_ip_ = this->socket_.local_endpoint().address().to_string();
            this->client_port_ = this->socket_.local_endpoint().port();

            if (!ec) {
                std::cout << "client connect to server:" << this->server_ip_ << ":"
                          << this->server_port_ << " success" << std::endl;
                do_write(max_length);
            } else {
                std::cout << "client connect to server:" << this->server_ip_ << ":"
                          << this->server_port_ << " error:" << ec.message() << std::endl;
            }
        });
    }

    void do_read() {
        socket_.async_read_some(
            asio::buffer(data_, max_length), [this](std::error_code ec, std::size_t length) {
                if (!ec) {
                    // do some verify of echo string
                    std::string client_id(data_, this->client_id_.size());
                    if (client_id == this->client_id_) {
                        this->mystat_->total_recv_bytes_ += length;
                        this->mystat_->total_recv_packet_ += 1;
                    } else {
                        std::cout << "client read from server:" << this->server_ip_ << ":"
                                  << this->server_port_ << " not match raw data" << std::endl;
                    }

                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    do_write(length);
                } else {
                    std::cout << "client read from server:" << this->server_ip_ << ":"
                              << this->server_port_ << " error:" << ec.message() << std::endl;
                }
            });
    }

    void do_write(std::size_t length) {
        asio::async_write(
            socket_, asio::buffer(data_, length), [this](std::error_code ec, std::size_t length) {
                if (!ec) {
                    this->mystat_->total_send_bytes_ += length;
                    this->mystat_->total_send_packet_ += 1;
                    do_read();
                } else {
                    std::cout << "client write to server:" << this->server_ip_ << ":"
                              << this->server_port_ << " error:" << ec.message() << std::endl;
                }
            });
    }

    void TimerCount() {
        timer_.expires_after(std::chrono::seconds(2));
        timer_.async_wait([this](const boost::system::error_code& error) {
            if (error) {
                std::cout << "timer error:" << error.message() << std::endl;
                return;
            }

            // this->old_mystat_->PrintAndUpdate(this->mystat_, 5);

            auto step =
                std::abs(this->mystat_->total_send_packet_ - this->mystat_->total_recv_packet_);
            std::string status = step <= 2 ? "ok" : "error";
            std::cout << this->client_id_ << " client:" << this->client_ip_ << ":"
                      << this->client_port_ << " server:" << this->server_ip_ << ":"
                      << this->server_port_ << " send_packet:" << this->mystat_->total_send_packet_
                      << " recv_packet:" << this->mystat_->total_recv_packet_
                      << " status:" << status << std::endl;

            this->TimerCount();
        });
    }

private:
    std::string server_ip_;
    uint16_t server_port_;
    std::string client_ip_;
    uint16_t client_port_;
    std::string client_id_;
    tcp::socket socket_;
    enum { max_length = 1 * 1024 };
    char data_[max_length];
    boost::asio::steady_timer timer_;
    std::shared_ptr<stats> old_mystat_;
    std::shared_ptr<stats> mystat_;
};

int main(int argc, char* argv[]) {
    try {
        // For each server_port, session_num connections are created, so the total number of connections is
        // server_port_num * session_num connections
        if (argc != 4) {
            std::cerr << "Usage: reuseport_tcp_client  <server_ip> <server_port1,server_port2,"
                         "...> <session_num>\n";
            return 1;
        }

        std::string server_ip = argv[1];
        std::string server_ports = argv[2];
        uint32_t session_num = std::atoi(argv[3]);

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

        std::vector<std::shared_ptr<client>> client_vec;

        uint32_t session_index = 0;
        for (const auto server_port : server_port_list) {
            for (uint32_t i = 0; i < session_num; ++i) {
                auto c =
                    std::make_shared<client>(io_context, server_ip, server_port, session_index);
                client_vec.push_back(c);
                ++session_index;
            }
        }

        io_context.run();
    } catch (std::exception& e) {
        std::cerr << "Exception: " << e.what() << "\n";
    }

    return 0;
}
