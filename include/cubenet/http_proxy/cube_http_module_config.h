// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_MODULE_CONFIG_H_
#define CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_MODULE_CONFIG_H_

#include <map>
#include <string>
#include <vector>

#include "include/cubenet/common/const_define.h"

namespace cubenet {

/*
// config is something like ...

{
  "cubenet": {
    "logging": {
      "log_conf": "../conf/log.conf"
    },
    "type": "p2p",
    "nid": "test_account_addr_0",
    "p2p": {
      "public_ip": "127.0.0.1",
      "port": 18230,
      "protocol": "ssl",
      "seeds": [
      "127.0.0.1:18230", "127.0.0.1:18231"
      ],
      "heartbeat_interval": 3000,
      "connection_check_interval": 5000,
      "key_passwd": "xxxxxx",
      "secret": {
        "ca_cert_file": "../certs/ca.crt",
        "cert_file": "../certs/server.crt",
        "key_file": "../certs/server.key"
      },
      "verify_node_cert": false,
      "enable_compress": false,
      "compress_type": "snappy",
      "compress_size_limit": 1024,
      "max_message_size": 16777216,
      "handler_thread_cnt": 2,
      "worker_thread_cnt": 2,
      "inner_worker_thread_cnt": 2
    },
    "admin": {
        "http_server":[
            {
                "status": false,
                "server_ip":"0.0.0.0",
                "server_port":8080
            },
            {
                "status": false,
                "server_ip":"0.0.0.0",
                "server_port":4433,
                "server_cert":"../certs/btn_https_server.crt",
                "server_key":"../certs/btn_https_server.key"
            }
        ]
    }
  }
}
*/

struct HttpProxyServerInfo {
    std::string server_ip_{"127.0.0.1"};
    uint16_t server_port_{8080};
    std::string server_cert_;              // optional, just for https
    std::string server_key_;               // optional, just for https
    std::string protocol_{HTTP_PROTOCOL};  // optional
    std::string ToString() {
        std::string out;
        out.append("server_ip_:");
        out.append(server_ip_);
        out.append("server_port_:");
        out.append(std::to_string(server_port_));
        out.append("server_cert_:");
        out.append(server_cert_);
        out.append("server_key_:");
        out.append(server_key_);
        out.append("protocol_:");
        out.append(protocol_);
        return out;
    }
};

struct HttpProxyServerInfos {
    std::vector<HttpProxyServerInfo> proxy_servers_;
};

}  // namespace cubenet


#endif // CUBENET_INCLUDE_HTTP_PROXY_CUBE_HTTP_MODULE_CONFIG_H_
