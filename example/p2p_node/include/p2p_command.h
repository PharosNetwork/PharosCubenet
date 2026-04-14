// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBENET_INCLUDE_ADMIN_CUBE_COMMAND_H_
#define CUBENET_INCLUDE_ADMIN_CUBE_COMMAND_H_

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>
#include <boost/algorithm/string.hpp>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/serialization/singleton.hpp>

#include <consensus/libraries/common/type_define.h>
#include <consensus/libraries/wal/wal.h>
#include <consensus/schema/consensus.ssz.h>
#include <consensus/protocol/mytumbler_engine_base.h>
#include <consensus/protocol/mytumbler_message_types.h>

#include "include/cubenet/utils/p2p_utils.h"
#include "include/cubenet/utils/test_utils.h"
#include "include/cubenet/utils/timer.h"
#include "include/cubenet/utils/utils.h"
#include "example/p2p_node/include/lru.h"
#include "example/p2p_node/include/safe_queue.h"
#include "example/p2p_node/include/chain_executor.h"
#include "example/p2p_node/include/validator_crypto_manager.h"
#include "example/p2p_node/include/local_storage.h"
#include "example/p2p_node/schema/consensus.ssz.h"
#include "include/cubenet/light_network/light_network.h"

namespace bp = boost::property_tree;

namespace cubenet {

const uint32_t PRINT_STAT_INTERVAL = 4000;  // 4s
const uint32_t TIMER_INTERVAL = 1000;       // 1s
const uint32_t DEFAULT_BLOCK_HEIGHT = 5;
const uint32_t DEFAULT_WAIT_START_PROPOSAL_INTERVAL = 2000;
const uint32_t DEFAULT_TRANSACTION_CACHE = 1000;
const std::string DEFAULT_P2P_NETWORK_NAME = "default";

const uint32_t TransactionMsgSize = 32 * 1024;
const uint32_t ForwardProposalReqSize = 8;
const uint32_t ProposalMsgSize = 32 * 1024;
const uint32_t VoteMsgSize = 1 * 1024;
const uint32_t TransactionForwardMsgSize = 600 * 1024;
const uint32_t TransactionFetchReqMsgSize = 128;
const uint32_t TransactionFetchRspMsgSize = 600 * 1024;
const uint32_t SendBlockHeightReqSize = 8;
const uint32_t BroadcastBlockHeightMsgSize = 32;
const uint32_t SyncBlockHeightReqSize = 32;
const uint32_t SyncBlockHeightRspSize = 600 * 1024;

struct StringHash {
    std::size_t operator()(const std::string& key) const {
        return std::hash<std::string>{}(key);
    }
};

class TestMsgId : public boost::serialization::singleton<TestMsgId> {
  public:
    TestMsgId() = default;
    ~TestMsgId() = default;

    uint32_t Id() {
        if (s_id == std::numeric_limits<uint32_t>::max()) {
            s_id.store(RandomUint32());
        }
        return ++s_id;
    }

  private:
    // start from 100
    std::atomic<uint32_t> s_id{100};
};

#define TestMsgIdIns TestMsgId::get_mutable_instance()

class P2pNodeState {
  public:
    P2pNodeState() = default;
    ~P2pNodeState() = default;

  public:
    void UpdateDropRateQueue(const uint64_t& timestamp, bool send);
    void UpdateOwdQueue(const uint64_t& timestamp, const uint64_t& owd_ms);
    // total_nodes maybe change
    void AddBroadcastStat(uint32_t msg_id, uint32_t now_total_nodes);
    void UpdateBroadcastStat(uint32_t msg_id, uint32_t owd);
    void PrintStat();
    void Reset();

    void QueryBench(bp::ptree& info);
    void QueryCoverageRate(bp::ptree& info);
    void QueryCoverageLatency(bp::ptree& info);
    void QueryBroadcastCoverageRate(bp::ptree& info);

