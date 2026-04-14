// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <boost/serialization/singleton.hpp>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "include/cubenet/routing/routing_strategy.h"
#include "include/cubenet/routing/routing_utils.h"
#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/test_utils.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {

const uint32_t MOCK_MAX_IN_DEGREE_NODES = 10;
const uint32_t MOCK_MAX_OUT_DEGREE_NODES = 8;
const uint32_t MOCK_MAX_HOP_NUM = 5;

class MockMsgId : public boost::serialization::singleton<MockMsgId> {
  public:
    MockMsgId() = default;
    ~MockMsgId() = default;

    uint32_t Id() {
        if (s_id == std::numeric_limits<uint32_t>::max()) {
            s_id.store(RandomUint32());
        }
        return ++s_id;
    }

  private:
    std::atomic<uint32_t> s_id{RandomUint32()};
};

#define MockMsgIdIns MockMsgId::get_mutable_instance()

class MockNodeInfo {
  public:
    std::string xid_;
    InOutDegree degree_{kInvalidDegree};
};

using MockNodeInfoPtr = std::shared_ptr<MockNodeInfo>;

class MockMessage {
  public:
    explicit MockMessage(const std::string& src) : src_(src), gossip_(true) {}

    MockMessage(const std::string& src, const std::string& dest) : src_(src), dest_(dest) {}

  public:
    uint32_t msg_id_{MockMsgIdIns.Id()};
    std::string src_;
    std::string dest_;
    uint32_t hop_num_{0};
    std::vector<std::string> dest_node_list_;
    // is broadcast or not
    bool gossip_{false};
    // record each real route node  from src to dest, [src,...,dest]
    std::vector<std::string> real_route_path_;
};

using MockMessagePtr = std::shared_ptr<MockMessage>;

enum ReturnCode : uint32_t {
    kSendError = 0,
    kSendOk,
    kRecvOk,
};

class CubeP2pNetwork;
using CubeP2pNetworkPtr = std::shared_ptr<CubeP2pNetwork>;

std::string OutSubstr(const std::string& str) {
    if (str.size() <= 6) {
        return str;
    }

    auto new_str = str.substr(str.size() - 6);
    return new_str;
}

class MockCubemliaTable {
  public:
    MockCubemliaTable(const std::string& host_nid, CubeP2pNetworkPtr cube_p2p)
            : host_node_info_(std::make_shared<MockNodeInfo>()),
              in_nodes_count_(0),
              out_nodes_count_(0),
              cube_p2p_(cube_p2p) {
        host_node_info_->xid_ = host_nid;
        routing_strategy_ = std::make_shared<RoutingStrategy>(host_nid);
    }

    uint32_t GetAvailableInNodesCount();

    uint32_t GetAvailableOutNodesCount();

    bool AddNode(MockNodeInfoPtr node_info, InOutDegree degree);

    const MockNodeInfoPtr& GetHostNodeInfo() const;
    std::shared_ptr<RoutingStrategy> GetRoutingStrategy();
    std::vector<std::string> QueryWholeRoutePath(const std::string& to);

    const std::map<std::string, MockNodeInfoPtr>& GetAllNeighbor() const;
    uint32_t NodeSize();

    uint32_t SendToClosestNode(std::shared_ptr<MockMessage> message);
    uint32_t BroadcastMockMessage(std::shared_ptr<MockMessage> message);

  private:
    MockNodeInfoPtr host_node_info_{nullptr};
    mutable std::mutex nodes_map_mutex_;
    // store neighbors
    std::map<std::string, MockNodeInfoPtr> nodes_map_;
    std::atomic<uint32_t> in_nodes_count_;
    std::atomic<uint32_t> out_nodes_count_;
    // own routing_strategy, build own spt
    std::shared_ptr<RoutingStrategy> routing_strategy_;
    std::weak_ptr<CubeP2pNetwork> cube_p2p_;
};

using MockCubemliaTablePtr = std::shared_ptr<MockCubemliaTable>;

