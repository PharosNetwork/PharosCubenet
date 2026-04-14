// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "example/p2p_node/include/validator_crypto_manager.h"
#include <random>
#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
void ValidatorCryptoManager::PrepareNodes(const consensus_spec::NodeId& my_id,
                                          std::vector<consensus_spec::NodeId> consensus_ids) {
    my_id_ = my_id;
    std::sort(consensus_ids.begin(), consensus_ids.end());
    uint32_t node_index = 0;
    for (const auto& consensus_id : consensus_ids) {
        node_index++;
        std::string node_index_str;
        cubenet::Writeu32_be(node_index, node_index_str);
        index_id_map_.emplace(node_index_str, consensus_id);
        id_index_map_.emplace(consensus_id, node_index_str);
        CUBE_LOG_INFO("node id: %s, index: %s",
                      HexEncode(consensus_id).c_str(),
                      HexEncode(node_index_str).c_str());
    }
    peer_pubkey_map_ = std::make_shared<consensus_spec::IdToPublicKeyMap>();
    for (size_t i = 0; i < consensus_ids.size(); ++i) {
        peer_pubkey_map_->emplace(consensus_ids.at(i), std::to_string(i));
    }
    peer_balance_map_ = std::make_shared<consensus_spec::IdToBalanceMap>();
    int init_balance = peer_pubkey_map_->size();
    for (const auto& peer : *peer_pubkey_map_) {
        (*peer_balance_map_)[peer.first] = init_balance;
        total_balance_ += init_balance;
        ++init_balance;
    }
    assert(total_balance_ > 0);
    quorum_balance_ = total_balance_ - (total_balance_ - 1) / 3;

    ecc_signer_ = std::make_shared<consensus_spec::ECCSigner>(
        [this](const std::string& data, std::string& sig) {
            sig = mock_sign_func(my_id_, data);
        },
        [this](const std::string& data,
               const std::string& sig,
               const consensus_spec::PublicKey& from) {
            for (auto itr = peer_pubkey_map_->begin(); itr != peer_pubkey_map_->end(); ++itr) {
                if (itr->second == from) {
                    return mock_verify_func(itr->first, data, sig);
                }
            }
            return false;
        });

    aggregator_ = CreateAggregator(my_id_, consensus_ids);
}

std::string ValidatorCryptoManager::serialize_map(const std::map<std::string, std::string>& m) {
    std::string output;
    uint32_t map_size = m.size();
    cubenet::Writeu32_be(map_size, output);
    for (const auto& pair : m) {
        cubenet::Writeu32_be(pair.first.size(), output);
        output.append(pair.first);
        cubenet::Writeu32_be(pair.second.size(), output);
        output.append(pair.second);
    }
    return output;
}

std::map<std::string, std::string> ValidatorCryptoManager::deserialize_map(
    const std::string& data) {
    uint32_t size = cubenet::Readu32_be(data);
    std::string remaining = data.substr(4);
    std::map<std::string, std::string> m;
    for (size_t i = 0; i < size; ++i) {
        uint32_t key_size = cubenet::Readu32_be(remaining);
        remaining = remaining.substr(4);
        std::string key = remaining.substr(0, key_size);
        remaining = remaining.substr(key_size);
        uint32_t str_size = cubenet::Readu32_be(remaining);
        remaining = remaining.substr(4);
        m[key] = remaining.substr(0, str_size);
        remaining = remaining.substr(str_size);
    }
    return m;
}

std::string ValidatorCryptoManager::mock_sign_func(const std::string& id, const std::string& data) {
    return data + "mock_sig" + id;
}

bool ValidatorCryptoManager::mock_verify_func(const std::string& id,
                                              const std::string& data,
                                              const std::string& signature) {
    return signature == data + "mock_sig" + id;
}

