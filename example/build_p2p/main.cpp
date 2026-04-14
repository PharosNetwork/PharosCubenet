// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <boost/program_options.hpp>
#include <iostream>
#include <memory>
#include <thread>

#include "include/cubenet/common/conversion.h"
#include "include/cubenet/common/struct_define.h"
#include "include/cubenet/p2p_network/p2p_network.h"
#include "include/cubenet/utils/utils.h"

namespace po = boost::program_options;
using namespace cubenet;

enum TestMessageType : uint16_t {
    kPing = cubenet::MessageType::kApplicationMsgBegin + 10,
    kPong,
};

void HandleTestMessage(std::shared_ptr<cubenet::P2pNetwork> p2p_net,
                       const cubenet::KadKeyPrefix& kadkey_prefix, const bytes& node_id,
                       std::shared_ptr<bytes> raw_data) {
    uint32_t messageType = cubenet::BytesToUInt32(raw_data->data());
    TestMessageType messageEnum = static_cast<TestMessageType>(messageType);

    if (messageEnum == kPing) {
        raw_data->erase(raw_data->begin(), raw_data->begin() + 4);

        auto msg_bytes = std::make_shared<bytes>();
        cubenet::UInt32ToBytes(msg_bytes.get(), static_cast<uint32_t>(TestMessageType::kPing));
        msg_bytes->insert(msg_bytes->end(), raw_data->begin(), raw_data->end());

        // echo back
        p2p_net->SendMessage(kadkey_prefix, node_id, raw_data);
        return;
    }

    // kPong is back
    std::cout << "\nHandleTestMessage size:" << raw_data->size() << " msg type:" << messageEnum
              << " from:" << cubenet::HexEncode(asString(node_id)) << std::endl;
    std::string data{raw_data->begin(), raw_data->end()};
    std::cout << "recv msg:" << data << std::endl;
}

std::shared_ptr<cubenet::P2pNetwork> RunP2p(const std::string& config_path) {
    auto p2p_net = std::make_shared<cubenet::P2pNetwork>();
    p2p_net->RegisterMessageHandler(std::bind(HandleTestMessage, p2p_net, std::placeholders::_1,
                                              std::placeholders::_2, std::placeholders::_3));

    if (!p2p_net->Initialize(config_path)) {
        std::cout << "p2p_net init failed" << std::endl;
        return nullptr;
    }
    if (!p2p_net->Startup()) {
        std::cout << "p2p_net start failed" << std::endl;
        return nullptr;
    }
    return p2p_net;
}

void SendMessage(std::shared_ptr<cubenet::P2pNetwork> p2p_net, const std::string& dest_addr) {
    cubenet::KadKeyPrefix kad_key_prefix;

    while (true) {
        // std::string msg = cubenet::RandomAscString(32);
        // auto msg_bytes = std::make_shared<bytes>(msg.begin(), msg.end());

        auto msg_bytes = std::make_shared<bytes>();
        cubenet::UInt32ToBytes(msg_bytes.get(), static_cast<uint32_t>(TestMessageType::kPing));
        std::string msg = cubenet::RandomAscString(32);
        auto data_bytes = std::make_shared<bytes>(msg.begin(), msg.end());
        msg_bytes->insert(msg_bytes->end(), data_bytes->begin(), data_bytes->end());

        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        bytes dest_addr_bytes{dest_addr.begin(), dest_addr.end()};
        auto status = p2p_net->SendMessage(kad_prefix, dest_addr_bytes, msg_bytes);
        std::cout << "send message status:" << status << std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(3000));
    }
}

void BroadcastMessage(std::shared_ptr<cubenet::P2pNetwork> p2p_net) {
    while (true) {
        // std::string msg = cubenet::RandomAscString(32);
        // auto msg_bytes = std::make_shared<bytes>(msg.begin(), msg.end());

        auto msg_bytes = std::make_shared<bytes>();
        cubenet::UInt32ToBytes(msg_bytes.get(), static_cast<uint32_t>(TestMessageType::kPing));
        std::string msg = cubenet::RandomAscString(32);
        auto data_bytes = std::make_shared<bytes>(msg.begin(), msg.end());
        msg_bytes->insert(msg_bytes->end(), data_bytes->begin(), data_bytes->end());

        cubenet::KadKeyPrefix kad_prefix = cubenet::DefaultKadKeyPrefix;
        auto status = p2p_net->BroadcastMessage(kad_prefix, msg_bytes);
        std::cout << "broadcast message status:" << status << std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(5000));
    }
}

void Run(const po::variables_map& vm) {
    std::string config_path = vm["conf"].as<std::string>();
    auto sendmode = vm["sendmode"].as<uint32_t>();

    auto p2p_net = RunP2p(config_path);
    if (!p2p_net) {
        return;
    }

    if (sendmode == 1) {
        BroadcastMessage(p2p_net);
    } else if (sendmode == 2) {
        std::string dest_addr = cubenet::HexDecode(vm["dest_addr"].as<std::string>());
        SendMessage(p2p_net, dest_addr);
    } else {
        // do nothing, just sleep here
        while (true) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500000));
        }
    }
}

int main(int argc, char* argv[]) {
    // Declare the supported options.
    po::options_description desc("Allowed options");
    desc.add_options()("help,h", "produce help message")(
        "conf,c", po::value<std::string>()->default_value("../conf/cubenet.conf"), "config file")(
        "version,v", "print version info")("dest_addr", po::value<std::string>(), "dest address")(
        "sendmode", po::value<uint32_t>()->default_value(0), "notsend:0, broadcast:1, unicast:2");

    po::variables_map vm;
    po::store(parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 0;
    }

    if (vm.count("version")) {
        // PrintVersion();
        std::cout << "version:0.1.0" << std::endl;
        return 0;
    }

    Run(vm);

    return 0;
}