class CubeP2pNetwork : public std::enable_shared_from_this<CubeP2pNetwork> {
  public:
    CubeP2pNetwork(uint32_t nodes_size) : nodes_size_(nodes_size) {
        // nid_prefix_ = HexEncode(RandomString(17));
        nid_prefix_ = HexEncode(RandomString(1));
        p2p_stat_ = std::make_shared<P2pNodeStat>();
        // not including self
        p2p_stat_->total_nodes_size_ = nodes_size_ - 1;
    }

    bool Start();

    // test from src_index(such as 0) to all other nodes reachable or not?
    void TryCheckRoute();

    uint32_t UnicastMockMessage(std::shared_ptr<MockMessage> message);
    uint32_t BroadcastMockMessage(std::shared_ptr<MockMessage> message);

    MockCubemliaTablePtr GetCubemliaTable(const std::string& nid);

    // construct RoutingStategy of each node
    void UpdateRoutePath();

    std::string GenerateNid(uint32_t index);

    // using rules of in_degree and  out_degree to build nodes_size network
    void BuildP2pNetwork();
    void TrySendMessages();

    // collect message status using class P2pNodeStat
    void StatMessage(std::shared_ptr<MockMessage> message);

    struct P2pNodeStat {
      public:
        P2pNodeStat() {}

      public:
        void UpdateDropRateQueue(const uint64_t& timestamp, bool send) {
            std::unique_lock<std::mutex> lock(mutex_);
            // Using 30 seconds as a cycle
            auto belong_timestamp = uint64_t(timestamp / 30000) * 30000;
            auto size = drop_rate_q_.size();
            if (size > 0) {
                if (drop_rate_q_[size - 1].belong_timestamp_ == belong_timestamp) {
                    drop_rate_q_[size - 1].Update(send);
                    return;
                }
            }
            //  drop_rate_q_[size-1].belong_timestamp_ < belong_timestamp
            cubenet::DropRateItem drop_rate_item{timestamp, send};
            drop_rate_q_.push_back(drop_rate_item);

            while (drop_rate_q_.size() > keep_max_) {
                drop_rate_q_.pop_front();
            }
        }

        void UpdateOwdQueue(const uint64_t& timestamp, const uint64_t& owd_ms) {
            std::unique_lock<std::mutex> lock(mutex_);
            cubenet::OwdItem owd_item{timestamp, owd_ms};
            owd_q_.push_back(owd_item);
            while (owd_q_.size() > keep_max_) {
                owd_q_.pop_front();
            }
        }

        void AddBroadcastStat(uint32_t msg_id, uint32_t total_size) {
            std::unique_lock<std::mutex> lock(mutex_);
            cubenet::BroadcastItem bc_item;
            bc_item.msg_id_ = msg_id;
            bc_item.total_size_ = total_size;

            broadcast_msg_list_[msg_id] = bc_item;
        }

        void UpdateBroadcastStat(uint32_t msg_id, uint32_t owd) {
            std::unique_lock<std::mutex> lock(mutex_);
            auto ifind = broadcast_msg_list_.find(msg_id);
            if (ifind == broadcast_msg_list_.end()) {
                std::cout << "UpdateBroadcastStat failed, not found msg_id:" << msg_id << std::endl;
                return;
            }
            ifind->second.Update(owd);
        }

        void PrintStat() {
            std::cout << "\nbegin ######################################" << std::endl;
            std::cout << "p2p_node.index      = " << index_ << std::endl;
            std::cout << "p2p_node.send_fail  = " << send_fail_ << std::endl;
            std::cout << "p2p_node.send_count = " << send_count_ << std::endl;
            std::cout << "p2p_node.recv_count = " << recv_count_ << std::endl;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                int size = owd_q_.size();
                uint32_t n = std::min(size, 5);
                for (int i = n - 1; i >= 0; --i) {
                    auto& owd_item = owd_q_[size - 1 - i];
                    std::cout << "time:" << owd_item.timestamp_ << " owd:" << owd_item.owd_ms_ << "  ";
                }
                std::cout << std::endl;
            }