  public:
    uint32_t total_nodes_size_{0};
    std::atomic<uint32_t> send_fail_{0};
    std::atomic<uint32_t> send_count_{0};
    std::atomic<uint32_t> send_bytes_{0};
    std::atomic<uint32_t> recv_count_{0};
    std::atomic<uint32_t> recv_bytes_{0};

  private:
    std::mutex mutex_;
    // keep 300 latest data
    uint32_t keep_max_{300};
    // oneway-delay single-way latency
    std::deque<OwdItem> owd_q_;
    std::deque<DropRateItem> drop_rate_q_;
    std::map<uint32_t, BroadcastItem> broadcast_msg_list_;

    // keep 20 latest data
    std::deque<uint32_t> send_tps_q_;
    std::deque<float> send_band_q_;
    std::deque<uint32_t> recv_tps_q_;
    std::deque<float> recv_band_q_;
};

using P2pNodeStatePtr = std::shared_ptr<P2pNodeState>;

class P2pNetworkImpl;
using P2pNetworkImplPtr = std::shared_ptr<P2pNetworkImpl>;

namespace lightnet {
class LightNetwork;
}

using LightNetworkPtr = std::shared_ptr<lightnet::LightNetwork>;

using CmdCallback = std::map<uint32_t, std::function<void(const KadKeyPrefix&, const bytes&, std::shared_ptr<bytes>)>>;

// TestRouter class for handling HTTP requests (similar to example/lightnet_server/main.cpp)
class TestRouter {
  public:
    using Handler = std::function<void(std::shared_ptr<cubenet::lightnet::HttpLightContext>)>;

    void GET(std::string_view path, Handler h) {
        Register("GET", path, std::move(h));
    }

    void POST(std::string_view path, Handler h) {
        Register("POST", path, std::move(h));
    }

    // void PUT(std::string_view path, Handler h) { Register("PUT", path, std::move(h)); }

    void Handle(std::shared_ptr<cubenet::lightnet::HttpLightContext> ctx) {
        auto& req = ctx->Req();
        std::string key = std::string(req.Method()) + ":" + std::string(req.Path());
        std::cout << "Handle router key:" << key << std::endl;

        auto it = routes_.find(key);
        if (it != routes_.end()) {
            it->second(ctx);
            return;
        }

        // ==================== 404 handle ====================
        ctx->Resp().SetHeader("Content-Type", "text/html; charset=utf-8");
        ctx->Resp().Body(
            "<h1 style=\"color:red;\">404 Not Found</h1>"
            "<p>route <b>" + std::string(req.Path()) + "</b> not exist</p>"
            "<a href=\"/hello\">return Hello World</a>"
        );
        ctx->WriteResponse();
    }

  private:
    void Register(std::string_view method, std::string_view path, Handler handler) {
        std::string key = std::string(method) + ":" + std::string(path);
        std::cout << "Register router key:" << key << std::endl;
        routes_[std::move(key)] = std::move(handler);
    }

    std::unordered_map<std::string, Handler> routes_;
};

using TestRouterPtr = std::shared_ptr<TestRouter>;

class TestLightNet {
  public:
    TestLightNet();

  public:
    void Hello(std::shared_ptr<lightnet::HttpLightContext> ctx);
    void Echo(std::shared_ptr<lightnet::HttpLightContext> ctx);
    void Default(std::shared_ptr<lightnet::HttpLightContext> ctx);
    void HandleHttpMessage(std::shared_ptr<lightnet::HttpLightContext> http_light_context);
    void HandleWsMessage(std::shared_ptr<lightnet::WsLightContext> ws_light_context);
    bool Init();

  private:
    TestRouterPtr router_;
};

using TestLightNetPtr = std::shared_ptr<TestLightNet>;

class P2PCommand {
  public:
    // P2PCommand();
    explicit P2PCommand(CmdCallback& callbacks,
                        std::map<std::string, std::weak_ptr<P2pNetworkImpl>>& network_map,
                        std::map<std::string, std::shared_ptr<lightnet::LightNetwork>>& lightnet_map);
    virtual ~P2PCommand() = default;

