// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef CUBE_NET_UTILS_COMPRESSOR_H_
#define CUBE_NET_UTILS_COMPRESSOR_H_


#include <zlib.h>

#include "cubenet/common/type_define.h"
#include "snappy.h"

namespace cubenet {

const bytes MAGIC_BYTE_BEGIN = {0x77, 0x33};
const bytes MAGIC_BYTE_END = {0x77, 0x55};

enum CompressType : uint8_t {
    UNKNOWN_TYPE = 0,
    ZLIB = 1,
    SNAPPY = 2,
};

class Compressor {
public:
    Compressor() = default;
    ~Compressor() = default;

public:
    // zlib
    bool Compress(const bytes& in, bytes* out);
    bool UnCompress(const bytes& in, bytes* out, uLong dest_len, size_t max_message_size);
    bool CompressWithMetaInfo(const bytes& in, bytes* out_with_meta);
    // snappy
    bool SnappyCompress(const char* in, size_t in_len, bytes* out);
    bool SnappyUnCompress(const char* in, size_t in_len, bytes* out, size_t max_message_size);
    bool SnappyCompressWithMetaInfo(const char* in, size_t in_len, bytes* out_with_meta);

    // generate a string that compresses to approximately target_compressed_size
    // uses preset compression ratio (default 5x for repeating patterns)
    // input_size: target uncompressed size (output before compression)
    // target_compressed_size: expected size after compression
    std::string GenerateDataForTargetCompressedSize(size_t input_size, size_t target_compressed_size);

    bool CheckMetaInfo(const char* compressed_data_with_meta,
                       size_t len,
                       CompressType& t,
                       uint32_t& compressed_data_len);
};

}  // namespace cubenet

#endif  // CUBE_NET_UTILS_COMPRESSOR_H_