            {
                std::unique_lock<std::mutex> lock(mutex_);
                int size = drop_rate_q_.size();
                uint32_t n = std::min(size, 5);
                for (int i = n - 1; i >= 0; --i) {
                    auto& drop_rate_item = drop_rate_q_[size - 1 - i];
                    std::cout << "time:" << drop_rate_item.belong_timestamp_ << " send:" << drop_rate_item.send_count_
                              << " recv:" << drop_rate_item.recv_count_ << " drop_rate:" << drop_rate_item.drop_rate_
                              << "  ";
                }
                std::cout << std::endl;
            }

            {
                std::unique_lock<std::mutex> lock(mutex_);
                int size = broadcast_msg_list_.size();
                int begin = size - 10;
                begin = begin > 0 ? begin : 0;
                auto it = broadcast_msg_list_.begin();
                std::advance(it, begin);
                for (; it != broadcast_msg_list_.end(); ++it) {
                    it->second.PrintStat();
                }
            }

            std::cout << "end   ######################################\n" << std::endl;
        }

      public:
        uint32_t index_;
        std::string nid_;
        std::string xid_;
        uint32_t total_nodes_size_{0};
        std::atomic<uint32_t> send_fail_{0};
        std::atomic<uint32_t> send_count_{0};
        std::atomic<uint32_t> recv_count_{0};

      private:
        std::mutex mutex_;
        // Keep recent 3600 records
        uint32_t keep_max_{3600};
        // oneway-delay: one-way latency
        std::deque<cubenet::OwdItem> owd_q_;
        std::deque<cubenet::DropRateItem> drop_rate_q_;
        std::map<uint32_t, cubenet::BroadcastItem> broadcast_msg_list_;
    };

    using P2pNodeStatPtr = std::shared_ptr<P2pNodeStat>;

  public:
    P2pNodeStatPtr p2p_stat_;

  private:
    // nid_prefix + number as xid
    std::string nid_prefix_;
    uint32_t nodes_size_{100};
    std::mutex nets_mutex_;
    // store all networks
    std::map<std::string, MockCubemliaTablePtr> nets_;
};

uint32_t MockCubemliaTable::GetAvailableInNodesCount() {
    return MOCK_MAX_IN_DEGREE_NODES - in_nodes_count_.load();
}

uint32_t MockCubemliaTable::GetAvailableOutNodesCount() {
    return MOCK_MAX_OUT_DEGREE_NODES - out_nodes_count_.load();
}

bool MockCubemliaTable::AddNode(MockNodeInfoPtr node_info, InOutDegree degree) {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    if (degree == kInvalidDegree) {
        return false;
    } else if (degree == kInDegree) {
        if (in_nodes_count_.load() >= MOCK_MAX_IN_DEGREE_NODES) {
            return false;
        }
    } else {  // kOutDegree
        if (out_nodes_count_.load() >= MOCK_MAX_OUT_DEGREE_NODES) {
            return false;
        }
    }

    if (node_info->xid_ == host_node_info_->xid_) {
        return false;
    }

    auto ifind = nodes_map_.find(node_info->xid_);
    if (ifind != nodes_map_.end()) {
        return false;
    }

    node_info->degree_ = degree;
    nodes_map_[node_info->xid_] = node_info;
    if (degree == kInDegree) {
        in_nodes_count_++;
    } else {
        out_nodes_count_++;
    }

    /*
    std::cout << "host:" << OutSubstr(host_node_info_->xid_)
              << " AddNode:" << OutSubstr(node_info->xid_) << " in_degree:" << in_nodes_count_
              << " out_degree:" << out_nodes_count_ << std::endl;
    */

    return true;
}

const MockNodeInfoPtr& MockCubemliaTable::GetHostNodeInfo() const {
    return host_node_info_;
}

std::shared_ptr<RoutingStrategy> MockCubemliaTable::GetRoutingStrategy() {
    return routing_strategy_;
}