std::string ValidatorCryptoManager::MockAggregateSignFunc(const std::string& id,
                                                          const std::string& data) {
    if (!id_index_map_.count(id)) {
        CUBE_LOG_ERROR("map from node id to index fail");
        return "";
    }
    std::string idx = id_index_map_[id];
    std::string output;
    uint32_t data_size = data.size();
    cubenet::Writeu32_be(data_size, output);
    output.append(data);
    output.append(idx);
    return output;
}

void ValidatorCryptoManager::MockAggregateSignature(std::string& target_sig,
                                                    const std::string& sig) {
    uint32_t data_size = cubenet::Readu32_be(sig);
    std::string remaining = sig.substr(4);
    target_sig.append(remaining.substr(data_size));
}

std::vector<std::string> ValidatorCryptoManager::MockExtractNodes(const std::string& bitmap) {
    uint32_t size = cubenet::Readu32_be(bitmap);
    std::string remaining = bitmap.substr(4);
    std::vector<std::string> node_set;
    for (size_t i = 0; i < size; ++i) {
        uint32_t str_size = cubenet::Readu32_be(remaining);
        remaining = remaining.substr(4);
        std::string idx = remaining.substr(0, str_size);
        if (!index_id_map_.count(idx)) {
            CUBE_LOG_ERROR("map from node index to id fail");
            remaining = remaining.substr(str_size);
            continue;
        }
        node_set.push_back(index_id_map_[idx]);
        remaining = remaining.substr(str_size);
    }
    return node_set;
}

bool ValidatorCryptoManager::MockAggregateVerifyFunc(const std::string& aggr_sig,
                                                     const std::string& bitmap,
                                                     const std::string& data,
                                                     const size_t threshold) {
    std::vector<std::string> node_set = MockExtractNodes(bitmap);
    uint32_t data_size = cubenet::Readu32_be(aggr_sig);
    std::string remaining = aggr_sig.substr(4);
    std::string aggr_sig_data = remaining.substr(0, data_size);
    if (data != aggr_sig_data) {
        return false;
    }
    remaining = remaining.substr(data_size);
    std::unordered_set<std::string> m;
    while (remaining.size() > 0) {
        std::string idx = remaining.substr(0, 4);
        if (!index_id_map_.count(idx)) {
            CUBE_LOG_ERROR("map from node index to id fail");
            remaining = remaining.substr(4);
            continue;
        }
        m.insert(index_id_map_[idx]);
        remaining = remaining.substr(4);
    }
    if (m.size() < threshold) {
        return false;
    }
    for (const auto& i : node_set) {
        if (m.count(i) == 0) {
            return false;
        }
    }
    return true;
}

std::string ValidatorCryptoManager::MockGenerateBitmap(const std::set<std::string>& ids) {
    std::string bitmap;
    uint32_t ids_size = ids.size();
    cubenet::Writeu32_be(ids_size, bitmap);
    for (const auto& id : ids) {
        if (!id_index_map_.count(id)) {
            CUBE_LOG_ERROR("map from node id to index fail");
            continue;
        }
        std::string idx = id_index_map_[id];
        cubenet::Writeu32_be(idx.size(), bitmap);
        bitmap.append(idx);
    }
    return bitmap;
}

