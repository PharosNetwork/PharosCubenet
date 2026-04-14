// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "example/p2p_node/include/local_storage.h"

#include <sys/stat.h>
#include <rocksdb/db.h>
#include <rocksdb/rate_limiter.h>

#include "include/cubenet/log/logging.h"
// #include "consensus/libraries/utils/utils.h"

namespace cubenet {

using local_storage::DataPointers;
using local_storage::KVData;
using local_storage::KVDBVector;

LocalStorage::LocalStorage() {
    read_options_ = new rocksdb::ReadOptions();
    write_options_ = new rocksdb::WriteOptions();
}

bool LocalStorage::Configure(const std::string& path,
                             bool enable_compaction,
                             int max_write_buffer_number,
                             size_t write_buffer_size,
                             int max_open_files,
                             uint64_t target_file_size_base) {
    if (!OpenDB(&db_,
                path,
                enable_compaction,
                max_write_buffer_number,
                write_buffer_size,
                max_open_files,
                target_file_size_base)) {
        CUBE_LOG_ERROR("open local_storage db fail");
        return false;
    }
    return true;
}

bool LocalStorage::OpenDB(rocksdb::DB** db_ptr,
                          const std::string& path,
                          bool enable_compaction,
                          int max_write_buffer_number,
                          size_t write_buffer_size,
                          int max_open_files,
                          uint64_t target_file_size_base) {
    rocksdb::Options o;
    o.create_if_missing = true;
    o.max_background_jobs = 3;
    o.enable_pipelined_write = true;
    o.level0_stop_writes_trigger = std::numeric_limits<int>::max();
    o.level0_slowdown_writes_trigger = std::numeric_limits<int>::max();
    o.min_write_buffer_number_to_merge = 1;
    o.max_write_buffer_number = max_write_buffer_number;
    o.target_file_size_base = target_file_size_base;
    o.write_buffer_size = write_buffer_size;
    o.max_bytes_for_level_base = o.target_file_size_base * o.max_bytes_for_level_multiplier;
    o.disable_auto_compactions = !enable_compaction;
    o.max_background_flushes = 2;
    o.max_background_compactions = 2;
    o.max_open_files = max_open_files;
    o.level0_file_num_compaction_trigger = 10;
    o.soft_pending_compaction_bytes_limit = std::numeric_limits<uint64_t>::max();
    o.hard_pending_compaction_bytes_limit = std::numeric_limits<uint64_t>::max();
    o.rate_limiter = std::shared_ptr<rocksdb::RateLimiter>(
        rocksdb::NewGenericRateLimiter(50 * 1024 * 1024,
                                       10 * 1000,
                                       10,
                                       rocksdb::RateLimiter::Mode::kAllIo,
                                       true));
    auto s = rocksdb::DB::Open(o, path, db_ptr);
    CUBE_LOG_INFO("open db ret: %d, %s", s.ok(), s.getState());

    if (!(*db_ptr)) {
        CUBE_LOG_ERROR("open db fail: %s", path.c_str());
        return false;
    }
    return true;
}

LocalStorage::~LocalStorage() {
    Close();
    if (read_options_) {
        delete read_options_;
        read_options_ = nullptr;
    }
    if (write_options_) {
        delete write_options_;
        write_options_ = nullptr;
    }
}

void LocalStorage::Close() {
    if (db_) {
        delete db_;
        db_ = nullptr;
    }
}

uint32_t LocalStorage::Get(const bytes& key, bytes& value) {
    value.clear();
    if (!db_) {
        return LOCALSTORAGE_ERROR_NOT_OPEN;
    }

    std::string value_string;
    auto status = db_->Get(*read_options_,
                           rocksdb::Slice((char const*)key.data(), key.size()),
                           &value_string);
    if (status.IsNotFound()) {
        CUBE_LOG_INFO("return code %d", status.code());
        return LOCALSTORAGE_ERROR_NOT_FOUND;
    } else if (!status.ok()) {
        CUBE_LOG_ERROR("error code %d", status.code());
        return LOCALSTORAGE_ERROR_UNKNOWN;
    }

    value.resize(value_string.size());
    memcpy(&value[0], value_string.data(), value_string.size());

    return LOCALSTORAGE_ERROR_OK;
}

uint32_t LocalStorage::GetRange(const bytes& begin_key, const bytes& end_key, KVDBVector& vals) {
    vals.clear();
    if (!db_) {
        return LOCALSTORAGE_ERROR_NOT_OPEN;
    }

    auto it = db_->NewIterator(*read_options_);
    if (!it) {
        return LOCALSTORAGE_ERROR_UNKNOWN;
    }

    const auto& begin_slice = rocksdb::Slice((char const*)begin_key.data(), begin_key.size());
    const auto& end_slice = rocksdb::Slice((char const*)end_key.data(), end_key.size());
    for (it->Seek(begin_slice); it->Valid() && it->key().compare(end_slice) <= 0; it->Next()) {
        bytes tmp;
        tmp.resize(it->value().size());
        memcpy(&tmp[0], it->value().data(), it->value().size());
        vals.push_back(tmp);
    }
    delete it;
    return LOCALSTORAGE_ERROR_OK;
}

uint32_t LocalStorage::GetRange(const bytes& begin_key, const bytes& end_key, KVData& data) {
    data.clear();
    if (!db_) {
        return LOCALSTORAGE_ERROR_NOT_OPEN;
    }

    auto it = db_->NewIterator(*read_options_);
    if (!it) {
        return LOCALSTORAGE_ERROR_UNKNOWN;
    }

    const auto& begin_slice = rocksdb::Slice((char const*)begin_key.data(), begin_key.size());
    const auto& end_slice = rocksdb::Slice((char const*)end_key.data(), end_key.size());
    for (it->Seek(begin_slice); it->Valid() && it->key().compare(end_slice) < 0; it->Next()) {
        bytes key;
        key.resize(it->key().size());
        memcpy(&key[0], it->key().data(), it->key().size());
        bytes val;
        val.resize(it->value().size());
        memcpy(&val[0], it->value().data(), it->value().size());
        data.emplace(key, val);
    }
    delete it;
    return LOCALSTORAGE_ERROR_OK;
}

uint32_t LocalStorage::GetRange(const bytes& begin_key, const bytes& end_key, DataPointers& data) {
    data.clear();
    if (!db_) {
        return LOCALSTORAGE_ERROR_NOT_OPEN;
    }

    auto it = db_->NewIterator(*read_options_);
    if (!it) {
        return LOCALSTORAGE_ERROR_UNKNOWN;
    }

    const auto& begin_slice = rocksdb::Slice((char const*)begin_key.data(), begin_key.size());
    const auto& end_slice = rocksdb::Slice((char const*)end_key.data(), end_key.size());
    for (it->Seek(begin_slice); it->Valid() && it->key().compare(end_slice) < 0; it->Next()) {
        bytes key;
        key.resize(it->key().size());
        memcpy(&key[0], it->key().data(), it->key().size());
        uint8_t* buff = nullptr;
        if (it->value().size()) {
            buff = new uint8_t[it->value().size()];
            memcpy(buff, it->value().data(), it->value().size());
        }
        data.emplace(key, std::make_pair(buff, it->value().size()));
    }
    delete it;
    return LOCALSTORAGE_ERROR_OK;
}

uint32_t LocalStorage::Set(const KVData& kvs) {
    if (!db_) {
        return LOCALSTORAGE_ERROR_NOT_OPEN;
    }

    rocksdb::WriteBatch batch;
    for (auto const& i : kvs) {
        const bytes& key = i.first;
        if (i.second.empty()) {
            batch.Put(rocksdb::Slice(reinterpret_cast<char const*>(key.data()), key.size()),
                      rocksdb::Slice(nullptr, 0));
        } else {
            batch.Put(rocksdb::Slice(reinterpret_cast<char const*>(key.data()), key.size()),
                      rocksdb::Slice(reinterpret_cast<char const*>(&i.second[0]), i.second.size()));
        }
    }
    auto status = db_->Write(*write_options_, &batch);
    if (!status.ok()) {
        CUBE_LOG_ERROR("error code %d", status.code());
        return LOCALSTORAGE_ERROR_WRITE_FAIL;
    }
    status = db_->SyncWAL();
    if (!status.ok()) {
        CUBE_LOG_ERROR("error code %d", status.code());
        return LOCALSTORAGE_ERROR_SYNC_FAIL;
    }
    return LOCALSTORAGE_ERROR_OK;
}

uint32_t LocalStorage::DeleteRange(const bytes& begin_key, const bytes& end_key) {
    if (!db_) {
        return LOCALSTORAGE_ERROR_NOT_OPEN;
    }

    auto begin = rocksdb::Slice((char const*)begin_key.data(), begin_key.size());
    auto end = rocksdb::Slice((char const*)end_key.data(), end_key.size());
    auto status = db_->DeleteRange(*write_options_, db_->DefaultColumnFamily(), begin, end);
    if (!status.ok()) {
        CUBE_LOG_INFO("error code %d", status.code());
        return LOCALSTORAGE_ERROR_WRITE_FAIL;
    }

    return LOCALSTORAGE_ERROR_OK;
}

uint32_t LocalStorage::Delete(const KVDBVector& keys) {
    if (!db_) {
        return LOCALSTORAGE_ERROR_NOT_OPEN;
    }
    rocksdb::WriteBatch batch;

    for (auto& k : keys) {
        if (k.empty()) {
            batch.Delete(rocksdb::Slice(nullptr, 0));
        } else {
            batch.Delete(rocksdb::Slice((char*)&k[0], k.size()));  // NOLINT(build/type_cast)
        }
    }

    auto od = db_->Write(rocksdb::WriteOptions(), &batch);
    if (!od.ok()) {
        CUBE_LOG_ERROR("local_storage Delete: Write Rocksdb Failed %s", od.ToString().c_str());
        return LOCALSTORAGE_ERROR_DELETE_FAIL;
    }
    auto os = db_->SyncWAL();
    if (!os.ok()) {
        CUBE_LOG_ERROR("local_storage Delete: Sync Rocksdb Failed %s", os.ToString().c_str());
        return LOCALSTORAGE_ERROR_SYNC_FAIL;
    }
    return LOCALSTORAGE_ERROR_OK;
}

}  // namespace cubenet
