// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_SERVER_H_
#define CUBE_NET_LIGHTNET_SERVER_H_

#include <thread>
#include <vector>
#include <string>
#include <memory>
#include <map>

#include "include/cubenet/lightnet/event_loop.h"
#include "include/cubenet/lightnet/session_base_manager.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/utils/p2p_utils_struct.h"

namespace cubenet {

namespace lightnet {

struct ServerMeta {
    std::string ip_;
    int port_;
    uint64_t idle_timeout_{360000};
    NetworkType session_type_{NetworkType::kHTTP};
};

typedef struct ServerCoreData {
    ServerCoreData();
    ~ServerCoreData() = default;

    uint32_t dispatcher_index{0};
    std::thread event_loop_thread;
    lightnet::EventLoop event_loop;
    std::unique_ptr<Acceptor> acceptor;
} ServerCoreData;

/*
 *  main_reactor
 */
class Server {
  public:
    Server(const NodeEndPoint& host_endpoint,
           const LightNetOptions& lightnet_options,
           lightnet::SessionBaseManager* session_manager);
    ~Server() = default;

    void Start();
    bool Listen();
    void Stop();

  private:
    void AsyncAccept(uint32_t index, lightnet::ProtocolType protocol_type);
    void DispatchClient(uint32_t dispatcher_index,
                        std::shared_ptr<lightnet::Socket> socket,
                        lightnet::ProtocolType protocol_type);

  private:
    ServerMeta server_meta_;
    bool is_for_inner_debug_{false};
    uint32_t accept_thread_count_{0};
    lightnet::SessionBaseManager* session_manager_{nullptr};
    std::vector<std::unique_ptr<ServerCoreData>> core_datas_;
};

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_SERVER_H_