const std::map<std::string, MockNodeInfoPtr>& MockCubemliaTable::GetAllNeighbor() const {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    return nodes_map_;
}

uint32_t MockCubemliaTable::NodeSize() {
    std::unique_lock<std::mutex> lock(nodes_map_mutex_);
    return nodes_map_.size();
}

uint32_t MockCubemliaTable::SendToClosestNode(std::shared_ptr<MockMessage> message) {
    auto& src = message->src_;
    auto& dest = message->dest_;
    if (message->hop_num_ > MOCK_MAX_HOP_NUM) {
        std::cout << "error: sendmessage from src:" << OutSubstr(src) << " to dest:" << OutSubstr(dest)
                  << " failed, hop_num:" << message->hop_num_ << std::endl;
        return kSendError;
    }

    if (src == host_node_info_->xid_) {
        message->hop_num_ = 0;
    } else {
        message->hop_num_ = message->hop_num_ + 1;
    }
    message->real_route_path_.push_back(host_node_info_->xid_);

    if (src == dest) {
        std::cout << "error: abort sendmessage, src equal dest:" << OutSubstr(src) << std::endl;
        return kSendError;
    }

    if (dest == host_node_info_->xid_) {
        // judge real route path is math default route path or not?
        auto src_cubemlia_table = cube_p2p_.lock()->GetCubemliaTable(src);
        auto default_route_path = src_cubemlia_table->GetRoutingStrategy()->QueryWholeRoutePath(dest);
        if (message->real_route_path_ == default_route_path) {
            std::cout << "host:" << OutSubstr(host_node_info_->xid_) << " recv p2p message from src:" << OutSubstr(src)
                      << " route_path:ok hop_num:" << message->hop_num_ << std::endl;
        } else {
            std::cout << "error: host:" << OutSubstr(host_node_info_->xid_)
                      << " recv p2p message from src:" << OutSubstr(src)
                      << " route_path:error hop_num:" << message->hop_num_ << " ";

            // print whole path
            for (uint32_t i = 0; i < message->real_route_path_.size(); ++i) {
                auto& vertex = message->real_route_path_[i];
                if (i == (message->real_route_path_.size() - 1)) {
                    std::cout << OutSubstr(vertex);
                } else {
                    std::cout << OutSubstr(vertex) << " -> ";
                }
            }
            std::cout << std::endl;
        }

        return kRecvOk;
    }

    auto shortest_path = routing_strategy_->QueryWholeRoutePath(dest);
    if (shortest_path.empty() || (shortest_path.size() == 1)) {
        std::cout << "error: send message from src:" << OutSubstr(src) << " to dest:" << OutSubstr(dest) << " failed"
                  << std::endl;
        return kSendError;
    }

    if (message->hop_num_ == 0) {
        std::cout << "from:" << OutSubstr(src) << " to:" << OutSubstr(dest)
                  << " default shortest_path size:" << shortest_path.size() << " ";
        // print whole path
        for (uint32_t i = 0; i < shortest_path.size(); ++i) {
            auto& vertex = shortest_path[i];
            if (i == (shortest_path.size() - 1)) {
                std::cout << OutSubstr(vertex);
            } else {
                std::cout << OutSubstr(vertex) << " -> ";
            }
        }
        std::cout << std::endl;
    }

    // [src, path1, path2, path3..., dest]
    auto next_node = shortest_path[1];
    auto next_cubemlia_table = cube_p2p_.lock()->GetCubemliaTable(next_node);
    if (!next_cubemlia_table) {
        return kSendError;
    }

    return next_cubemlia_table->SendToClosestNode(message);
}

