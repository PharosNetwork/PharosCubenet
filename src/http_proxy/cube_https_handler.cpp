// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/http_proxy/cube_https_handler.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/line_parser.h"

namespace bp = boost::property_tree;

namespace cubenet {

bool HttpsHandler::DefaultNotFound(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_DEBUG("not found, http:%s path:%s method:%s query_string:%s\n content:%s",
              req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
              req->query_string.c_str(), req->content.string().c_str());

    res->write(SimpleWeb::StatusCode::client_error_not_found);
    return true;
}

bool HttpsHandler::DefaultError(SvrsResponsePtr res, SvrsRequestPtr req,
                                const SimpleWeb::error_code& ec) {
    CUBE_LOG_DEBUG("error, http:%s path:%s method:%s query_string:%s\n content:%s",
              req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
              req->query_string.c_str(), req->content.string().c_str());
    return true;
}

bool HttpsHandler::Index(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_DEBUG("http:%s path:%s method:%s query_string:%s\n content:%s", req->http_version.c_str(),
              req->path.c_str(), req->method.c_str(), req->query_string.c_str(),
              req->content.string().c_str());
    res->write();
    return true;
}

bool HttpsHandler::Headers(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_DEBUG("http:%s path:%s method:%s query_string:%s\n content:%s", req->http_version.c_str(),
              req->path.c_str(), req->method.c_str(), req->query_string.c_str(),
              req->content.string().c_str());

    bp::ptree res_content;
    bp::ptree pt_headers;
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& x : req_headers) {
        pt_headers.put(x.first, x.second);
    }
    res_content.put_child("headers", pt_headers);
    std::ostringstream os;
    bp::write_json(os, res_content);

    std::string str_res_content = os.str();
    SimpleWeb::CaseInsensitiveMultimap res_headers;
    res_headers.insert({"Content-Type", "application/json"});
    res_headers.insert({"Connection", "keep-alive"});
    res->write(str_res_content, res_headers);
    return true;
}

bool HttpsHandler::ResponseHeaders(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_DEBUG("http:%s path:%s method:%s query_string:%s\n content:%s", req->http_version.c_str(),
              req->path.c_str(), req->method.c_str(), req->query_string.c_str(),
              req->content.string().c_str());

    bp::ptree res_content;
    res_content.put("Content-Type", "application/json");
    std::ostringstream os;
    bp::write_json(os, res_content);
    std::string str_res_content = os.str();

    SimpleWeb::CaseInsensitiveMultimap res_headers;
    res_headers.insert({"Content-Type", "application/json"});
    res_headers.insert({"Connection", "keep-alive"});
    res->write(str_res_content, res_headers);
    return true;
}

bool HttpsHandler::Get(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_DEBUG("http:%s path:%s method:%s query_string:%s\n content:%s", req->http_version.c_str(),
              req->path.c_str(), req->method.c_str(), req->query_string.c_str(),
              req->content.string().c_str());

    bp::ptree res_content;
    res_content.put("Content-Type", "application/json");

    bp::ptree pt_headers;
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& x : req_headers) {
        pt_headers.put(x.first, x.second);
    }
    res_content.put_child("headers", pt_headers);

    bp::ptree pt_args;
    auto query_fields = req->parse_query_string();
    for (const auto& x : query_fields) {
        pt_args.put(x.first, x.second);
    }
    res_content.put_child("args", pt_args);

    res_content.put("url", req->path);
    res_content.put("origin", req->remote_endpoint_address());
    res_content.put("origin_port", req->remote_endpoint_port());

    std::ostringstream os;
    bp::write_json(os, res_content);
    std::string str_res_content = os.str();

    SimpleWeb::CaseInsensitiveMultimap res_headers;
    res_headers.insert({"Content-Type", "application/json"});
    res_headers.insert({"Connection", "keep-alive"});
    res->write(str_res_content, res_headers);
    return true;
}

bool HttpsHandler::Post(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_DEBUG("http:%s path:%s method:%s query_string:%s\n content:%s", req->http_version.c_str(),
              req->path.c_str(), req->method.c_str(), req->query_string.c_str(),
              req->content.string().c_str());

    auto req_content = req->content.string();
    bp::ptree res_content;
    res_content.put("Content-Type", "application/json");

    bp::ptree pt_headers;
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& x : req_headers) {
        pt_headers.put(x.first, x.second);
    }
    res_content.put_child("headers", pt_headers);

    bp::ptree pt_args;
    auto query_fields = req->parse_query_string();
    for (const auto& x : query_fields) {
        pt_args.put(x.first, x.second);
    }
    res_content.put_child("args", pt_args);

    res_content.put("url", req->path);
    res_content.put("origin", req->remote_endpoint_address());
    res_content.put("origin_port", req->remote_endpoint_port());
    res_content.put("body", req_content);

    std::ostringstream os;
    bp::write_json(os, res_content);
    std::string str_res_content = os.str();

    SimpleWeb::CaseInsensitiveMultimap res_headers;
    res_headers.insert({"Content-Type", "application/json"});
    res_headers.insert({"Connection", "keep-alive"});
    res->write(str_res_content, res_headers);
    return true;
}