std::shared_ptr<consensus_spec::BLSAggregator> ValidatorCryptoManager::CreateAggregator(
    std::string& my_id,
    const std::vector<consensus_spec::NodeId>& ids) {
    consensus_spec::AggregateSignFunc aggr_sign_f = [this, my_id](const std::string& data,
                                                                  std::string& sig) {
        // {my_id : data + "mock_sig" + my_id}
        sig = MockAggregateSignFunc(my_id, data);
    };
    consensus_spec::AggregateVerifyFunc aggr_verify_f = [this](const std::string& sig,
                                                               const std::string& bitmap,
                                                               const std::string& data,
                                                               const size_t threshold) {
        return MockAggregateVerifyFunc(sig, bitmap, data, threshold);
    };
    consensus_spec::AggregateSignatureFunc aggr_signature_f = [this](std::string& aggr_sig,
                                                                     const std::string& sig) {
        // merge maps
        MockAggregateSignature(aggr_sig, sig);
        return true;
    };
    consensus_spec::OptimisticAggrVerifyFunc opt_aggr_verify_f =
        [this](const std::map<std::string, std::string>& sigs,
               const std::string& data,
               std::vector<std::string>& good_nodes,
               std::vector<std::string>& bad_nodes,
               std::string& output) -> bool {
        std::string aggregated_sig;
        for (const auto& bitmap_sig : sigs) {
            std::vector<std::string> cur_index = MockExtractNodes(bitmap_sig.first);
            if (MockAggregateVerifyFunc(bitmap_sig.second, bitmap_sig.first, data, 1)) {
                good_nodes.push_back(cur_index[0]);
                if (aggregated_sig.empty()) {
                    aggregated_sig = bitmap_sig.second;
                } else {
                    MockAggregateSignature(aggregated_sig, bitmap_sig.second);
                }
            } else {
                bad_nodes.push_back(cur_index[0]);
            }
        }
        output = aggregated_sig;
        return !output.empty();
    };
    consensus_spec::GenerateBitMapFunc gen_bitmap_f =
        [this, ids](const std::set<consensus_spec::NodeId>& node_set) {
            std::set<std::string> included;
            for (const auto& id : node_set) {
                for (size_t i = 0; i < ids.size(); ++i) {
                    if (ids[i] == id) {
                        included.emplace(id);
                    }
                }
            }
            return MockGenerateBitmap(included);
        };
    consensus_spec::ExtractNodesFunc extract_nodes_f = [this](const std::string& bitmap) {
        std::vector<std::string> included = MockExtractNodes(bitmap);
        std::vector<consensus_spec::NodeId> result;
        for (const auto& i : included) {
            result.push_back(i);
        }
        return result;
    };
    return std::make_shared<consensus_spec::BLSAggregator>(aggr_sign_f,
                                                           aggr_verify_f,
                                                           aggr_signature_f,
                                                           opt_aggr_verify_f,
                                                           gen_bitmap_f,
                                                           extract_nodes_f);
}

void ValidatorCryptoManager::UpdateValidators() {

}

std::set<consensus_spec::NodeId> ValidatorCryptoManager::SampleProposers(const uint64_t& seed,
                                                 uint32_t max_proposers_limit,
                                                 const consensus_spec::IdToBalanceMap& validator_balance_map) {
    std::set<consensus_spec::NodeId> result;
    if (validator_balance_map.size() <= max_proposers_limit) {
        for (const auto& kv : validator_balance_map) {
            result.emplace(kv.first);
        }
        return result;
    }
    // const char* suffixPtr = hash.data() + hash.size() - sizeof(uint32_t);
    // uint32_t seed;
    // std::memcpy(&seed, suffixPtr, sizeof(uint32_t));
    uint32_t seed32_1 = static_cast<uint32_t>(seed & 0xFFFFFFFF);
    uint32_t seed32_2 = static_cast<uint32_t>((seed >> 32) & 0xFFFFFFFF);
    // Prepare the seed sequence
    std::seed_seq seed_seq{seed32_1, seed32_2};

    std::mt19937 gen(seed_seq);
    std::vector<uint64_t> current_balances(validator_balance_map.size());
    uint32_t i = 0;
    for (const auto& kv : validator_balance_map) {
        current_balances[i] = kv.second;
        ++i;
    }
    std::set<uint32_t> chosen_set;
    while (chosen_set.size() < max_proposers_limit) {
        std::discrete_distribution<> dist(current_balances.begin(), current_balances.end());
        uint32_t chosen_index = dist(gen);
        chosen_set.emplace(chosen_index);
        current_balances[chosen_index] = 0;

        auto itr = validator_balance_map.begin();
        std::advance(itr, chosen_index);
        result.emplace(itr->first);
    }
    return result;
}

}  // namespace cubenet