uint32_t MockCubemliaTable::BroadcastMockMessage(std::shared_ptr<MockMessage> message) {
    if (!message->gossip_) {
        std::cout << "error: stop broadcast, not broadcast message" << std::endl;
        return kSendError;
    }
    auto& src = message->src_;
    auto& dest_node_list = message->dest_node_list_;

    if (message->hop_num_ > MOCK_MAX_HOP_NUM) {
        std::cout << "error: broadcast message from src:" << OutSubstr(src)
                  << " in host:" << OutSubstr(host_node_info_->xid_) << " failed, hop_num:" << message->hop_num_
                  << std::endl;
        return kSendError;
    }

    if (src == host_node_info_->xid_) {
        message->hop_num_ = 0;
    } else {
        message->hop_num_ = message->hop_num_ + 1;
    }
    message->real_route_path_.push_back(host_node_info_->xid_);

    bool is_target = false;
    if (src != host_node_info_->xid_) {
        // judge recv and call callback
        if (dest_node_list.empty()) {
            is_target = true;
        } else {
            auto ifind = std::find(dest_node_list.begin(), dest_node_list.end(), host_node_info_->xid_);
            if (ifind != dest_node_list.end()) {
                is_target = true;
            }
        }

        if (is_target) {
            // judge real route path is math default route path or not?
            auto src_cubemlia_table = cube_p2p_.lock()->GetCubemliaTable(src);
            // dest is host
            auto default_route_path =
                src_cubemlia_table->GetRoutingStrategy()->QueryWholeRoutePath(host_node_info_->xid_);
            if (message->real_route_path_ == default_route_path) {
                // recv, ignore filter
                std::cout << "host:" << OutSubstr(host_node_info_->xid_)
                          << " recv broadcast message from src:" << OutSubstr(src)
                          << " route_path:ok hop_num:" << message->hop_num_ << std::endl;
                cube_p2p_.lock()->p2p_stat_->UpdateBroadcastStat(message->msg_id_, 0);
            } else {
                std::cout << "error: host:" << OutSubstr(host_node_info_->xid_)
                          << " recv broadcast message from src:" << OutSubstr(src)
                          << " route_path:error hop_num:" << message->hop_num_ << " ";

                // print whole path
                for (uint32_t i = 0; i < message->real_route_path_.size(); ++i) {
                    auto& vertex = message->real_route_path_[i];
                    if (i == (message->real_route_path_.size() - 1)) {
                        std::cout << OutSubstr(vertex);
                    } else {
                        std::cout << OutSubstr(vertex) << " -> ";
                    }
                }
                std::cout << std::endl;
                cube_p2p_.lock()->p2p_stat_->UpdateBroadcastStat(message->msg_id_, 0);
            }
        }  // end if (is_target)
    }

    // continue relay
    auto tree_branch_result = routing_strategy_->QueryTreeBranch({dest_node_list.begin(), dest_node_list.end()});
    auto now_hop_num = message->hop_num_;
    auto now_real_route_path = message->real_route_path_;
    for (auto& branch_item : tree_branch_result) {
        auto& next_node = branch_item.first;
        auto& sub_leaf_nodes = branch_item.second;
        if (next_node.empty()) {
            for (const auto& leaf : sub_leaf_nodes) {
                std::cout << "error: ignore target nodes:" << OutSubstr(leaf) << std::endl;
            }
            continue;
        }

        // make message
        message->dest_node_list_ = sub_leaf_nodes;
        // using hop_num befor branch
        message->hop_num_ = now_hop_num;
        // using real_route_path befor branch
        message->real_route_path_ = now_real_route_path;
        auto next_cubemlia_table = cube_p2p_.lock()->GetCubemliaTable(next_node);
        std::cout << "host:" << OutSubstr(host_node_info_->xid_) << " send branch next_node:" << OutSubstr(next_node)
                  << " sub_leaf_nodes size:" << sub_leaf_nodes.size() << " list:";
        for (const auto& sub_leaf_node : sub_leaf_nodes) {
            std::cout << OutSubstr(sub_leaf_node) << " ";
        }
        std::cout << std::endl;
        next_cubemlia_table->BroadcastMockMessage(message);
    }

    return kSendOk;
}

