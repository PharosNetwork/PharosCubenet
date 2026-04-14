// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <map>
#include <string>
#include <vector>
#include <set>

#include <consensus/common/consensus_common.h>
#include <consensus/libraries/common/type_define.h>

namespace cubenet {

static const uint32_t PROPOSE_INTERVAL = 20;
static const uint32_t MAX_PROPOSER_LIMIT = 20;
static const uint32_t EPOCH_INTERVAL = 1000;

class ValidatorCryptoManager {
  public:
    void PrepareNodes(const consensus_spec::NodeId& my_id,
                      std::vector<consensus_spec::NodeId> consensus_ids);
    static std::string serialize_map(const std::map<std::string, std::string>& m);
    static std::map<std::string, std::string> deserialize_map(const std::string& data);
    static std::string mock_sign_func(const std::string& id, const std::string& data);
    static bool mock_verify_func(const std::string& id,
                                 const std::string& data,
                                 const std::string& signature);
    std::string MockAggregateSignFunc(const std::string& id, const std::string& data);
    void MockAggregateSignature(std::string& target_sig, const std::string& sig);
    std::vector<std::string> MockExtractNodes(const std::string& bitmap);
    bool MockAggregateVerifyFunc(const std::string& aggr_sig,
                                 const std::string& bitmap,
                                 const std::string& data,
                                 const size_t threshold);
    std::string MockGenerateBitmap(const std::set<std::string>& ids);
    std::shared_ptr<consensus_spec::BLSAggregator> CreateAggregator(
        std::string& my_id,
        const std::vector<consensus_spec::NodeId>& ids);
    void UpdateValidators();
    static std::set<consensus_spec::NodeId> SampleProposers(
        const uint64_t& seed,
        uint32_t max_proposers_limit,
        const consensus_spec::IdToBalanceMap& validator_balance_map);

    consensus_spec::NodeId my_id_;
    std::unordered_map<std::string, std::string> index_id_map_;
    std::unordered_map<std::string, std::string> id_index_map_;
    std::shared_ptr<consensus_spec::IdToPublicKeyMap> peer_pubkey_map_;
    std::shared_ptr<consensus_spec::IdToBalanceMap> peer_balance_map_;
    uint64_t total_balance_{0};
    uint64_t quorum_balance_{0};

    std::shared_ptr<consensus_spec::BLSAggregator> aggregator_;
    std::shared_ptr<consensus_spec::ECCSigner> ecc_signer_;
};

}  // namespace cubenet
