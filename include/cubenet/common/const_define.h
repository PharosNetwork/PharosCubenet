// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace cubenet {

const uint32_t MAX_HOP_NUM = 20;
const uint32_t REPEATED_VALUE = 20;

const std::string CACHE_NODES_FILEPATH = "./.cache_nodes.json";
const std::string CUBE_RUNTIME_FILEPATH = "./.runtime.json";
const std::string TEMP_KEY_FILE_NAME = "./temp_server.key";
const std::string HTTP_PROTOCOL = "http";
const std::string HTTPS_PROTOCOL = "https";

// routing
const uint32_t DEFAULT_BOOTSTRAP_INTERVAL_MS = 2000;
const uint32_t DEFAULT_FINDNODE_INTERVAL_MS = 3000;
const uint32_t DEFAULT_PINGNODE_INTERVAL_MS = 5000;
const uint32_t DEFAULT_FINDNODE_LIMIT_SIZE = 30;
const uint32_t PINGNODE_BEGIN_WAIT = 10;
const uint32_t PINGNODE_WAIT_MAX_CNT = 100;
const uint32_t DEFAULT_ROUTING_EXCHANGE_INTERVAL_MS = 2000;
const uint32_t DEFAULT_ROUTING_CALCULATE_INTERVAL_MS = 2000;
const uint32_t DEFAULT_CACHE_NEIGHBORS_INTERVAL_MS = 300000;
const uint32_t MAX_IN_DEGREE_NODES = 300;
const uint32_t MAX_OUT_DEGREE_NODES = 300;
const uint32_t FIND_NODES_STEP_SIZE = 64;
const uint32_t UPDATE_ENDPOINT_NODE_SIZE = 16;
const uint32_t BOOT_MAX_NODES = 8;
const uint32_t NEIGHBOR_TABLE_BLOOM_FILTER_ELEMENT_NUM = MAX_IN_DEGREE_NODES + MAX_OUT_DEGREE_NODES;
const double NEIGHBOR_TABLE_BLOOM_FILTER_FALSE_POSITIVE_RATE = 0.01;
const uint32_t MIN_OUT_DEGREE_THRESHHOLD = 1;
const uint32_t MIN_IN_DEGREE_THRESHHOLD = 2;
const uint32_t DEFAULT_METRIC_NETWORK_INTERVAL_MS = 5000;
const uint32_t DEFAULT_ROUTING_CHECK_DIJKSTRA_INTERVAL_MS = 20000;
const uint32_t DEFAULT_NEIGHBOR_CHECK_INTERVAL_MS = 55000;    // 55s why? 55s + 5s(ping/pong), recover time 1min
const uint32_t DEFAULT_NEIGHBOR_CHECK_EXPIRE_TIME_MS = 5000;  // 5s

// routing strategy
const uint32_t LIMIT_LIST_EXPIRE_TIME = 60000;     // 60second
const uint32_t ROUTE_PATH_MAP_EXPIRE_TIME = 5000;  // 5second

// about transaction
const uint32_t DEFAULT_HEARTBEAT_LOST_COUNT = 3;  // max heartbeat lost cnt
const uint32_t DEFAULT_CHECK_CONN_INTERVAL_MS = 1000;
const uint32_t DEFAULT_MAX_SESSION_IDLE_TIME_MS = 1000 * 60 * 5;            // 5min
const uint32_t DEFAULT_ALL_STAT_SESSION_CHECK_INTERVAL_MS = 1000 * 60 * 6;  // 6min

// about connection
const uint32_t DEFAULT_HEARTBEAT_INTERVAL_MS = 3000;         // mill sec
const uint32_t DEFAULT_CONNECTION_CHECK_INTERVAL_MS = 5000;  // mill sec
const uint32_t DEFAULT_MAX_CONNECT_RETRY_COUNT = 10;
const uint32_t DEFAULT_CHECK_SRTT_INTERVAL_MS = 3000;  // mill sec
const float DEFAULT_SRTT_FACTOR = 0.7;
const float DEFAULT_SRTT = 5.0;
const float DEFAULT_RTT = 5.0;
const float DEFAULT_MAX_RTT = 100.0;
const uint32_t DEFAULT_BLACK_LIST_EXPIRE_TIME_MS = 5 * 60 * 1000;  // 5min
const uint32_t DEFAULT_MAX_FIND_NODE_IP_CNT = 16;

// gossip to next layer nodes number
const uint32_t SIMPLE_BROADCAST_NEXT_RELAY_NUM = 8;
// bloomfilter container max element number
const uint32_t BLOOM_FILTER_ELEMENT_NUM = 100;
// bloomfilter tolerate error
const double BLOOM_FILTER_FALSE_POSITIVE_RATE = 0.01;

// WeightPath limit expired time
const uint64_t WEIGHT_PATH_LIMIT_EXPIRED_TIME = 1 * 60 * 60 * 1000;  // milliseconds 1hour

// default multilayer multicast relay one time for one node
const uint32_t DEFAULT_RELAY_REPEAT_COUNT = 1;