// test from 0 to all other nodes reachable or not?
void CubeP2pNetwork::TryCheckRoute() {
    // uint32_t src_index = 0;
    uint32_t src_index = nodes_size_ - 1;
    MockCubemliaTablePtr cubemlia_table_1 = nullptr;
    auto host = GenerateNid(src_index);
    {
        std::unique_lock<std::mutex> lock(nets_mutex_);
        // the index 0 node, make sure exist
        cubemlia_table_1 = nets_[host];
    }
    auto routing_strategy_1 = cubemlia_table_1->GetRoutingStrategy();

    bool status = routing_strategy_1->CheckAllNodesReachable();
    std::cout << "host:" << host << " CheckAllNodesReachable status:" << status << std::endl;

    std::cout << std::endl << "shortest path from host:" << host << std::endl;
    for (uint32_t i = 0; i < nodes_size_; ++i) {
        if (i == src_index) {
            continue;
        }
        auto to = GenerateNid(i);
        std::vector<std::string> shortest_path = routing_strategy_1->QueryWholeRoutePath(to);
        std::cout << "from:" << OutSubstr(host) << " to:" << OutSubstr(to)
                  << " shortest_path size:" << shortest_path.size() << " ";
        for (uint32_t i = 0; i < shortest_path.size(); ++i) {
            auto& vertex = shortest_path[i];
            if (i == (shortest_path.size() - 1)) {
                std::cout << OutSubstr(vertex);
            } else {
                std::cout << OutSubstr(vertex) << " -> ";
            }
        }
        std::cout << std::endl;
    }
}

void CubeP2pNetwork::TrySendMessages() {
    uint32_t fail_num = 0;
    // uint32_t src_index = RandomUint32() % nodes_size_;
    uint32_t src_index = nodes_size_ - 1;
    for (uint32_t i = 0; i < nodes_size_; ++i) {
        if (i == src_index) {
            continue;
        }
        auto message = std::make_shared<MockMessage>(GenerateNid(src_index), GenerateNid(i));
        if (kRecvOk != UnicastMockMessage(message)) {
            ++fail_num;
        }
    }
    std::cout << "send " << nodes_size_ - 1 << " messages, fail:" << fail_num << std::endl;

    // try send broadcast message
    auto gossip_message = std::make_shared<MockMessage>(GenerateNid(src_index));
    std::set<std::string> dest_node_list;
    uint32_t target_size = nodes_size_ / 2;
    while (true) {
        uint32_t dest_index = RandomUint32() % nodes_size_;
        if (dest_index != src_index) {
            dest_node_list.insert(GenerateNid(dest_index));
        }

        if (dest_node_list.size() > target_size) {
            break;
        }
    }
    gossip_message->dest_node_list_ = {dest_node_list.begin(), dest_node_list.end()};
    BroadcastMockMessage(gossip_message);
    p2p_stat_->PrintStat();
}

uint32_t CubeP2pNetwork::UnicastMockMessage(std::shared_ptr<MockMessage> message) {
    auto& src = message->src_;
    auto& dest = message->dest_;
    std::cout << std::endl
              << "unicast message from src:" << OutSubstr(src) << " to dest:" << OutSubstr(dest) << std::endl;

    auto src_cubemlia_table = GetCubemliaTable(src);
    return src_cubemlia_table->SendToClosestNode(message);
}

uint32_t CubeP2pNetwork::BroadcastMockMessage(std::shared_ptr<MockMessage> message) {
    if (!message->gossip_) {
        std::cout << "stop broadcast, not broadcast message" << std::endl;
        return kSendError;
    }

    auto& src = message->src_;
    auto& dest_node_list = message->dest_node_list_;
    if (dest_node_list.size() == 0) {
        std::cout << std::endl << "broadcast message from src:" << OutSubstr(src) << std::endl;
    } else {
        std::cout << std::endl
                  << "multicast message from src:" << OutSubstr(src) << " to dest_node_size:" << dest_node_list.size()
                  << std::endl;
        for (const auto dest : dest_node_list) {
            std::cout << "dest:" << OutSubstr(dest) << std::endl;
        }
    }

    // add to stat
    p2p_stat_->AddBroadcastStat(message->msg_id_, dest_node_list.size());
    auto src_cubemlia_table = GetCubemliaTable(src);
    return src_cubemlia_table->BroadcastMockMessage(message);
}