  public:
    enum TestMessageType {
        kInvalidMsg = 0,
        kTestMsgReq,
        kTestMsgRes,
        kTestBroadcastMsgReq,
        kTestBroadcastMsgRes,
        kBenchTestUnicastPing,
        kBenchTestUnicastPong,
        kBenchTestUnicastAsyncPing,
        kBenchTestBroadcastAsyncPing,
        KBenchTestBroadcast,
        KTestSendUnicastReq,
        KTestSendUnicastCircleReq,
        KTestSendUnicastCircleRsp,
        KTestSendDirectMessageReq,
        KTestSendBroadcastReq,
        kTestAddNetwork,
        kTestAddNetworkWithOptions,
        kTestRemoveNetwork,
        kTestAddNodeList,
        kTestRemoveNodeList,
        kTestUpdateNodeList,
        KTestSendTransactionReq,
        KTestSendTransactionNewReq,
        KTestForwardTransactionReq,
        KTestForwardTransactionNewReq,
        KTestForwardProposalReq,
        KTestSendProposalReq,
        KTestSendProposalRsp,
        KTestSendFstVoteReq,
        KTestSendFstVoteRsp,
        KTestSendScdVoteReq,
        KTestSendScdVoteRsp,
        KTestSendThdVoteReq,
        KTestSendThdVoteRsp,
        KTestBroadcastBlockHeightReq,
        KTestSyncBlockHeightReq,
        KTestSyncBlockHeightRsp,
        KTestFetchTransactionReq,
        KTestFetchTransactionRsp,
        KTestValMessage,
        KTestBvalMessage,
        KTestAggregatedBvalMessage,
        KTestPromMessage,
        KTestAuxMessage,
        KTestAggregatedMainVoteMessage,
        KTestValReceiptMessage,
        KTestBvalReceiptMessage,
        KTestAggregatedBvalReceiptMessage,
        KTestPromReceiptMessage,
        KTestAuxReceiptMessage,
        KTestAggregatedMainVoteReceiptMessage,
        KTestPassMessage,
        KTestPassReceiptMessage,
        KTestSkipMessage,
        KTestSkipReceiptMessage,
        KTestForwardSkipMessage,
        KTestForwardSkipReceiptMessage,
        KTestRequestProposalMessage,
        KTestResponseProposalMessage,
    };

    enum TestModeEnum {
        Invalid = 0,
        ThreadMode,
    };

    enum ExecState {
        ProposalReq = 1,
        ProposalRsp,
        FstVoteReq,
        FstVoteRsp,
        ScdVoteReq,
        ScdVoteRsp,
        ThdVoteReq,
        ThdVoteRsp,
    };

    enum ProposeState {
        PROPOSE_STATE_ACCEPTED,
        PROPOSE_STATE_WINDOW_BUSY,
        PROPOSE_STATE_IN_CONSENSUS,
        PROPOSE_STATE_NO_ENGINE,
        PROPOSE_STATE_IS_READY,
        PROPOSE_STATE_WAITING,
        PROPOSE_STATE_NO_CALLBACK,
        PROPOSE_STATE_REFUSE,
        PROPOSE_STATE_EPOCH_END,
        PROPOSE_STATE_NOT_PROPOSER,
        PROPOSE_STATE_UNKNOWN,
    };

    struct PendingProposal {
        consensus_spec::Seq seq_number;
        consensus_spec::NodeId node_id;
        std::pair<uint32_t, uint32_t> index_epoch;

        PendingProposal() : seq_number(0), node_id(""), index_epoch(0, 0) {}

