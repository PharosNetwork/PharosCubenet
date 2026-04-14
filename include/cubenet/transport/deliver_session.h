// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBENET_INCLUDE_NODE_INFO_DELIVER_SESSION_H_
#define CUBENET_INCLUDE_NODE_INFO_DELIVER_SESSION_H_

#include <memory>
#include <chrono>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/network/session.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/network/packet.h"
#include "include/cubenet/common/struct_define.h"

namespace cubenet {

class Deliver;

class DeliverSession : public Session {
public:
    virtual ~DeliverSession() = default;
    virtual void SetDeliver(std::shared_ptr<Deliver> deliver) { deliver_ = deliver; }
    virtual InOutDegree Degree() = 0;
    virtual InOutDegree RealDegree() = 0;
    virtual void GetLocalRemoteVersionInfo(VersionInfo& local_vinfo, VersionInfo& remote_vinfo) = 0;

    virtual std::shared_ptr<Deliver> GetDeliver() {
        if (deliver_.expired()) {
            return nullptr;
        }
        return deliver_.lock();
    }

    uint32_t GetLowerSpecversion() const override {
        return 0;
    }

    uint8_t GetCompressType() override {
        return  CompressType::UNKNOWN_TYPE;
    }


public:
    std::chrono::time_point<std::chrono::system_clock> create_time_ = std::chrono::system_clock::now();

protected:
    DeliverSession(std::shared_ptr<Channel> channel, NetworkType type) : Session(channel, type) {}
    DeliverSession(std::shared_ptr<Deliver> deliver, std::shared_ptr<Channel> channel, NetworkType type) : Session(channel, type), deliver_(deliver) {}

private:
    std::weak_ptr<Deliver> deliver_;
};

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_NODE_INFO_DELIVER_SESSION_H_
