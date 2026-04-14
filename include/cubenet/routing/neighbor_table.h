// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_H_
#define CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_H_


#include <memory>
#include <string>
#include <vector>

#include "include/cubenet/utils/enable_shared_from_base.h"
#include "include/cubenet/node_info/node_info.h"

namespace cubenet {

class NeighborTable : public enable_shared_from_base {
public:
    NeighborTable() = default;
    virtual ~NeighborTable() = default;

protected:
    virtual void Bootstrap() = 0;
    virtual bool AddNode(const NodeInfoPtr& ninfo) = 0;
    virtual bool RemoveNode(const NodeInfoPtr& ninfo) = 0;
};
using NeighborTablePtr = std::shared_ptr<NeighborTable>;

} // namespace cubenet

#endif // CUBENET_INCLUDE_ROUTING_NEIGHBOR_TABLE_H_
