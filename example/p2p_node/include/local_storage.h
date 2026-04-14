// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>


// using byte = uint8_t;
// using bytes = std::vector<byte>;

namespace rocksdb {
class DB;
class ReadOptions;
class WriteOptions;
}  // namespace rocksdb

namespace cubenet {

using byte = uint8_t;
using bytes = std::vector<byte>;

namespace local_storage {
// using KVDBBytesMap = std::map<bytes, std::pair<bytes, unsigned>>;
using KVDBVector = std::vector<bytes>;
using KVData = std::map<bytes, bytes>;
using DataPointers = std::map<bytes, std::pair<uint8_t*, uint32_t>>;
}  // namespace local_storage

enum DBKeyConstant : uint8_t {
    LATEST_STABLE = 18,
    PREFIX_STABLE_BLOCK = 19,
};

enum LOCALSTORAGE_ERROR_ENUM : uint32_t {
    LOCALSTORAGE_ERROR_OK = 0,
    LOCALSTORAGE_ERROR_NOT_OPEN,
    LOCALSTORAGE_ERROR_ALREADY_OPEN,
    LOCALSTORAGE_ERROR_READ_FAIL,
    LOCALSTORAGE_ERROR_WRITE_FAIL,
    LOCALSTORAGE_ERROR_DELETE_FAIL,
    LOCALSTORAGE_ERROR_SYNC_FAIL,
    LOCALSTORAGE_ERROR_SNAPSHOT_PATH,
    LOCALSTORAGE_ERROR_UNKNOWN,
    LOCALSTORAGE_ERROR_WRITE_BATCH_FAIL,
    LOCALSTORAGE_ERROR_DELETE_BATCH_FAIL,
    LOCALSTORAGE_ERROR_COMMIT_BATCH_FAIL,
    LOCALSTORAGE_ERROR_NOT_FOUND
};

class LocalStorage {
  public:
    LocalStorage();
    virtual ~LocalStorage();

    bool Configure(const std::string& path,
                   bool enable_compaction = true,
                   int max_write_buffer_number = 5,
                   size_t write_buffer_size = 256 * 1024 * 1024,
                   int max_open_files = 2048,
                   uint64_t target_file_size_base = 256 * 1024 * 1024);

    void Close();

    bool OpenDB(rocksdb::DB** db_ptr,
                const std::string& path,
                bool enable_compaction,
                int max_write_buffer_number,
                size_t write_buffer_size,
                int max_open_files,
                uint64_t target_file_size_base);

    virtual uint32_t Get(const bytes& key, bytes& value);

    virtual uint32_t Set(const local_storage::KVData& data);

    // [start, end]
    virtual uint32_t GetRange(const bytes& begin_key,
                              const bytes& end_key,
                              local_storage::KVDBVector& vals);

    // [start, end)
    virtual uint32_t GetRange(const bytes& begin_key,
                              const bytes& end_key,
                              local_storage::KVData& data);

    // [begin, end)
    virtual uint32_t GetRange(const bytes& begin_key,
                              const bytes& end_key,
                              local_storage::DataPointers& data);

    // delete keys in the range [begin, end)
    virtual uint32_t DeleteRange(const bytes& begin_key, const bytes& end_key);

    virtual uint32_t Delete(const local_storage::KVDBVector& keys);

  private:
    rocksdb::DB* db_{nullptr};
    rocksdb::ReadOptions* read_options_;
    rocksdb::WriteOptions* write_options_;
};
}  // namespace cubenet
