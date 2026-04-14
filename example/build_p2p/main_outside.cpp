// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <memory>
#include <thread>

#include "include/cubenet/p2p_network/p2p_network.h"

enum TestMessageType {
    kPing = cubenet::MessageType::kApplicationMsgBegin + 1,
    kPong,
};

void HandleTestMessage(std::shared_ptr<cubenet::P2pNetwork> p2p_net,
                       const cubenet::KadKeyPrefix& kadkey_prefix, const bytes& node_id,
                       std::shared_ptr<bytes> raw_data, uint32_t raw_data_type) {
    if (raw_data_type == kPing) {
        // echo back
        p2p_net->SendMessage(kadkey_prefix, node_id, raw_data, TestMessageType::kPong);
        return;
    }

    // kPong is back
    std::string node_id_str{node_id.begin(), node_id.end()};
    std::cout << "\nHandleTestMessage size:" << raw_data->size() << " msg type:" << raw_data_type
              << " from:" << node_id_str << std::endl;
    std::string data{raw_data->begin(), raw_data->end()};
    std::cout << "recv msg:" << data << std::endl;
}

std::shared_ptr<cubenet::P2pNetwork> RunP2p(const std::string& config_path) {
    auto p2p_net = std::make_shared<cubenet::P2pNetwork>();
    p2p_net->RegisterMessageHandler(
        TestMessageType::kPing,
        std::bind(HandleTestMessage, p2p_net, std::placeholders::_1, std::placeholders::_2,
                  std::placeholders::_3, std::placeholders::_4));
    p2p_net->RegisterMessageHandler(
        TestMessageType::kPong,
        std::bind(HandleTestMessage, p2p_net, std::placeholders::_1, std::placeholders::_2,
                  std::placeholders::_3, std::placeholders::_4));
    if (!p2p_net->Initialize(config_path)) {
        std::cout << "p2p_net init failed" << std::endl;
        return nullptr;
    }
    if (!p2p_net->Startup()) {
        std::cout << "p2p_net start failed" << std::endl;
        return nullptr;
    }

    std::vector<cubenet::NodeDetail> add_nodes;
    std::vector<cubenet::NodeDetail> remove_nodes;

    cubenet::NodeDetail n0;
    n0.ep_.ip_ = "127.0.0.1";
    n0.ep_.port_ = 18230;
    n0.node_id_ = "test_account_addr_0";
    n0.pub_key_ = R"()";

    cubenet::NodeDetail n1;
    n1.ep_.ip_ = "127.0.0.1";
    n1.ep_.port_ = 18231;
    n1.node_id_ = "test_account_addr_1";
    n1.pub_key_ = R"()";

    add_nodes.push_back(n0);
    add_nodes.push_back(n1);
    p2p_net->UpdateNodeList(add_nodes, remove_nodes);

    return p2p_net;
}

void SendMessage(std::shared_ptr<cubenet::P2pNetwork> p2p_net, const std::string& host_addr,
                 const std::string& dest_addr) {
    cubenet::KadKeyPrefix kad_key_prefix;

    while (true) {
        std::string msg = "message from:" + host_addr + " to:" + dest_addr;
        auto msg_bytes = std::make_shared<bytes>(msg.begin(), msg.end());
        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};
        auto status =
            p2p_net->SendMessage(kad_prefix, dest_addr_bytes, msg_bytes, TestMessageType::kPing);
        std::cout << "send message status:" << status << std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(3000));
    }
}

void BroadcastMessage(std::shared_ptr<cubenet::P2pNetwork> p2p_net) {
    while (true) {
        std::string msg = "this is broadcast message";
        auto msg_bytes = std::make_shared<bytes>(msg.begin(), msg.end());
        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        auto status = p2p_net->BroadcastMessage(kad_prefix, msg_bytes, TestMessageType::kPing);
        std::cout << "broadcast message status:" << status << std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(5000));
    }
}

void Run(const std::string& config_path, const std::string& host_addr, const std::string& dest_addr,
         uint32_t sendmode) {
    auto p2p_net = RunP2p(config_path);
    if (!p2p_net) {
        return;
    }

    if (sendmode == 1) {
        BroadcastMessage(p2p_net);
    } else if (sendmode == 2) {
        SendMessage(p2p_net, host_addr, dest_addr);
    } else {
        // do nothing, just sleep here
        while (true) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500000));
        }
    }
}

int main(int argc, char* argv[]) {
    std::string config_path;
    std::string host_addr;
    std::string dest_addr;
    uint32_t sendmode = 0;
    if (argc == 3) {
        config_path = argv[1];
        sendmode = atoi(argv[2]);
    } else if (argc == 5) {
        config_path = argv[1];
        sendmode = atoi(argv[2]);
        host_addr = argv[3];
        dest_addr = argv[4];
    } else {
        std::cout << "usage: ./main <config_path> <sendmode {notsend:0, broadcast:1, unicast:2}> "
                     "<host_addr> <dest_addr>"
                  << std::endl;
        return -1;
    }

    std::cout << "config_path:" << config_path << std::endl;
    std::cout << "host_addr:" << host_addr << std::endl;
    std::cout << "dest_addr:" << dest_addr << std::endl;

    Run(config_path, host_addr, dest_addr, sendmode);

    return 0;
}
