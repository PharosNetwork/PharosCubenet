// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/compressor.h"
#include "include/cubenet/log/logging.h"

namespace cubenet {

// zlib compress
bool Compressor::Compress(const bytes& in, bytes* out) {
    uLongf dest_len = compressBound(in.size());
    out->resize(dest_len);

    int r = compress(const_cast<Bytef*>(reinterpret_cast<const Bytef*>(out->data())), &dest_len,
                     const_cast<Bytef*>(reinterpret_cast<const Bytef*>(in.data())), in.size());  // NOLINT
    if (r != Z_OK) {
        return false;
    } else {
        out->resize(dest_len);
        return true;
    }
}

bool Compressor::CompressWithMetaInfo(const bytes& in, bytes* out) {
    uLongf dest_len = compressBound(in.size());
    // 2 Byte: magic num1
    // 1 Byte: compress type
    // max_compressed_length Byte: compressed data size
    // 2 Byte: magic num2
    out->resize(dest_len + 5);
    out->at(0) = MAGIC_BYTE_BEGIN[0];
    out->at(1) = MAGIC_BYTE_BEGIN[1];
    out->at(2) = static_cast<uint8_t>(CompressType::ZLIB);

    int r = compress(reinterpret_cast<Bytef*>(out->data() + 3), &dest_len, reinterpret_cast<const Bytef*>(in.data()),
                     in.size());
    if (r != Z_OK) {
        return false;
    } else {
        out->resize(dest_len + 5);
        out->at(dest_len + 3) = MAGIC_BYTE_END[0];
        out->at(dest_len + 4) = MAGIC_BYTE_END[1];
        return true;
    }
}

// zlib uncompress with max_message_size parameter to prevent compression bomb attack
bool Compressor::UnCompress(const bytes& in, bytes* out, uLong dest_len, size_t max_message_size) {
    // prevent compression bomb attack: decompressed size cannot exceed max_message_size
    if (static_cast<size_t>(dest_len) > max_message_size) {
        CUBE_LOG_ERROR("zlib decompress size exceeds limit: %u > %zu",
               static_cast<uint32_t>(dest_len), max_message_size);
        return false;
    }

    out->resize(dest_len);
    uLong len = dest_len;
    int r = uncompress(const_cast<Bytef*>(reinterpret_cast<const Bytef*>(out->data())), &len,
                       const_cast<Bytef*>(reinterpret_cast<const Bytef*>(in.data())), in.size());  // NOLINT
    if (r != Z_OK) {
        return false;
    } else {
        out->resize(len);
        return true;
    }
}

// snappy compress
bool Compressor::SnappyCompress(const char* in, size_t in_len, bytes* out) {
    auto max_compressed_length = snappy::MaxCompressedLength(in_len);
    out->resize(max_compressed_length);
    size_t output_length = 0;
    snappy::RawCompress(in, in_len, reinterpret_cast<char*>(out->data()), &output_length);
    if (output_length > 0 && output_length <= max_compressed_length) {
        out->resize(output_length);
        return true;
    } else {
        return false;
    }
}

// snappy uncompress with max_message_size parameter to prevent compression bomb attack
bool Compressor::SnappyUnCompress(const char* in, size_t in_len, bytes* out, size_t max_message_size) {
    // prevent compression bomb attack
    size_t uncompressed_length = 0;
    if (!snappy::GetUncompressedLength(in, in_len, &uncompressed_length)) {
        return false;
    }

    // decompressed size cannot exceed max_message_size
    if (uncompressed_length > max_message_size) {
        CUBE_LOG_ERROR("Snappy decompress size exceeds limit: %zu > %zu",
               uncompressed_length, max_message_size);
        return false;
    }

    out->resize(uncompressed_length);
    return snappy::RawUncompress(in, in_len, reinterpret_cast<char*>(out->data()));
}

bool Compressor::SnappyCompressWithMetaInfo(const char* in, size_t in_len, bytes* out) {
    auto max_compressed_length = snappy::MaxCompressedLength(in_len);
    // 2 Byte: magic num1
    // 1 Byte: compress type
    // max_compressed_length Byte: compressed data size
    // 2 Byte: magic num2
    out->resize(max_compressed_length + 5);
    out->at(0) = MAGIC_BYTE_BEGIN[0];
    out->at(1) = MAGIC_BYTE_BEGIN[1];
    out->at(2) = static_cast<uint8_t>(CompressType::SNAPPY);

    size_t output_length = 0;
    snappy::RawCompress(in, in_len, reinterpret_cast<char*>(out->data() + 3), &output_length);
    if (output_length > 0 && output_length <= max_compressed_length) {
        out->resize(output_length + 5);
        out->at(output_length + 3) = MAGIC_BYTE_END[0];
        out->at(output_length + 4) = MAGIC_BYTE_END[1];
        return true;
    } else {
        return false;
    }
}

bool Compressor::CheckMetaInfo(const char* compressed_data_with_meta,
                               size_t len,
                               CompressType& t,
                               uint32_t& compressed_data_len) {
    if (len < 6) {
        return false;
    }
    if (compressed_data_with_meta[0] == MAGIC_BYTE_BEGIN[0] && compressed_data_with_meta[1] == MAGIC_BYTE_BEGIN[1]
        && compressed_data_with_meta[len - 2] == MAGIC_BYTE_END[0]
        && compressed_data_with_meta[len - 1] == MAGIC_BYTE_END[1]) {
        t = (CompressType)compressed_data_with_meta[2];
        compressed_data_len = len - 5;
        return true;
    }
    return false;
}


// generate a string that compresses to approximately target_compressed_size
// input_size: desired uncompressed size (output before compression)
// target_compressed_size: expected size after compression
// returns a string that when compressed with snappy will be approximately target_compressed_size
std::string Compressor::GenerateDataForTargetCompressedSize(size_t input_size, size_t target_compressed_size) {
    if (input_size == 0 && target_compressed_size == 0) {
        return "";
    }

    // Use a pattern that produces stable, predictable compression ratio (~5-10x)
    // Longer period with mixed case letters, numbers, and special chars
    const std::string k_pattern = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";  // 62 chars

    // Step 1: Measure actual compression ratio with a small sample
    const size_t k_probe_size = 1024 * 10;  // 10KB sample
    std::string probe;
    probe.reserve(k_probe_size);
    size_t probe_repeats = k_probe_size / k_pattern.size();
    size_t probe_remainder = k_probe_size % k_pattern.size();
    for (size_t i = 0; i < probe_repeats; ++i) {
        probe += k_pattern;
    }
    probe += k_pattern.substr(0, probe_remainder);

    bytes probe_compressed;
    double actual_compression_ratio = 1.0;
    if (SnappyCompress(probe.data(), probe.size(), &probe_compressed)) {
        actual_compression_ratio = static_cast<double>(probe.size()) / static_cast<double>(probe_compressed.size());
    }

    // Step 2: Calculate initial input size based on measured compression ratio
    size_t trial_input_size;
    if (input_size > 0) {
        trial_input_size = input_size;
    } else if (target_compressed_size > 0) {
        trial_input_size = static_cast<size_t>(target_compressed_size * actual_compression_ratio);
    } else {
        trial_input_size = 1024;  // default
    }

    // Iteratively adjust to approach target compressed size
    const int k_max_iterations = 5;
    const double k_tolerance = 0.1;  // 10% tolerance

    std::string result;
    result.reserve(trial_input_size);

    size_t full_repeats = trial_input_size / k_pattern.size();
    size_t remainder = trial_input_size % k_pattern.size();

    for (size_t i = 0; i < full_repeats; ++i) {
        result += k_pattern;
    }
    result += k_pattern.substr(0, remainder);

    // Step 3: Fine-tune with iteration
    for (int iter = 0; iter < k_max_iterations; ++iter) {
        bytes compressed;
        if (!SnappyCompress(result.data(), result.size(), &compressed)) {
            break;
        }

        size_t actual_compressed = compressed.size();

        if (target_compressed_size == 0) {
            break;
        }

        double ratio = static_cast<double>(actual_compressed) / static_cast<double>(target_compressed_size);

        if (std::abs(ratio - 1.0) < k_tolerance) {
            break;
        }

        size_t new_input_size = 0;
        if (actual_compressed > target_compressed_size) {
            new_input_size = static_cast<size_t>(result.size() * 0.9);
        } else {
            new_input_size = static_cast<size_t>(result.size() * 1.1);
        }

        if (new_input_size < k_pattern.size()) {
            new_input_size = k_pattern.size();
        }

        if (new_input_size == result.size()) {
            break;
        }

        result.clear();
        result.reserve(new_input_size);
        full_repeats = new_input_size / k_pattern.size();
        remainder = new_input_size % k_pattern.size();
        for (size_t i = 0; i < full_repeats; ++i) {
            result += k_pattern;
        }
        result += k_pattern.substr(0, remainder);
    }

    return result;
}


}  // namespace cubenet
