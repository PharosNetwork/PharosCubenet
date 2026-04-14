// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_LIGHTNET_LIGHT_TRANSPORT_IMPL_H_
#define CUBE_NET_LIGHTNET_LIGHT_TRANSPORT_IMPL_H_

#include <map>
#include <memory>
#include <string>

#include "include/cubenet/lightnet/server.h"
#include "include/cubenet/lightnet/session_manager.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/network/io_ctx_thread_group.h"

namespace cubenet {

namespace lightnet {

class LightTransportImpl : public std::enable_shared_from_this<LightTransportImpl> {
  public:
    LightTransportImpl();
    LightTransportImpl(const LightTransportImpl&) = delete;
    LightTransportImpl(const LightTransportImpl&&) = delete;
    void operator=(const LightTransportImpl&) = delete;
    virtual ~LightTransportImpl();

    bool Initialize(const NodeEndPoint& host_endpoint,
                    const LightNetOptions& lightnet_options,
                    lightnet::SessionManager* session_manager);
    bool Run();
    void ShutDown();

  private:
    NodeEndPoint host_endpoint_;
    LightNetOptions lightnet_options_;
    std::shared_ptr<lightnet::Server> server_for_snet_;
    std::shared_ptr<IoCtxThreadGroup> acceptor_thread_group_;
    std::shared_ptr<IoCtxThreadGroup> handler_thread_group_;
};

}  // namespace lightnet

}  // namespace cubenet

#endif  // CUBE_NET_LIGHTNET_LIGHT_TRANSPORT_IMPL_H_
