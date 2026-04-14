// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/network/packet.h"

#include "include/cubenet/utils/utils.h"

namespace cubenet {

void PacketHead::FromBytes(const bytes& data, PacketHead* head) {
    size_t i = 0;
    head->total_len_ = BytesToUInt32(data.data());
    i += sizeof(head->total_len_);

    uint16_t t = data[i++];
    t <<= 8;
    t |= data[i++];
    head->version_ = t & 0xfff;
    head->compressed_ = t >> NUM_VERSION_BITS;
    head->magic1_ = data[i++];
    head->magic2_ = data[i++];

    head->cmdid_ = BytesToUInt32(data.data() + i);
    i += sizeof(head->cmdid_);
    head->seq_ = BytesToUInt32(data.data() + i);
    i += sizeof(head->seq_);
    head->func_queue_end_time_ = BytesToUInt32(data.data() + i);
    i += sizeof(head->func_queue_end_time_);
    head->send_packet_queue_end_time_ = BytesToUInt32(data.data() + i);
    i += sizeof(head->send_packet_queue_end_time_);
    head->reserved1_ = BytesToUInt32(data.data() + i);
    i += sizeof(head->reserved1_);
    head->reserved2_ = BytesToUInt32(data.data() + i);
}

void PacketHead::ToBytes(bytes* data, const PacketHead& head) {
    data->reserve(16);  // reserve for efficiency.
    UInt32ToBytes(data, head.total_len_);

    uint16_t t = head.version_ | (head.compressed_ << NUM_VERSION_BITS);
    data->push_back(t >> 8);
    data->push_back(t & 0xf);
    data->push_back(head.magic1_);
    data->push_back(head.magic2_);

    UInt32ToBytes(data, head.cmdid_);
    UInt32ToBytes(data, head.seq_);
    UInt32ToBytes(data, head.func_queue_end_time_);
    UInt32ToBytes(data, head.send_packet_queue_end_time_);
    UInt32ToBytes(data, head.reserved1_);
    UInt32ToBytes(data, head.reserved2_);
}

bool PacketHead::Verify() {
    return total_len_ > PACKET_HEAD_SIZE && magic1_ == PACKET_MAGIC1 && magic2_ == PACKET_MAGIC2;
}

}  // namespace cubenet