        PendingProposal(consensus_spec::Seq seq_number,
                        const consensus_spec::NodeId& node_id,
                        const std::pair<uint32_t, uint32_t> index_epoch)
                : seq_number(seq_number), node_id(node_id), index_epoch(index_epoch) {}
    };

  public:
    virtual bool Initialize();
    virtual bool Startup();
    virtual bool Shutdown();
    virtual bool RunCommand(const bp::ptree& req, bp::ptree& res);
    virtual bool TestStartUpLikeChain(std::string p2p_network);
    virtual bool TestInitializeWithContentLikeChain(std::string p2p_network,
                                                     std::string config_path,
                                                     std::string node_str,
                                                     uint64_t network_id = 0);

    // test command working ok or not
    virtual bool TestWorkingOk();

    // test lightnetwork command
    virtual bool TestLightNetworkInitialize(std::string lightnet_network,
                                            std::string config_path,
                                            uint16_t http_port = 0,
                                            uint16_t ws_port = 0);
    virtual bool TestLightNetworkShutdown(std::string lightnet_network);

    virtual uint32_t GetNodeType();
    virtual uint32_t GetCurrentBlockHeight();
    virtual std::pair<uint64_t, uint64_t> GetCurrentBlockHeightAndTimeStamp();
    virtual nlohmann::json GetChainData();

  protected:
    // test framework command
    virtual bool TestInitializeWithContent(std::string p2p_network,
                                           std::string config_path,
                                           std::string node_str,
                                           uint64_t network_id = 0,
                                           std::string verification_info = "",
                                           std::string private_key_file = "",
                                           std::string private_key_content = "",
                                           std::string key_passwd = "",
                                           std::string nid = "",
                                           uint16_t tcp_port = 0);
    virtual bool TestInitialize(std::string p2p_network, std::string config_path, uint64_t network_id = 0);
    virtual bool TestStartUp(std::string p2p_network, uint64_t is_consensus);
    virtual bool TestShutdown(std::string p2p_network);
    virtual bool TestQueryNetworkInfoResult(std::string p2p_network, bp::ptree& res);
    virtual bool TestAddNetwork(std::string p2p_network,
                                KadKeyPrefix kad_prefix,
                                const std::vector<NodeDetail>& seeds,
                                const std::string& args_str);
    virtual bool TestAddNetwork(std::string p2p_network,
                                KadKeyPrefix kad_prefix,
                                const std::vector<NodeDetail>& seeds,
                                const SubNetworkRoutingOptions& subnet_routing_options,
                                const std::string& args_str);
    virtual bool TestRemoveNetwork(std::string p2p_network,
                                   KadKeyPrefix kad_prefix,
                                   const std::vector<NodeDetail>& seeds,
                                   const std::string& args_str);