MockCubemliaTablePtr CubeP2pNetwork::GetCubemliaTable(const std::string& nid) {
    std::unique_lock<std::mutex> lock(nets_mutex_);
    /*
    auto ifind = nets_.find(nid);
    if (ifind == nets_.end()) {
        std::cout << "GetCubemliaTable failed of nid:" << OutSubstr(nid) << std::endl;
        return nullptr;
    }
    return ifind->second;
    */

    // make sure exist, for fast speed
    return nets_[nid];
}

void CubeP2pNetwork::UpdateRoutePath() {
    std::cout << "now will update route path, please wait..." << std::endl;
    std::unique_lock<std::mutex> lock(nets_mutex_);
    // the index 0 node, make sure exist
    auto& cubemlia_table_1 = nets_[GenerateNid(0)];
    auto routing_strategy_1 = cubemlia_table_1->GetRoutingStrategy();

    for (const auto& item : nets_) {
        const auto& cubemlia_table = item.second;
        const auto& host_node_info = cubemlia_table->GetHostNodeInfo();
        const auto& nodes_map = cubemlia_table->GetAllNeighbor();
        for (const auto& item2 : nodes_map) {
            uint32_t weight = 1;
            // auto weight = RandomUint32() % 10 + 1;
            routing_strategy_1->AddNode({host_node_info->xid_, item2.second->xid_, weight});
        }
    }
    routing_strategy_1->RecalculateRouting();
    // using the same dijkstra_table to all other nodes
    auto dt = routing_strategy_1->CopyDijkstraTable();
    auto dijkstra_table_1 = std::make_shared<cubenet::DijkstraTableMap>(std::move(dt));
    std::cout << "update route path for node:" << OutSubstr(GenerateNid(0)) << " finished" << std::endl;

    for (const auto& item : nets_) {
        const auto& cubemlia_table = item.second;
        const auto& host_node_info = cubemlia_table->GetHostNodeInfo();
        if (host_node_info->xid_ == GenerateNid(0)) {
            continue;
        }
        bool replace_force = true;
        cubemlia_table->GetRoutingStrategy()->UpdateDijkstraTable(dijkstra_table_1, replace_force);
        cubemlia_table->GetRoutingStrategy()->RecalculateRouting();
        std::cout << "update route path for node:" << OutSubstr(host_node_info->xid_) << " finished" << std::endl;
    }
}

std::string CubeP2pNetwork::GenerateNid(uint32_t index) {
    // [34bytes hex] + [6 bytes string number]
    auto index_str = std::to_string(index);
    if (index_str.size() > 6) {
        std::cout << "index:" << index << " too big, max 999999" << std::endl;
        abort();
    }

    auto zero_num = 6 - index_str.size();
    if (zero_num > 0) {
        index_str = std::string(zero_num, '0') + index_str;
    }

    auto nid = nid_prefix_ + index_str;
    return nid;
}

