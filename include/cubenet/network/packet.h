// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_NETWORK_PACKET_H_
#define CUBE_NET_NETWORK_PACKET_H_

#include <memory>

#include "include/cubenet/common/type_define.h"
#include "include/cubenet/utils/compressor.h"

namespace cubenet {

#define NUM_VERSION_BITS 12
#define NUM_COMPRESSED_BITS 4
#define PACKET_MAGIC1 0x33
#define PACKET_MAGIC2 0x77
const uint16_t kProtocolVersion = 2;


struct PacketHead {
    PacketHead() : version_(kProtocolVersion), compressed_(0) {
    }
    static void FromBytes(const bytes& data, PacketHead* head);
    static void ToBytes(bytes* data, const PacketHead& head);
    bool Verify();
    uint32_t total_len_ = 0;
    uint16_t version_ : NUM_VERSION_BITS;
    uint8_t compressed_ : NUM_COMPRESSED_BITS;
    uint8_t magic1_ = PACKET_MAGIC1;
    uint8_t magic2_ = PACKET_MAGIC2;
    uint32_t cmdid_ = 0;
    uint32_t seq_ = 0;
    uint32_t func_queue_end_time_ = 0;
    uint32_t send_packet_queue_end_time_ = 0;
    uint32_t reserved1_ = 0;
    uint32_t reserved2_ = 0;

};

#define PACKET_HEAD_SIZE (7 * sizeof(uint32_t) + sizeof(uint16_t) + 2 * sizeof(uint8_t))

struct Packet {
    uint16_t version_;
    uint32_t cmdid_;
    uint32_t seq_;
    std::shared_ptr<bytes> body_;
    uint32_t func_queue_end_time_ = 0;
    uint32_t send_packet_queue_end_time_ = 0;
    uint32_t asio_handle_end_time_ = 0;
    uint8_t compress_type_ = CompressType::UNKNOWN_TYPE;
};

}  // namespace cubenet

#endif  // CUBE_NET_NETWORK_PACKET_H_