    virtual bool TestAddNodeList(std::string p2p_network,
                                 const std::vector<NodeDetail>& add_nodes,
                                 const std::string& args_str,
                                 KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
    virtual bool TestRemoveNodeList(std::string p2p_network,
                                    const std::vector<NodeDetail>& remove_nodes,
                                    const std::string& args_str,
                                    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);
    virtual bool TestUpdateNodeList(std::string p2p_network,
                                    const std::vector<NodeDetail>& add_nodes,
                                    const std::vector<NodeDetail>& remove_nodes,
                                    const std::string& args_str,
                                    KadKeyPrefix kad_prefix = DefaultKadKeyPrefix);

    virtual bool TestSendMsgCircle(std::string p2p_network,
                                   const std::string& dest_addr,
                                   const KadKeyPrefix& kadkey_prefix,
                                   uint32_t msg_id,
                                   std::string msg,
                                   uint64_t times,
                                   uint32_t forward_num);
    virtual bool TestSendUnicast(std::string p2p_network,
                                 const std::string& dest_addr,
                                 const KadKeyPrefix& kadkey_prefix,
                                 uint32_t msg_id,
                                 std::string msg);
    virtual bool TestSendDirectMessage(std::string p2p_network,
                                       const std::string& dest_addr,
                                       const KadKeyPrefix& kadkey_prefix,
                                       uint32_t msg_id,
                                       std::string msg);
    virtual bool TestSendBroadcast(std::string p2p_network,
                                   const KadKeyPrefix& kadkey_prefix,
                                   uint32_t msg_id,
                                   std::string msg,
                                   uint32_t send_times);
    virtual bool TestMsgidResult(bp::ptree& res, uint32_t msg_id, const std::string& hex_dest_node);

    virtual bool TestCheckNodeExistAndReachable(std::string p2p_network, const std::string& nid);
    virtual bool TestClearMsgResult(bp::ptree& res);

    virtual bool TestSendTransactionMsg(std::string p2p_network, const std::string& transactionmsg);
    virtual bool TestSendTransactionMsgNew(std::string p2p_network, const std::string& transactionmsg);
    virtual bool TestSendTransactionMsgNewWithPerf(std::string p2p_network, const std::string& transactionmsg);
    virtual bool SendUnicastMsg(std::string p2p_network,
                                const std::string& dest_addr,
                                const KadKeyPrefix& kad_prefix,
                                uint32_t msg_id,
                                std::string msg,
                                uint32_t msg_type,
                                uint32_t priority,
                                std::string task_id);
    virtual bool SendBroadcastMsg(std::string p2p_network,
                                  const KadKeyPrefix& kadkey_prefix,
                                  std::string msg,
                                  uint32_t priority,
                                  uint32_t msg_type,
                                  std::string task_id,
                                  uint32_t msg_id = 0);
    virtual bool SendMulticastMessage(std::string p2p_network,
                                      const KadKeyPrefix& kadkey_prefix,
                                      std::string msg,
                                      uint32_t priority,
                                      uint32_t msg_type,
                                      std::string task_id,
                                      std::vector<bytes>,
                                      uint32_t msg_id = 0);

  private:
    void HandleCmdMessage(const KadKeyPrefix& kadkey_prefix, const bytes& src_nid, std::shared_ptr<bytes> raw_data);
    void OnTimerTerminateTestCase();
    void OnTimerPrintStat();
    bool SendAdminMessage(std::string p2p_network,
                          const KadKeyPrefix& kadkey_prefix,
                          const std::string& dest_addr,
                          const std::string& msg,
                          uint32_t msg_type,
                          uint32_t msg_id = 0,
                          uint32_t owd = -1);
    bool BroadcastAdminMessage(std::string p2p_network,
                               KadKeyPrefix kad_prefix,
                               const std::string& msg,
                               uint32_t msg_type,
                               uint32_t msg_id = 0);

    void HandleTransactionMsgReq(std::string p2p_network, std::string task_id);
    void HandleTransactionMsgNewReq(std::string p2p_network, std::string transactionmsg);
    void HandleProposalMsgReq(std::string p2p_network, std::string task_id, std::string src_node);
    void HandleProposalMsgRsp(std::string p2p_network, std::string task_id, std::string src_node);
    void HandleFstVoteMsgReq(std::string p2p_network, uint32_t msg_id, std::string src_node, std::string task_id);
    void HandleScdVoteMsgReq(std::string p2p_network, uint32_t msg_id, std::string src_node, std::string task_id);
    void HandleFstVoteMsgRsp(std::string p2p_network, std::string src_node, std::string task_id);
    void HandleScdVoteMsgRsp(std::string p2p_network, std::string task_id, std::string src_node);
    void HandleBroadcastBlockHeightReq(std::string src_node, std::string task_id);
    void HandleSyncBlockHeightReq(std::string p2p_network, std::string src_node, std::string task_id);
    void HandleSyncBlockHeightRsp(std::string p2p_network, std::string src_node, std::string task_id);
    void HandleFetchTransactionReq(std::string p2p_network, std::string src_node, std::string task_id);
    void HandleFetchTransactionRsp(std::string p2p_network, std::string src_node, std::string task_id);
    void HandleSendThdVoteReq(std::string p2p_network, std::string src_node, std::string task_id);
    void HandleForwardProposalReq(std::string task_id);
    void HandleForwardTransactionReq(std::string p2p_network, std::string task_id);
    void HandleForwardTransactionNewReq(std::string p2p_network, std::string transactionmsg);

    void IncreaceBlockHeight();
    void IncreaceBlockHeightAndUpdateTimeStamp(uint64_t timestamp);
    void CleanMessage(std::string task_id);
    void UpdateStateInfo(std::string p2p_network);
    void HandleTransactionReqMsgTh();
    void HandleBroadcastBlockHeightReqMsgTh();
    void HandleSyncBlockHeightReqMsgTh();
    bool GetStopChainPropasalFlow();
    void SetStopChainPropasalFlow(bool status);
    void SetSyncBlockHeightStatus(bool status);
    void WaitChainPropasalFlowStart();
    bool IsVoteOK(std::map<std::string, uint8_t> target, std::string map_name, std::string block_height);
    std::vector<std::string> GetChainConsensusNodes();
    std::unordered_map<std::string, bool> GetChainConsensusNodeMap();

    void PrepareValidatorsAndExecutor(const consensus_spec::NodeId& my_id, const uint64_t last_stable_block);
    void CreateWALStorage(const std::string& db_path);
    bool CreateMyTumblerEngineBase(const consensus_spec::NodeId& my_id,
                                   const uint64_t last_stable_block,
                                   const uint64_t last_stable_ts);
    void ReadConsensusResult(const uint64_t& begin,
                             const uint64_t& end,
                             std::map<uint64_t, std::pair<types::ConsensusResult, std::string>>& consensus_results);
    void SendConsensusMessage(const consensus_spec::NodeId& node, const consensus_spec::MessagePtr msg);
    void BroadcastConsensusMessage(const consensus_spec::MessagePtr msg);
    bool GetConsensusMsgType(const consensus_spec::MessagePtr msg, uint32_t& msg_type);
    std::pair<bool, std::map<consensus_spec::wal::EntryType, std::vector<bytes>>> HandleConsensusResult(
        consensus_spec::Seq seq,
        uint64_t timestamp,
        std::string random_seed,
        std::vector<consensus_spec::ssz_types::VoteStatus>& all_vote_status);
    std::map<consensus_spec::wal::EntryType, std::vector<bytes>> GeneratePersistentRawSequenceData(
        const types::ConsensusResult& consensus_result);
    bool CheckProposalValidityTh(consensus_spec::Seq seq_number,
                                 const consensus_spec::NodeId& node_id,
                                 const std::pair<uint32_t, uint32_t> index_epoch,
                                 std::shared_ptr<consensus_spec::ABuffer> proposal_buf);
    void HandleProofMessage(std::vector<consensus_spec::BlockProofBuffer> proof_message);
    std::pair<ProposeState, consensus_spec::Seq> GetProposeStateAndLastFailedSeq();
    void PrepareMyTumblerProposeTh();
    bool Proposing(uint32_t proposal_circle_interval, std::string tx_id);
    std::string CreateTransaction(const std::string& tx_id, bool real_tx);
    std::string GetTransactionId(const std::string& tx_str);
    bool SetLastStableSequence(const consensus_spec::Seq number);
    void SetLastRawSequence(const consensus_spec::Seq number, const uint64_t timestamp);
    uint64_t GetLastSequenceTimestamp();
    uint64_t GetCurrentSequenceTimestamp();
    void ExecutorAppendStableBlock(uint64_t seq, uint64_t timestamp, std::string hash, bool epoch_end, bool is_synced);
    bool IsEpochEnd(uint64_t seq);
    bool TestSendBroadcastMsgLoop(std::string p2p_network, uint8_t thread_num, std::string nodes_str);
    bool TestQueryMsgResult();
    bool TestResetMsgResult(uint8_t msg_status);

  private:
    P2pNodeStatePtr p2p_stat_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> perf_send_msg_{true};
    std::atomic<bool> perf_send_msg_new_{true};
    std::atomic<bool> stop_chain_propasal_flow_{false};
    std::atomic<bool> sync_block_height_{false};
    std::vector<std::thread> bench_th_;
    uint32_t test_mode_{TestModeEnum::Invalid};
    std::mutex msg_map_mutex_;
    std::map<std::string, std::map<std::string, uint8_t>> msg_map_;
    CmdCallback& callbacks_;
    std::map<std::string, std::weak_ptr<P2pNetworkImpl>>& network_map_;
    std::map<std::string, std::shared_ptr<lightnet::LightNetwork>>& lightnet_map_;
    TestLightNetPtr test_lightnet_;

    std::map<std::string, uint8_t> transaction_msg_map_;
    lru_cache<std::string, uint8_t> transaction_msg_cache_{DEFAULT_TRANSACTION_CACHE};
    lru_cache<std::string, uint8_t> transaction_msg_cache_new_{DEFAULT_TRANSACTION_CACHE};

    std::mutex transaction_mutex_;
    std::map<std::string, std::map<std::string, uint8_t>> proposal_msg_map_;
    std::mutex proposal_mutex_;
    std::map<std::string, std::map<std::string, uint8_t>> fst_vote_msg_map_;
    std::mutex fst_vote_mutex_;
    std::map<std::string, std::map<std::string, uint8_t>> scd_vote_msg_map_;
    std::mutex scd_vote_mutex_;
    std::map<std::string, std::map<std::string, uint8_t>> thd_vote_msg_map_;
    std::mutex thd_vote_mutex_;

    std::mutex chain_data_mutex_;

    std::map<std::string, uint32_t> node_blockheight_map_;
    std::vector<std::string> chaindata_consensus_nodes_;

    std::map<std::string, uint8_t> all_blockheight_map_;
    std::mutex all_blockheight_mutex_;

    uint16_t spec_version_{7};
    std::shared_ptr<consensus_spec::wal::WalLocalStorage> local_storage_{nullptr};
    std::unique_ptr<consensus_spec::MyTumblerEngineBase> base_engine_{nullptr};
    std::mutex engine_mutex_;
    std::atomic<bool> epoch_already_finished_{false};
    bool is_real_consensus_{false};
    uint32_t epoch_number_;
    bool can_propose_{false};
    std::mutex lock_;
    std::atomic<consensus_spec::Seq> last_raw_seq_{0};
    std::atomic<uint64_t> last_raw_timestamp_{0};
    std::atomic<consensus_spec::Seq> last_stable_seq_{0};
    lru_cache<std::string, PendingProposal> pending_proposal_cache_{DEFAULT_TRANSACTION_CACHE};
    lru_cache<std::string, uint8_t> proposal_cache_{DEFAULT_TRANSACTION_CACHE};

    ValidatorCryptoManager validator_crypto_manager_;
    // uint64_t epoch_start_timestamp_{0};
    std::unique_ptr<ChainExecutor> chain_executor_;
    std::unique_ptr<LocalStorage> block_storage_;

    std::unique_ptr<std::thread> mytumbler_propose_thread_;

    uint32_t default_tx_id_{0};

    std::vector<std::thread> send_message_worker_;
    SafeQueue<std::pair<consensus_spec::NodeId, consensus_spec::MessagePtr>> msg_queue_;

    std::mutex msg_result_map_mutex_;
    std::map<std::string, std::map<std::string, uint8_t>> msg_result_map_;
};

using P2PCommandPtr = std::shared_ptr<P2PCommand>;

}  // namespace cubenet

#endif  // CUBENET_INCLUDE_ADMIN_CUBE_COMMAND_H_
