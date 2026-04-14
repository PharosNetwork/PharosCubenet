// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_TEST_UT_P2P_NETWORK_IMPL_H_
#define CUBENET_TEST_UT_P2P_NETWORK_IMPL_H_

#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"
#include "src/schema/cubenet.ssz.h"

namespace cubenet {

class UnitTestP2pNetworkImpl : public P2pNetworkImpl {
public:
    // just trun protected function to public function
    void HandleP2pNetworkMessage(
        const std::shared_ptr<DeliverSession>& session,
        const std::shared_ptr<types::TransportMessage>& message) override;
    bool LoadCacheNeighbors(std::vector<NodeDetail>& cache_seeds) override;
};

}  // namespace cubenet

#endif  // CUBENET_TEST_UT_P2P_NETWORK_IMPL_H_