void CubeP2pNetwork::BuildP2pNetwork() {
    {
        std::unique_lock<std::mutex> lock(nets_mutex_);
        auto self(shared_from_this());
        for (uint32_t index = 0; index < nodes_size_; ++index) {
            auto nid = GenerateNid(index);
            auto mock_cubemia_table = std::make_shared<MockCubemliaTable>(nid, self);
            nets_[nid] = mock_cubemia_table;
        }
    }

    std::set<uint32_t> stable_nodes;
    while (true) {
        auto random_num = RandomUint32() % nodes_size_;
        auto host_nid = GenerateNid(random_num);
        // auto host_cubemlia_table = nets_[host_nid];
        auto host_cubemlia_table = nets_.at(host_nid);

        bool is_in_neighbor_stable = false;
        auto host_av_in = host_cubemlia_table->GetAvailableInNodesCount();

        if (host_av_in > 0) {
            bool found = false;
            // for (auto& item : nets_) {
            for (uint32_t index = 0; index < nodes_size_; ++index) {
                auto nid = GenerateNid(index);
                // auto& dest_cubemlia_table = nets_[nid];
                auto& dest_cubemlia_table = nets_.at(nid);
                auto dest_av_out = dest_cubemlia_table->GetAvailableOutNodesCount();
                /*
                std::cout << "random host:" << OutSubstr(host_nid)
                          << " available in_degree:" << host_av_in
                          << " dest:" << OutSubstr(dest_cubemlia_table->GetHostNodeInfo()->xid_)
                          << " avaiblable out_degree:" << dest_av_out << std::endl;
                */
                if (dest_av_out > 0) {
                    // match [host->dest]
                    bool addret1 = host_cubemlia_table->AddNode(dest_cubemlia_table->GetHostNodeInfo(), kInDegree);
                    bool addret2 = dest_cubemlia_table->AddNode(host_cubemlia_table->GetHostNodeInfo(), kOutDegree);
                    if (addret1 && addret2) {
                        found = true;
                        break;  // break for (auto& item : nets_)
                    }
                }
            }
            if (!found) {
                // although host_av_in is available, but can not find any out-degree, so host
                // in_degree is stable
                is_in_neighbor_stable = true;
            }

        } else {
            // host_av_in is not available, so host in_degree is stable
            is_in_neighbor_stable = true;
        }

        bool is_out_neighbor_stable = false;
        auto host_av_out = host_cubemlia_table->GetAvailableOutNodesCount();
        if (host_av_out > 0) {
            bool found = false;
            for (auto& item : nets_) {
                auto& dest_cubemlia_table = item.second;
                auto dest_av_in = dest_cubemlia_table->GetAvailableInNodesCount();
                /*
                std::cout << "random host:" << OutSubstr(host_nid)
                          << " available out_degree:" << host_av_out
                          << " dest:" << OutSubstr(dest_cubemlia_table->GetHostNodeInfo()->xid_)
                          << " avaiblable in_degree:" << dest_av_in << std::endl;
                */
                if (dest_av_in > 0) {
                    // match [host->dest]
                    auto addret1 = host_cubemlia_table->AddNode(dest_cubemlia_table->GetHostNodeInfo(), kOutDegree);
                    auto addret2 = dest_cubemlia_table->AddNode(host_cubemlia_table->GetHostNodeInfo(), kInDegree);
                    if (addret1 && addret2) {
                        found = true;
                        break;  // break for (auto& item : nets_)
                    }
                }
            }
            if (!found) {
                // although host_av_out is available, but can not find any in-degree, so host
                // out_degree is stable
                is_out_neighbor_stable = true;
            }
        } else {
            is_out_neighbor_stable = true;
        }

        if (is_in_neighbor_stable && is_out_neighbor_stable) {
            auto result = stable_nodes.insert(random_num);
            if (result.second) {
                // insert ok
                std::cout << "cubemlia_table host:" << OutSubstr(host_nid)
                          << " is stable, neighbors:" << host_cubemlia_table->NodeSize() << std::endl;
            }
        }
        if (stable_nodes.size() == nodes_size_) {
            std::cout << "all cubemlia_table is stable, size:" << nodes_size_ << std::endl;
            // break while (true)
            break;
        }

    }  // end while (true)

    return;
}

bool CubeP2pNetwork::Start() {
    BuildP2pNetwork();
    UpdateRoutePath();
    TryCheckRoute();
    TrySendMessages();
    std::cout << "enter someting to continue..." << std::endl;
    getchar();
    TrySendMessages();

    getchar();
    return true;
}

}  // end namespace cubenet

int main(int argc, char* argv[]) {
    auto nodes_size = 100;
    if (argc > 1) {
        nodes_size = atoi(argv[1]);
    }
    auto p2p = std::make_shared<cubenet::CubeP2pNetwork>(nodes_size);
    p2p->Start();
    return 0;
}