bool HttpsHandler::Cookies(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_DEBUG("http:%s path:%s method:%s query_string:%s\n content:%s", req->http_version.c_str(),
              req->path.c_str(), req->method.c_str(), req->query_string.c_str(),
              req->content.string().c_str());

    bp::ptree res_content;
    bp::ptree pt_cookies;
    std::string req_cookies;
    auto header_it = req->header.find("Cookies");
    if (header_it != req->header.end()) {
        req_cookies = header_it->second;
    }

    LineParser line_split(req_cookies.c_str(), ';', req_cookies.size());
    for (uint32_t i = 0; i < line_split.Count(); ++i) {
        std::string item(line_split[i]);
        LineParser item_line_split(item.c_str(), '=', item.size());
        if (item_line_split.Count() != 2) {
            continue;
        }
        std::string key = item_line_split[0];
        std::string value = item_line_split[1];
        pt_cookies.put(key, value);
    }
    res_content.put_child("cookies", pt_cookies);

    std::ostringstream os;
    bp::write_json(os, res_content);
    std::string str_res_content = os.str();

    SimpleWeb::CaseInsensitiveMultimap res_headers;
    res_headers.insert({"Content-Type", "application/json"});
    res_headers.insert({"Connection", "keep-alive"});
    res->write(str_res_content, res_headers);
    return true;
}

// end for HttpsHandler

// begin AdminHttpsHandler

bool AdminHttpsHandler::AdminHttpsHandler::HandleTest(SvrsResponsePtr res, SvrsRequestPtr req) {
    CUBE_LOG_DEBUG("http:%s path:%s method:%s query_string:%s\n content_size:%u",
              req->http_version.c_str(), req->path.c_str(), req->method.c_str(),
              req->query_string.c_str(), req->content.size());
    CUBE_LOG_DEBUG("headers:\n");
    SimpleWeb::CaseInsensitiveMultimap req_headers = req->header;
    for (const auto& item : req_headers) {
        CUBE_LOG_DEBUG("%s:%s", item.first.c_str(), item.second.c_str());
    }

    // res->write(SimpleWeb::StatusCode::success_ok);
    // return true;

    SimpleWeb::CaseInsensitiveMultimap res_headers;
    res_headers.insert({"Content-Type", "application/json"});
    res_headers.insert({"Connection", "keep-alive"});
    res_headers.insert({"Cache-Control", "max-age=86400"});

    struct SendInfo {
        uint64_t length_ = 100 * 1024 * 1024;
        uint64_t send_length_ = 0;
    };
    auto send_info = std::make_shared<SendInfo>();

    res_headers.emplace("Content-Length", std::to_string(send_info->length_));
    res->write(res_headers);

    class TestBigData {
    public:
        TestBigData() = default;
        ~TestBigData() = default;

    public:
        static void SendBigData(std::shared_ptr<SendInfo> send_info, SvrsResponsePtr old_res) {
            uint32_t slice_length = 100 * 1024;  // 100KB
            if (send_info->send_length_ >= send_info->length_) {
                CUBE_LOG_DEBUG("server send %u bytes finished", send_info->length_);
                return;
            }
            uint32_t ready_send = slice_length;
            if ((send_info->length_ - send_info->send_length_) < slice_length) {
                ready_send = send_info->length_ - send_info->send_length_;
            }
            std::string slice_content(ready_send, 'h');
            old_res->write(slice_content.data(), ready_send);
            CUBE_LOG_DEBUG("server send slice %u bytes", ready_send);
            send_info->send_length_ += ready_send;

            auto send_slice_func = [send_info, old_res](const SimpleWeb::error_code& ec) {
                SendBigData(send_info, old_res);
            };

            old_res->send(send_slice_func);
            // std::this_thread::sleep_for(std::chrono::milliseconds(2000));
            return;
        }
    };

    TestBigData::SendBigData(send_info, res);
    return true;
}

void AdminHttpsHandler::DefaultHandler(SvrsResponsePtr res, SvrsRequestPtr req) {
    if (!handler_func_) {
        CUBE_LOG_WARN("admin handler invalid");
        DefaultNotFound(res, req);
        return;
    }

    handler_func_(res, req);
}

void AdminHttpsHandler::RegisterHandler(AdminHandlerHttpsFunc func) {
    handler_func_ = func;
}


}  // namespace cubenet
