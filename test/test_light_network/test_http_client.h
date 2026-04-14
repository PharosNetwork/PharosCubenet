// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "third_party/Simple-Web-Server/client_http.hpp"

#include <future>

// Added for the json-example
#define BOOST_SPIRIT_THREADSAFE
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

// Added for the default_resource example
#include <algorithm>
#include <boost/filesystem.hpp>
#include <fstream>
#include <vector>
#ifdef HAVE_OPENSSL
#include "crypto.hpp"
#endif

using namespace std;
// Added for the json-example:
using namespace boost::property_tree;

using HttpClient = SimpleWeb::Client<SimpleWeb::HTTP>;

class TestHttpClient {
  public:
    TestHttpClient(const std::string& ip, uint16_t port) {
        endpoint_ = ip + ":" + std::to_string(port);
        client_ = std::make_shared<HttpClient>(endpoint_);
    }

  public:
    bool Hello() {
        // Synchronous request examples
        std::string method = "GET";
        std::string path = "/hello";
        try {
            cout << "Example GET request to http://" << endpoint_ << path << endl;
            auto r1 = client_->request(method, path);
            cout << "Response content: " << r1->content.rdbuf()
                 << endl  // Alternatively, use the convenience function r1->content.string()
                 << endl;

            return true;
        } catch (const SimpleWeb::system_error& e) {
            cerr << "Client request error: " << e.what() << endl;
            return false;
        }
        return false;
    }

    std::string Echo(const std::string& echo_str) {
        // Synchronous request examples
        std::string method = "POST";
        std::string path = "/echo";
        try {
            cout << "Example GET request to http://" << endpoint_ << path << endl;
            auto r1 = client_->request(method, path, echo_str);
            std::string body = r1->content.string();
            cout << "Response content: " << body << endl << endl;

            return body;
        } catch (const SimpleWeb::system_error& e) {
            cerr << "Client request error: " << e.what() << endl;
            return "";
        }
        return "";
    }

    std::string AdminAction(const std::string& command = "hello") {
        // Synchronous request examples
        std::string method = "POST";
        std::string path = "/v1/internal/api/admin";

        std::string req_body;
        if (command == "hello") {
            req_body = R"({"request": {"command": "hello", "args": {"arga": "aaa", "argb": "bbb"}}})";
        } else if (command == "echo") {
            req_body = R"({"request": {"command": "echo", "args": {"arga": "echoaaa", "argb": "echobbb"}}})";
        } else {
            req_body = R"({"request": {"command": "hello", "args": {"arga": "aaa", "argb": "bbb"}}})";
        }
        try {
            cout << "Example GET request to http://" << endpoint_ << path << endl;
            auto r1 = client_->request(method, path, req_body);
            std::string res_body = r1->content.string();
            cout << "Response content: " << res_body << endl << endl;

            return res_body;
        } catch (const SimpleWeb::system_error& e) {
            cerr << "Client request error: " << e.what() << endl;
            return "";
        }
        return "";
    }

  private:
    std::string endpoint_;
    std::shared_ptr<HttpClient> client_;
};