// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <consensus/libraries/common/type_define.h>
#include <shared_mutex>
#include "include/cubenet/log/logging.h"
#include "example/p2p_node/include/validator_crypto_manager.h"
#include "example/p2p_node/include/safe_queue.h"
#include "example/p2p_node/schema/consensus.ssz.h"

namespace cubenet {

using SignSequenceCallback = std::function<void(const uint64_t seq, std::string block_checkpoints)>;
using StableBlockCallback = std::function<
    void(uint64_t seq, uint64_t timestamp, std::string hash, bool epoch_end, bool is_synced)>;

struct ExecutionSlot {
    uint64_t timestamp{0};
    std::string hash;
    uint64_t cumulated_balance{0};
    std::set<consensus_spec::NodeId> voted_nodes;
    bool has_payload{false};
    bool is_epoch_end{false};
};

class ChainExecutor {
  public:
    ChainExecutor(const std::string& my_id,
                  ValidatorCryptoManager* validator_crypto_manager,
                  SignSequenceCallback sign_sequence_callback,
                  StableBlockCallback stable_block_callback,
                  uint64_t last_executed_seq,
                  uint64_t last_stable_seq)
            : my_id_(my_id),
              validator_crypto_manager_(validator_crypto_manager),
              sign_sequence_callback_(sign_sequence_callback),
              stable_block_callback_(stable_block_callback),
              last_executed_seq_(last_executed_seq),
              last_stable_seq_(last_stable_seq) {
        execute_worker_ = std::make_unique<std::thread>([this]() {
            SetCurrentThreadName("executor");
            DoWork();
        });
    }

    virtual ~ChainExecutor() {
        stop_ = true;
        if (execute_worker_->joinable()) {
            execute_worker_->join();
        }
    };

    void PutConsensusResult(const consensus_spec::Seq seq,
                            const types::ConsensusResult& consensus_result,
                            const std::string& result_hash) {
        std::unique_lock<std::shared_mutex> lock(consensus_results_mutex_);  // Acquire exclusive lock
        if (consensus_results_.count(seq)) {
            if (consensus_result.is_synced == 0) {
                CUBE_LOG_WARN("consensus result already exists, seq: %llu", seq);
                return;
            } else {
                CUBE_LOG_INFO("consensus result overwritten by sync, seq: %llu", seq);
            }
        }
        if (consensus_result.is_synced == 1) {
            synced_blocks_[seq] = consensus_result;
        }
        consensus_results_[seq] = {consensus_result, result_hash};
    }

    void HandleExecutionProof(std::vector<std::string> proof_messages) {
        for (auto& proof_message : proof_messages) {
            proof_messages_.push(std::move(proof_message));
        }
    }

  private:
    void DoExecuteConsensusResult() {
        std::unique_lock<std::shared_mutex> lock(consensus_results_mutex_);  // Acquire exclusive lock
        auto itr = consensus_results_.begin();
        while (itr != consensus_results_.end()) {
            if (itr->first <= last_executed_seq_) {
                // already executed, not yet stable
                itr = consensus_results_.erase(itr);
                continue;
            }
            if (itr->first != last_executed_seq_ + 1) {
                // there is a gap
                CUBE_LOG_INFO("consensus result gap, task seq: %llu, expected seq: %llu",
                              itr->first,
                              last_executed_seq_ + 1);
                break;
            }

            last_executed_seq_ = itr->first;
            if (itr->second.first.is_synced == 1) {
                // synced stable block not put into slots, skip
                itr = consensus_results_.erase(itr);
                continue;
            }

            // sign header, callback consensus
            // Seq + id + hash
            std::string execution_proof;
            cubenet::Writeu64_be(itr->first, execution_proof);
            cubenet::Writeu32_be(my_id_.size(), execution_proof);
            execution_proof.append(my_id_);
            cubenet::Writeu32_be(itr->second.second.size(), execution_proof);
            execution_proof.append(itr->second.second);
            assert(execution_proof.size() == 8 + 4 + 32 + 4 + 32);
            sign_sequence_callback_(itr->first, std::move(execution_proof));

            PutProofIntoSlots(itr->first,
                              itr->second.first.timestamp,
                              my_id_,
                              itr->second.second,
                              itr->second.first.is_epoch_end);

            const auto& consensus_result = itr->second.first;
            for (std::shared_ptr<consensus_spec::ssz_types::Proposal> proposal :
                 consensus_result.proposals.Acquire()) {
                // first delete, then add
                // put results into validator manager
            }

            itr = consensus_results_.erase(itr);
        }
    }

