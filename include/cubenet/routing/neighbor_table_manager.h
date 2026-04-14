// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_MANAGER_H_
#define CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_MANAGER_H_

#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/routing/neighbor_table_impl.h"

namespace cubenet {

class NeighborTableManager : public enable_shared_from_base {
public:
    explicit NeighborTableManager(const std::shared_ptr<MessageHandlerManager>& message_handler);
    virtual ~NeighborTableManager();

public:
    bool AddNeighborTable(const std::string& kadkey_prefix,
                          const std::shared_ptr<NeighborTableImpl>& neighbor_table);
    bool RemoveNeighborTable(const std::string& kadkey_prefix);
    std::shared_ptr<NeighborTableImpl> GetNeighborTable(const std::string& kadkey_prefix) const;
    bool RemoveAllNeighborTable();
    std::vector<std::shared_ptr<NeighborTableImpl>> GetAllNeighborTable() const;
    std::map<std::string, uint32_t> GetAllNeighborTableSize() const;

    void AddInnerHandler();
    bool RegisterMessageHandler(uint32_t message_type, HandlerProc callback);

    // void HandleBootstrapJoinRequest(const std::shared_ptr<DeliverSession>& session,
    //                                 const std::shared_ptr<types::TransportMessage>& message);
    // void HandleBootstrapJoinResponse(const std::shared_ptr<DeliverSession>& session,
    //                                  const std::shared_ptr<types::TransportMessage>& message);
    // void HandleFindNodeRequest(const std::shared_ptr<DeliverSession>& session,
    //                            const std::shared_ptr<types::TransportMessage>& message);
    // void HandleFindNodeResponse(const std::shared_ptr<DeliverSession>& session,
    //                             const std::shared_ptr<types::TransportMessage>& message);
    // void HandlePingNode(const std::shared_ptr<DeliverSession>& session,
    //                     const std::shared_ptr<types::TransportMessage>& message);
    // void HandlePongNode(const std::shared_ptr<DeliverSession>& session,
    //                     const std::shared_ptr<types::TransportMessage>& message);
    void HandleRoutingExchangeMessage(const std::shared_ptr<DeliverSession>& session,
                                      const std::shared_ptr<types::TransportMessage>& message);

private:
    std::shared_ptr<MessageHandlerManager> message_handler_{nullptr};
    // key is kadkeyprefix
    std::map<std::string, std::shared_ptr<NeighborTableImpl>> neighbor_table_map_;
    mutable std::mutex neighbor_table_map_mutex_;
};
using NeighborTableManagerPtr = std::shared_ptr<NeighborTableManager>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_MANAGER_H_