const uint64_t DEFAULT_MAX_MEM_LIMIT = 0;                               // no limit
const uint32_t DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT = 0;                   // no limit
const uint32_t DEFAULT_MIN_ONE_CHANNEL_MEM_LIMIT_STEP_PERCENTAGE = 90;  // every step 90%
const uint32_t DEFAULT_READ_MEM_LIMIT_PERCENTAGE = 10;

// thread alive check
const uint32_t DEFAULT_ALIVE_CHECK_INTERVAL_MS = 30 * 1000;  // 30seconds
const uint32_t DEFAULT_DEADLOCK_CHECK_MS = 3 * 60 * 1000;    // 3min

// admin.http_server
const std::string DEFAULT_HTTP_SERVER_IP = "127.0.0.1";
const uint16_t DEFAULT_HTTP_SERVER_PORT = 48080;
const bool DEFAULT_HTTP_SERVER_STATUS = true;
const uint16_t DEFAULT_CUBE_DATA_HTTP_SERVER_PORT = 8864;
const bool DEFAULT_CUBE_DATA_HTTP_SERVER_STATUS = false;
const bool DEFAULT_PERMIT_REMOTE_DEBUG = false;
const bool DEFAULT_PERMIT_REMOTE_QUERY = false;

// app version
const std::string DEFAULT_APP_VERSION = "2.6.20";
// if app_version == 2.6.20, then set spec_version = 1, enable version_after in cubenet.ssz
const uint32_t DEFAULT_SPEC_VERSION = 1;

// noise cipher suite
const std::string DEFAULT_NOISE_CIPHER_SUITE_AEAD = "ChaCha20Poly1305";
const std::string DEFAULT_NOISE_CIPHER_SUITE_DH = "X25519";
const std::string DEFAULT_NOISE_CIPHER_SUITE_HASH = "SHA256";

// host
const std::string DEFAULT_HOST_IP = "0.0.0.0";
const uint16_t DEFAULT_HOST_PORT = 19000;
const std::string DEFAULT_HOST_PROTOCOL = "noise_tcp";

// metric
const bool DEFAULT_METRIC_ENABLE = false;
const std::string DEFAULT_METRIC_INSTANCE_NAME = "default_instance";
const std::string DEFAULT_METRIC_JOB_NAME = "cubenet_test";
const std::string DEFAULT_METRIC_REMOTE_HOST = "";
const uint16_t DEFAULT_METRIC_REMOTE_PORT = 80;
const uint64_t DEFAULT_METRIC_PUSH_INTERVAL_MS = 1000;
const bool DEFAULT_METRIC_MONITOR_PROCESS = true;

// max client/server role connections
const uint32_t DEFAULT_MAX_CLIENT_CONNECTION_SIZE = 2;
const uint32_t DEFAULT_MAX_SERVER_CONNECTION_SIZE = 2;
const uint32_t DEFAULT_MAX_CONNECTION_FACTOR = 1;

const uint32_t DEFAULT_ACCEPTOR_THREAD_CNT = 1;
const uint32_t DEFAULT_HANDLER_THREAD_CNT = 32;
const uint32_t DEFAULT_WORKER_THREAD_CNT = 16;
const uint32_t DEFAULT_INNER_WORKER_THREAD_CNT = 16;

const bool DEFAULT_DISABLE_TLS_CERT = false;
const bool DEFAULT_LOADCACHE_NODES = true;
const bool DEFAULT_ENABLE_COMPRESS = true;

const uint32_t DEFAULT_COMPRESS_SIZE_LIMIT = 1024;
const std::string DEFAULT_COMPRESS_TYPE = "snappy";
const uint32_t DEFAULT_CONNECT_TIMEOUT = 5000;
const uint64_t DEFAULT_MAX_MESSAGE_SIZE = 1024u * 1024u * 640;

const bool DEFAULT_PUBKEY_NID_VERIFY = true;

// lightnet

const uint32_t DEFAULT_LIGHTNET_ACCEPTOR_THREAD_CNT = 1;
const uint32_t DEFAULT_LIGHTNET_HANDLER_THREAD_CNT = 2;
const uint32_t DEFAULT_LIGHTNET_WORKER_THREAD_CNT = 2;
const uint32_t DEFAULT_LIGHTNET_IDLE_TIMEOUT = 360000;
const uint32_t DEFAULT_LIGHTNET_MAX_SESSION_COUNT = 0;
const uint32_t DEFAULT_LIGHTNET_CLIENT_MAX_SIZE = 16777216;
const uint32_t DEFAULT_LIGHTNET_MAX_BUFFER_CAPACITY = 16384;
const uint32_t DEFAULT_LIGHTNET_KEEPALIVE_TIMEOUT = 75000;
const uint32_t DEFAULT_LIGHTNET_SEND_TIMEOUT = 60000;
const uint32_t DEFAULT_LIGHTNET_REQUEST_TIMEOUT = 60000;
const std::string DEFAULT_LIGHTNET_HOST_PROTOCOL = "http";
const std::string DEFAULT_LIGHTNET_HTTP_SERVER_IP = "0.0.0.0";
const uint16_t DEFAULT_LIGHTNET_HTTP_SERVER_PORT = 18080;
const std::string DEFAULT_LIGHTNET_HTTP_ADMIN_PATH = "/v1/internal/api/admin";

}  // namespace cubenet