    void DoHandleExecutionProof() {
        int count = 0;
        std::string proof_message;
        while (count < 100 && proof_messages_.try_pop(proof_message, 10)) {
            ++count;
            assert(proof_message.size() == 8 + 4 + 32 + 4 + 32);
            uint64_t seq;
            std::string sender_id;
            std::string hash;
            seq = cubenet::Readu64_be(proof_message);
            if (seq <= last_stable_seq_) {
                continue;
            }

            size_t offset = sizeof(uint64_t);
            size_t id_len = cubenet::Readu32_be(proof_message.substr(offset));
            offset += sizeof(uint32_t);
            sender_id = proof_message.substr(offset, id_len);
            offset += id_len;

            size_t hash_len = cubenet::Readu32_be(proof_message.substr(offset));
            offset += sizeof(uint32_t);
            hash = proof_message.substr(offset, hash_len);
            PutProofIntoSlots(seq, 0, sender_id, hash);
        }
    };

    void PutProofIntoSlots(uint64_t seq,
                           uint64_t timestamp,
                           const std::string& node_id,
                           const std::string& hash,
                           bool is_epoch_end = false) {
        bool is_mine = (node_id == my_id_);
        auto slot_itr = execution_slots_.find(seq);
        if (slot_itr != execution_slots_.end()) {
            if (slot_itr->second.hash != hash) {
                CUBE_LOG_ERROR("execution slot hash not match, seq: %llu, node id: %s",
                               seq,
                               HexEncode(node_id).c_str());
                abort();
            }
            if (slot_itr->second.voted_nodes.count(node_id)) {
                CUBE_LOG_WARN(
                    "execution slot voted nodes already contains this id, seq: %llu, id: %s",
                    seq,
                    HexEncode(node_id).c_str());
                return;
            }
            slot_itr->second.cumulated_balance +=
                validator_crypto_manager_->peer_balance_map_->at(node_id);
            slot_itr->second.voted_nodes.emplace(node_id);
            if (is_mine) {
                slot_itr->second.has_payload = true;
                slot_itr->second.timestamp = timestamp;
                slot_itr->second.is_epoch_end = is_epoch_end;
            }
        } else {
            execution_slots_[seq] =
                ExecutionSlot{timestamp,
                              hash,
                              validator_crypto_manager_->peer_balance_map_->at(node_id),
                              {node_id},
                              is_mine,
                              is_epoch_end};
        }
        CUBE_LOG_INFO(
            "put proof into slots, seq: %llu, cumulated balance: %llu, id: %s, quorum_balance %llu",
            seq,
            execution_slots_[seq].cumulated_balance,
            HexEncode(node_id).c_str(),
            validator_crypto_manager_->quorum_balance_);
    }

    void CheckStableSlots() {
        while (true) {
            uint64_t expected_stable_seq = last_stable_seq_ + 1;
            if (synced_blocks_.count(expected_stable_seq)) {
                const types::ConsensusResult& result = synced_blocks_[expected_stable_seq];
                stable_block_callback_(expected_stable_seq,
                    result.timestamp,
                    "0000",
                    result.is_epoch_end,
                    true);
                synced_blocks_.erase(expected_stable_seq);
                ++last_stable_seq_;
                continue;
            }
            auto itr = execution_slots_.find(expected_stable_seq);
            if (itr == execution_slots_.end()) {
                return;
            }
            if (itr->second.cumulated_balance < validator_crypto_manager_->quorum_balance_) {
                return;
            }
            if (!itr->second.has_payload) {
                return;
            }
            stable_block_callback_(expected_stable_seq,
                                   itr->second.timestamp,
                                   itr->second.hash,
                                   itr->second.is_epoch_end,
                                   false);
            ++last_stable_seq_;
        }
    }

    void DoWork() {
        while (!stop_.load()) {
            DoExecuteConsensusResult();
            DoHandleExecutionProof();
            CheckStableSlots();
            execution_slots_.erase(execution_slots_.begin(),
                                   execution_slots_.upper_bound(last_stable_seq_));
        }
    }

  private:
    std::unique_ptr<std::thread> execute_worker_;
    std::atomic<bool> stop_{false};
    std::string my_id_;
    ValidatorCryptoManager* validator_crypto_manager_;
    SignSequenceCallback sign_sequence_callback_;
    StableBlockCallback stable_block_callback_;

    std::atomic<uint64_t> last_executed_seq_{0};
    uint64_t last_stable_seq_{0};
    std::map<consensus_spec::Seq, std::pair<types::ConsensusResult, std::string>>
        consensus_results_;
    std::shared_mutex consensus_results_mutex_;
    std::map<consensus_spec::Seq, ExecutionSlot> execution_slots_;
    std::map<consensus_spec::Seq, types::ConsensusResult> synced_blocks_;
    SafeQueue<std::string> proof_messages_;
};
}  // namespace cubenet
