// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/p2p_network_impl/p2p_network_impl.h"

#include <string>
#include <fstream>

#include "include/cubenet/admin/cube_admin.h"
#include "include/cubenet/gossip/gossip_core.h"
#include "include/cubenet/log/logging.h"
#include "include/cubenet/message_handler/message_handler.h"
#include "include/cubenet/metrics/metrics.h"
#include "include/cubenet/metrics/metrics_const.h"
#include "include/cubenet/node_info/host_node_info.h"
#include "include/cubenet/node_info/node_info.h"
#include "include/cubenet/routing/cubemlia_table.h"
#include "include/cubenet/routing/neighbor_table_manager.h"
#include "include/cubenet/utils/config_parser.h"
#include "include/cubenet/utils/utils.h"
#include "pamir/cetina/cetina.h"
#include "src/crypto/mycrypto.h"
#include "src/schema/cubenet.ssz.h"
#include "include/cubenet/utils/memory_stat.h"
#include "generated/version.h"

namespace cubenet {

P2pNetworkImpl::P2pNetworkImpl()
        : root_kad_key_(std::make_shared<KadKey>()),
          global_host_(std::make_shared<GlobalHost>()),
          message_handler_(std::make_shared<MessageHandlerManager>()),
          network_manager_(std::make_shared<NeighborTableManager>(message_handler_)),
          cube_admin_(std::make_shared<CubeAdminImpl>()),
          connection_manager_wrapper_(
              std::make_shared<ConnectionManagerWrapper>(message_handler_, global_host_, cube_admin_)),
          gossip_(std::make_shared<GossipCore>(network_manager_, connection_manager_wrapper_)),
          call_function_gossip_(std::make_shared<GossipCore>(network_manager_, connection_manager_wrapper_)),
          cube_thread_group_(std::make_shared<IoCtxThreadGroup>()),
          mem_stat_(std::make_shared<MemoryStat>()),
          routing_options_(cubenet_options_.routing_options_),
          connection_options_(cubenet_options_.connection_options_),
          broadcast_options_(cubenet_options_.broadcast_options_),
          unicast_options_(cubenet_options_.unicast_options_),
          memory_options_(cubenet_options_.memory_options_) {}

P2pNetworkImpl::~P2pNetworkImpl() {
    // CUBE_LOG_INFO("~P2pNetworkImpl");
}

bool P2pNetworkImpl::RegisterMessageHandler(MessageHandlerFunc handler, uint32_t msg_type) {
    if ((msg_type <= kApplicationMsgBegin) || (msg_type >= kApplicationMsgEnd)) {
        CUBE_LOG_ERROR("P2pNetworkImpl RegisterMessageHandler warning, p2p_handler(%u) not allowed", msg_type);
        return false;
    }

#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_RegisterMessageHandler")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif

    auto ifind = p2p_handlers_.find(msg_type);
    if (ifind != p2p_handlers_.end()) {
        CUBE_LOG_WARN("P2pNetworkImpl RegisterMessageHandler warning, p2p_handler(%u) already registered", msg_type);
        return false;
    }

    auto self(shared_from_base<P2pNetworkImpl>());
    bool status =
        network_manager_->RegisterMessageHandler(msg_type,
                                                 [self](const std::shared_ptr<DeliverSession>& session,
                                                        const std::shared_ptr<types::TransportMessage>& message) {
                                                     self->HandleP2pNetworkMessage(session, message);
                                                 });
    if (!status) {
        CUBE_LOG_ERROR("P2pNetworkImpl RegisterMessageHandler failed, invalid msg_type:%u", msg_type);
        return false;
    }
    p2p_handlers_[msg_type] = handler;

    CUBE_LOG_INFO("P2pNetworkImpl RegisterMessageHandler ok for msg_type:%u", msg_type);
    return true;
}

bool P2pNetworkImpl::Initialize(bp::ptree config_root,
                                uint64_t network_id,
                                const std::string& verification_info,
                                const std::string& private_key_file,
                                const std::string& private_key_content,
                                const std::string& key_passwd,
                                const std::string& nid,
                                uint16_t tcp_port) {
    auto version_full = GetCubeVersionFull();
    CUBE_LOG_INFO("P2pNetworkImpl initialize GetCubeVersionFull:%s", version_full.c_str());

    if (!cube_thread_group_->Initialize("cube_p2p_net", 1)) {
        CUBE_LOG_ERROR("P2pNetworkImpl initialize failed cause: thread group init failed.");
        return false;
    }

    ConfigParserGivenFields given_fields;
    given_fields.nid_ = nid;
    given_fields.private_key_file_ = private_key_file;
    given_fields.private_key_content_ = private_key_content;
    given_fields.key_passwd_ = key_passwd;
    given_fields.tcp_port_ = tcp_port;
    if (!ConfigParser::ParseCubeNetP2pOptions(config_root, cubenet_options_, given_fields)) {
        CUBE_LOG_ERROR("P2pNetworkImpl initialize failed cause: ParseCubeNetP2pOptions failed");
        return false;
    }

    // admin init
    auto self(shared_from_base<P2pNetworkImpl>());
    if (!cube_admin_->Initialize(cubenet_options_.admin_options_, self)) {
        CUBE_LOG_ERROR("admin init failed");
        return false;
    }

    auto final_nid = cubenet_options_.nid_;
    if (final_nid.size() != NID_SIZE) {
        CUBE_LOG_ERROR("P2pNetworkImpl initialize failed cause: nid invalid");
        return false;
    }
    try {
        std::copy(final_nid.begin(), final_nid.end(), root_kad_key_->nid_.nid_);
    } catch (std::exception& e) {
        CUBE_LOG_ERROR("P2pNetworkImpl initialize failed cause: copy nid to root_kad_key failed");
        return false;
    }
    std::string hex_nid = HexEncode(final_nid);

    global_host_->SetKadKey(root_kad_key_);
    global_host_->SetNetworkId(network_id);
    global_host_->SetVerificationInfo(verification_info);

    if (cubenet_options_.extra_options_.pubkey_nid_verify_) {
        // verify nid from pubkey
        std::string temp_key_passwd = cubenet_options_.key_passwd_;
        std::string temp_private_key_file = cubenet_options_.private_key_file_;
        if (!temp_key_passwd.empty() && !temp_private_key_file.empty()) {
            mycrypto::Keypair temp_keypair;

            auto temp_key_operator = mycrypto::Utils::GetKeyOperator();
            auto ms = temp_key_operator->Load(temp_private_key_file, temp_key_passwd, temp_keypair);
            bool result = ms.ok();
            if (!result) {
                CUBE_LOG_ERROR("P2pNetworkImpl initialize failed cause: load private_key_file: %s failed",
                               temp_private_key_file.c_str());
                return false;
            }
            // EVP_PKEY_RSA:: [KeyType::KEY_RSA2048_PKCS8]
            // EVP_PKEY_EC:: [KeyType::KEY_ECCK1_PKCS8, KeyType::KEY_ECCR1_PKCS8, KeyType::KEY_SM2_PKCS8]
            bytes temp_pubkey_with_type;
            bytes temp_prikey_with_type;
            temp_keypair.GetPublicKey(temp_pubkey_with_type);
            temp_keypair.GetPrivateKey(temp_prikey_with_type);

            bytes temp_pubkey{temp_pubkey_with_type.begin() + 2, temp_pubkey_with_type.end()};
            bytes temp_prikey{temp_prikey_with_type.begin() + 2, temp_prikey_with_type.end()};

            CUBE_LOG_INFO("load private_key_file:%s ok, pubkey:%s",
                          temp_private_key_file.c_str(),
                          HexEncode(std::string(temp_pubkey.begin(), temp_pubkey.end())).c_str());

            std::string hex_final_pubkey;
            auto keypair_type = temp_keypair.type_;
            if (keypair_type == mycrypto::KeyType::KEY_RSA2048_PKCS8) {
                // EVP_PKEY_RSA
                hex_final_pubkey = std::string("1023") + HexEncode(std::string(temp_pubkey.begin(), temp_pubkey.end()));
            } else if ((keypair_type == mycrypto::KeyType::KEY_ECCK1_PKCS8)
                       || (keypair_type == mycrypto::KeyType::KEY_ECCR1_PKCS8)
                       || (keypair_type == mycrypto::KeyType::KEY_SM2_PKCS8)) {
                // EVP_PKEY_EC
                hex_final_pubkey = std::string("1003") + HexEncode(std::string(temp_pubkey.begin(), temp_pubkey.end()));
            } else {
                CUBE_LOG_ERROR(
                    "P2pNetworkImpl initialize failed cause: load private_key_file: %s failed, key type:%u not "
                    "supported",
                    temp_private_key_file.c_str(),
                    uint32_t(keypair_type));
                return false;
            }

            std::string final_pubkey = HexDecode(hex_final_pubkey);
            auto temp_nid_str = mycrypto::Digester::Digest(final_pubkey).asString();
            auto temp_nid_str2 =
                mycrypto::Digester::Digest(std::string(temp_pubkey.begin(), temp_pubkey.end())).asString();
            if ((global_host_->GetNid() != temp_nid_str) && (global_host_->GetNid() != temp_nid_str2)) {
                CUBE_LOG_ERROR(
                    "P2pNetworkImpl initialize failed cause: nid equal verify failed, config nid:%s pubkey_nid:%s "
                    "pubkey_nid2:%s from pubkey:%s",
                    HexEncode(global_host_->GetNid()).c_str(),
                    HexEncode(temp_nid_str).c_str(),
                    HexEncode(temp_nid_str2).c_str(),
                    hex_final_pubkey.c_str());
                return false;
            }

            CUBE_LOG_INFO("nid equal verify ok, config nid:%s pubkey_nid:%s pubkey_nid2:%s from pubkey:%s",
                          HexEncode(global_host_->GetNid()).c_str(),
                          HexEncode(temp_nid_str).c_str(),
                          HexEncode(temp_nid_str2).c_str(),
                          hex_final_pubkey.c_str());
        }
    }  // end if (extra_options.pubkey_nid_verify_) {

    // init boot seeds
    std::vector<NodeDetail> boot_seeds;
    if (!InitializeSeeds(boot_seeds)) {
        return false;
    }

    // parse routing_options config
    message_handler_->SetMaxHopNum(cubenet_options_.routing_options_.max_hop_num_);
    network_manager_->AddInnerHandler();
    mem_stat_->SetMemoryArgs(cubenet_options_.memory_options_.max_mem_limit_,
                             cubenet_options_.memory_options_.min_one_channel_mem_limit_,
                             cubenet_options_.memory_options_.min_one_channel_mem_limit_step_percentage_,
                             cubenet_options_.memory_options_.read_mem_limit_percentage_);

    if (!connection_manager_wrapper_->Initialize(cubenet_options_, boot_seeds)) {
        CUBE_LOG_ERROR("connection_manager_wrapper Initialize failed ");
        return false;
    }

    if (!connection_manager_wrapper_->SetMemoryStat(mem_stat_)) {
        CUBE_LOG_ERROR("connection_manager_wrapper set memory stat failed");
        return false;
    }

    AddNetwork(root_kad_key_->xprefix_, boot_seeds, false);
    CUBE_LOG_DEBUG("GossipCore repeat_count:%u", broadcast_options_.mul_multicast_.relay_repeat_count_);
    if (!gossip_->Initialize(broadcast_options_)) {
        CUBE_LOG_ERROR("gossip_ Initialize failed");
        return false;
    }

    if (!call_function_gossip_->Initialize(broadcast_options_)) {
        CUBE_LOG_ERROR("call_function_gossip_ Initialize failed");
        return false;
    }

    // init metrics
    cubenet::Properties prop;
    prop.SetProperty("property.cetina.job_name", cubenet_options_.metrics_options_.cetina_job_name_);
    prop.SetProperty("property.cetina.remote_host", cubenet_options_.metrics_options_.cetina_remote_host_);
    prop.SetProperty("property.cetina.enable", cubenet_options_.metrics_options_.cetina_enable_);
    prop.SetProperty("property.cetina.instance_name", cubenet_options_.metrics_options_.cetina_instance_name_);
    prop.SetProperty("property.cetina.remote_port",
                     std::to_string(cubenet_options_.metrics_options_.cetina_remote_port_));
    prop.SetProperty("property.cetina.push_interval_sec", cubenet_options_.metrics_options_.cetina_push_interval_ms_ / 1000);
    prop.SetProperty("property.cetina.monitor_process", cubenet_options_.metrics_options_.cetina_monitor_process_);
    Metrics::InitCetina(prop);
    std::string job_name = prop.GetPropertyWithDefault("property.cetina.job_name", std::string("cubenet"));
    cube_admin_->SetJobName(job_name);
    cube_admin_->RemoveNGNode(NGType::NGAllConnection, hex_nid);
    cube_admin_->RemoveNGNode(NGType::NGSelected, hex_nid);
    cube_admin_->RemoveNGNode(NGType::NGRouteTable, hex_nid);
    auto ep = connection_manager_wrapper_->GetNodeEndPoints()[0];
    std::string addr = ep.ip_.append(":").append(std::to_string(ep.port_));
    NGNode ng_node(HexEncode(root_kad_key_->GetNid()), addr, 0, 0);
    cube_admin_->AddNGNode(NGType::NGAllConnection, ng_node);

    network_id_ = network_id;

    // init timer
    auto io_ctx = cube_thread_group_->GetIoContext();
    monitor_metrics_timer_.reset(new Timer(*io_ctx));

    CUBE_LOG_INFO("P2pNetworkImpl Initialize successfully with network_id: %" PRIu64 "", network_id_);
    return true;
}

// init boot seeds
bool P2pNetworkImpl::InitializeSeeds(std::vector<NodeDetail>& boot_seeds) {
    boot_seeds = cubenet_options_.seeds_options_.seeds_;

    if (cubenet_options_.loadcache_nodes_) {
        // try to load cache neighbors nodes
        std::vector<NodeDetail> cache_seeds;
        if (!LoadCacheNeighbors(cache_seeds)) {
            CUBE_LOG_ERROR("P2pNetworkImpl Initialize failed, Load cache neighbors failed");
            return false;
        }
        CUBE_LOG_INFO("load cache nodes ok");
        boot_seeds.insert(boot_seeds.end(), cache_seeds.begin(), cache_seeds.end());
    }
    CUBE_LOG_INFO("load %u seeds", boot_seeds.size());
    return true;
}

bool P2pNetworkImpl::LoadCacheNeighbors(std::vector<NodeDetail>& cache_seeds) {
    std::string cache_nodes_file_path = CACHE_NODES_FILEPATH;
    try {
        bp::ptree cache_neighbors_root;
        bfs::path cache_neighbors_path = cache_nodes_file_path;
        if (!cache_neighbors_path.is_absolute()) {
            cache_nodes_file_path = GetCurrentWorkingDir() + cache_nodes_file_path;
        }
        if (!boost::filesystem::exists(cache_nodes_file_path)) {
            return true;
        }

        bp::read_json<boost::property_tree::ptree>(cache_nodes_file_path, cache_neighbors_root);

        auto op_give_nodes_root = cache_neighbors_root.get_child_optional("givenodes");
        if (op_give_nodes_root) {
            auto& give_nodes_root = op_give_nodes_root.get();
            for (const auto& item_root : give_nodes_root) {
                const auto& hex_nid = item_root.second.get<std::string>("nid");
                if (hex_nid.size() != (NID_SIZE * 2)) {
                    CUBE_LOG_WARN("load cache ignore node:%s", hex_nid.c_str());
                    continue;
                }
                auto nid = HexDecode(hex_nid);

                auto op_hex_pubkey = item_root.second.get_optional<std::string>("pubkey");
                std::string pubkey("");
                if (op_hex_pubkey) {
                    const auto& hex_pubkey = op_hex_pubkey.get();
                    if (!hex_pubkey.empty()) {
                        pubkey = HexDecode(hex_pubkey);
                    }
                }

                std::vector<NodeEndPoint> endpoints_vec;
                const auto& ep_root = item_root.second.get_child("endpoints");
                for (const auto& ep_item_root : ep_root) {
                    const auto& protocol_str = ep_item_root.second.get<std::string>("protocol");
                    const auto& ip = ep_item_root.second.get<std::string>("ip");
                    const auto& port = ep_item_root.second.get<uint16_t>("port");

                    uint32_t address_type = AddressType::kIPV4;
                    int ip_version = CheckIpVersion(ip.c_str());
                    if (ip_version == 4) {
                        address_type = AddressType::kIPV4;
                    } else if (ip_version == 6) {
                        address_type = AddressType::kIPV6;
                    } else {
                        address_type = AddressType::kDOMAIN;
                    }
                    uint32_t protocol = NetworkType::kUNKNOW;
                    if (protocol_str == "tcp") {
                        protocol = NetworkType::kTCP;
                    } else if (protocol_str == "ssl") {
                        protocol = NetworkType::kTLS;
                    } else if (protocol_str == "kcp") {
                        protocol = NetworkType::kKCP;
                    } else if (protocol_str == "noise_tcp") {
                        protocol = NetworkType::kNOISETCP;
                    } else {
                        CUBE_LOG_ERROR("parse config failed, invalid protocol:%s", protocol_str.c_str());
                        continue;
                    }

                    NodeEndPoint np{ip, port, protocol, address_type};
                    endpoints_vec.push_back(np);
                }  // end for (const auto& ep_item_root ...)

                if (endpoints_vec.empty()) {
                    continue;
                }

                bool exist_flag = false;
                for (const auto& item : cache_seeds) {
                    if (item.nid_ == nid) {
                        exist_flag = true;
                        break;
                    }
                }
                if (!exist_flag) {
                    NodeDetail nd{nid, endpoints_vec, pubkey};
                    cache_seeds.push_back(nd);
                    CUBE_LOG_INFO("load cache neighbors nid:%s", hex_nid.c_str());
                }

            }  // end for (const auto& item_root ...)

        }  // end  if (op_give_nodes_root)...

        /*
        auto op_find_nodes_root = cache_neighbors_root.get_child_optional("findnodes");
        if (op_find_nodes_root) {
            auto& find_nodes_root = op_find_nodes_root.get();
            for (const auto& item_root : find_nodes_root) {
                const auto& hex_nid = item_root.second.get<std::string>("nid");
                if (hex_nid.size() != (NID_SIZE * 2)) {
                    CUBE_LOG_WARN("load cache ignore node:%s", hex_nid.c_str());
                    continue;
                }
                auto nid = HexDecode(hex_nid);

                std::vector<NodeEndPoint> endpoints_vec;
                const auto& ep_root = item_root.second.get_child("endpoints");
                for (const auto& ep_item_root : ep_root) {
                    const auto& protocol_str = ep_item_root.second.get<std::string>("protocol");
                    const auto& ip = ep_item_root.second.get<std::string>("ip");
                    const auto& port = ep_item_root.second.get<uint16_t>("port");

                    uint32_t address_type = AddressType::kIPV4;
                    int ip_version = CheckIpVersion(ip.c_str());
                    if (ip_version == 4) {
                        address_type = AddressType::kIPV4;
                    } else if (ip_version == 6) {
                        address_type = AddressType::kIPV6;
                    } else {
                        address_type = AddressType::kDOMAIN;
                    }
                    uint32_t protocol = NetworkType::kUNKNOW;
                    if (protocol_str == "tcp") {
                        protocol = NetworkType::kTCP;
                    } else if (protocol_str == "ssl") {
                        protocol = NetworkType::kTLS;
                    } else if (protocol_str == "kcp") {
                        protocol = NetworkType::kKCP;
                    } else {
                        CUBE_LOG_ERROR("parse config failed, invalid protocol:%s",
                                       protocol_str.c_str());
                        continue;
                    }

                    NodeEndPoint np{ip, port, protocol, address_type};
                    endpoints_vec.push_back(np);
                }  // end for (const auto& ep_item_root ...)

                if (endpoints_vec.empty()) {
                    continue;
                }

                bool exist_flag = false;
                for (const auto& item : cache_seeds) {
                    if (item.nid_ == nid) {
                        exist_flag = true;
                        break;
                    }
                }
                if (!exist_flag) {
                    NodeDetail nd{nid, endpoints_vec};
                    cache_seeds.push_back(nd);
                    CUBE_LOG_INFO("load cache neighbors nid:%s", hex_nid.c_str());
                }

            }  // end for (const auto& item_root ...)

        }  // end  if (op_find_nodes_root)...
        */

    } catch (std::exception& e) {
        std::cerr << "parse " << cache_nodes_file_path << " failed, exception: " << e.what() << std::endl;
        CUBE_LOG_ERROR("parse %s failed, exception:%s", cache_nodes_file_path.c_str(), e.what());
        return false;
    }

    return true;
}

bool P2pNetworkImpl::InitializeWithContent(const std::string& config_str,
                                           uint64_t network_id,
                                           const std::string& verification_info,
                                           const std::string& private_key_file,
                                           const std::string& private_key_content,
                                           const std::string& key_passwd,
                                           const std::string& nid,
                                           uint16_t tcp_port) {
    try {
        bp::ptree config_root;

        if (config_str.empty()) {
            std::cerr << "InitializeWithContent config str is empty, will use default config" << std::endl;
        }

        /*
        #ifdef CUBE_ENABLE_UT_MODE
                std::cerr << "UT mode: begin for " << __func__ << std::endl;
                if (config_str == std::string("cube_ut_force_exception_InitializeWithContent")) {
                    std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
                    throw std::runtime_error("ERROR_UT_THROW");
                }
        #endif
        */

        std::istringstream ss(config_str);
        bp::read_json<boost::property_tree::ptree>(ss, config_root);

        return Initialize(config_root,
                          network_id,
                          verification_info,
                          private_key_file,
                          private_key_content,
                          key_passwd,
                          nid,
                          tcp_port);

    } catch (std::exception& e) {
        std::cerr << "parse config file failed, config:" << std::endl
                  << config_str << std::endl
                  << "exception: " << e.what() << std::endl;
        CUBE_LOG_ERROR("P2pNetworkImpl::InitializeWithContent parse config file failed, exception: %s", e.what());
        CUBE_LOG_ERROR("P2pNetworkImpl::InitializeWithContent config:%s", config_str);
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetworkImpl::InitializeWithContent", e.what());
        return false;
    }

    return false;
}

bool P2pNetworkImpl::Initialize(const std::string& config_file,
                                uint64_t network_id,
                                const std::string& verification_info,
                                const std::string& private_key_file,
                                const std::string& private_key_content,
                                const std::string& key_passwd,
                                const std::string& nid,
                                uint16_t tcp_port) {
    std::string config_path = config_file;
    try {
        bp::ptree config_root;
        bfs::path cfg_path = config_path;
        if (!cfg_path.is_absolute()) {
            config_path = GetCurrentWorkingDir() + config_path;
        }

#ifdef CUBE_ENABLE_UT_MODE
        std::cerr << "UT mode: begin for " << __func__ << std::endl;
        if (config_file == std::string("cube_ut_force_exception_Initialize")) {
            std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
            throw std::runtime_error("ERROR_UT_THROW");
        }
#endif

        if (!boost::filesystem::exists(config_path)) {
            std::cerr << "config file:" << config_path << " not exist" << std::endl;
            return false;
        }
        bp::read_json<boost::property_tree::ptree>(config_path, config_root);

        return Initialize(config_root,
                          network_id,
                          verification_info,
                          private_key_file,
                          private_key_content,
                          key_passwd,
                          nid,
                          tcp_port);

    } catch (std::exception& e) {
        std::cerr << "parse config file failed, exception: " << e.what() << " path:" << config_path << std::endl;
        CUBE_LOG_ERROR("parse config file failed. exception: %s,  path : %s", e.what(), config_path.c_str());
        DUMP_CALL_STACK(true, "%s", "P2pNetworkImpl::Initialize");
        return false;
    }

    return false;
}

bool P2pNetworkImpl::Startup() {
    try {
#ifdef CUBE_ENABLE_UT_MODE
        std::cerr << "UT mode: begin for " << __func__ << std::endl;
        if (nullptr != getenv("cube_ut_force_exception_Startup")) {
            std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
            throw std::runtime_error("ERROR_UT_THROW");
        }
#endif
        if (!cube_thread_group_->Startup()) {
            CUBE_LOG_ERROR("P2pNetworkImpl start failed, group startup io thread group failed.");
            return false;
        }
        if (!connection_manager_wrapper_->StartUp()) {
            CUBE_LOG_ERROR("P2pNetworkImpl start failed, connection_manager_wrapper start failed");
            return false;
        }
        if (!gossip_->Startup()) {
            CUBE_LOG_ERROR("P2pNetworkImpl start failed, gossip start failed");
            return false;
        }
        if (!call_function_gossip_->Startup()) {
            CUBE_LOG_ERROR("P2pNetworkImpl start failed, call_function_gossip_ start failed");
            return false;
        }
        auto root_neighbor_table = network_manager_->GetNeighborTable(root_kad_key_->GetKadKeyPrefix());
        if (!root_neighbor_table) {
            // should not come here
            CUBE_LOG_ERROR("P2pNetworkImpl start failed, no root neighbor table:%s found",
                           root_kad_key_->GetKadKeyPrefix().c_str());
            return false;
        }

        if (!root_neighbor_table->Startup()) {
            CUBE_LOG_ERROR("P2pNetworkImpl start failed, root neighbor table:%s start failed",
                           root_kad_key_->GetKadKeyPrefix().c_str());
            return false;
        }

        // start admin
        if (cube_admin_->IsInited()) {
            if (!cube_admin_->Startup()) {
                CUBE_LOG_ERROR("admin startup failed");
                return false;
            }
        }

        // start monitor conn degree
        MonitorConnectionDegree();

        CUBE_LOG_INFO("P2pNetworkImpl start successfully");
        return true;
    } catch (std::exception& e) {
        std::cerr << "P2pNetworkImpl start failed, exception: " << e.what() << std::endl;
        CUBE_LOG_ERROR("P2pNetworkImpl start failed, exception: %s", e.what());
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetworkImpl::Startup", e.what());
    }

    return false;
}

bool P2pNetworkImpl::Shutdown() {
    try {
        CUBE_LOG_INFO("P2pNetworkImpl shutdown...");
#ifdef CUBE_ENABLE_UT_MODE
        std::cerr << "UT mode: begin for " << __func__ << std::endl;
        if (nullptr != getenv("cube_ut_force_exception_Shutdown")) {
            std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
            throw std::runtime_error("ERROR_UT_THROW");
        }
#endif
        // shutdown admin
        if (cube_admin_ && cube_admin_->IsInited()) {
            CUBE_LOG_INFO("cube_admin_ shutdown...");
            cube_admin_->Shutdown();
        } else {
            CUBE_LOG_INFO("cube_admin_ is not inited.");
        }
        if (connection_manager_wrapper_) {
            connection_manager_wrapper_->ShutDown();
        }
        if (gossip_) {
            gossip_->Shutdown();
        }
        if (call_function_gossip_) {
            call_function_gossip_->Shutdown();
        }
        if (network_manager_) {
            network_manager_->RemoveAllNeighborTable();
        }
        if (monitor_metrics_timer_) {
            monitor_metrics_timer_->Cancel();
        }
        if (cube_thread_group_) {
            cube_thread_group_->Shutdown();
        }
        Metrics::UninitCetina();
        CUBE_LOG_INFO("P2pNetworkImpl shutdown success");
        return true;

    } catch (std::exception& e) {
        std::cerr << "P2pNetworkImpl shutdown failed, exception: " << e.what() << std::endl;
        CUBE_LOG_ERROR("P2pNetworkImpl shutdown failed, exception: %s", e.what());
        DUMP_CALL_STACK(true, "%s exception:%s", "P2pNetworkImpl::Shutdown", e.what());
    }
    return false;
}

bool P2pNetworkImpl::AddNodeList(const std::vector<NodeDetail>& add_nodes, KadKeyPrefix kad_prefix) {
    auto begin = std::chrono::steady_clock::now();
    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_ = kad_prefix;
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_AddNodeList")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    if (!network_manager_->GetNeighborTable(kadkey->GetKadKeyPrefix())) {
        CUBE_LOG_WARN("AddNodeList failed, neighbor table:%s not exist", HexEncode(kadkey->GetKadKeyPrefix()));
        return false;
    }

    for (const auto& item : add_nodes) {
        if (item.nid_.empty()) {
            CUBE_LOG_WARN("AddNodeList failed, empty nid");
            return false;
        }
        if (item.endpoints_.empty()) {
            CUBE_LOG_WARN("AddNodeList failed, empty endpoints");
            return false;
        }
        CUBE_LOG_INFO("AddNodeList for kad_prefix:%s add node:%s",
                      HexEncode(KadKeyPrefixToString(kad_prefix)).c_str(),
                      HexEncode(item.nid_).c_str());
    }

    bool ret = connection_manager_wrapper_->AddNodeList(kad_prefix, add_nodes);
    if (KadKeyPrefixToString(kad_prefix) != KadKeyPrefixToString(DefaultKadKeyPrefix)) {
        CUBE_LOG_WARN("not DefaultKadKeyPrefix");
        // UpdateNodeList for sub_net, still update to root network
        connection_manager_wrapper_->AddNodeList(DefaultKadKeyPrefix, add_nodes);
    }

    CUBE_LOG_INFO("add nodes, add size:%u", add_nodes.size());
    {  // metrics
        auto duration = Metrics::GetDuration(begin);
        CETINA_GAUGE_SET(K_CUBENET_ADD_NETWORK_DURATION, duration);  // detection + network join time
    }
    return ret;
}

bool P2pNetworkImpl::RemoveNodeList(const std::vector<NodeDetail>& remove_nodes, KadKeyPrefix kad_prefix) {
    auto begin = std::chrono::steady_clock::now();
    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_ = kad_prefix;
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_RemoveNodeList")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    if (!network_manager_->GetNeighborTable(kadkey->GetKadKeyPrefix())) {
        CUBE_LOG_WARN("RemoveNodeList failed, neighbor table:%s not exist", HexEncode(kadkey->GetKadKeyPrefix()));
        return false;
    }
    bool found_remove_self = false;
    for (const auto& item : remove_nodes) {
        if (item.nid_.empty()) {
            CUBE_LOG_WARN("RemoveNodeList failed, empty nid");
            return false;
        }
        if (item.endpoints_.empty()) {
            CUBE_LOG_WARN("RemoveNodeList failed, empty endpoints");
            return false;
        }
        if (item.nid_ == global_host_->GetNid()) {
            found_remove_self = true;
            CUBE_LOG_INFO("RemoveNodeList for kad_prefix:%s found remove host_node:%s, will RemoveNetwork",
                          HexEncode(KadKeyPrefixToString(kad_prefix)).c_str(),
                          HexEncode(item.nid_).c_str());
            break;
        }
        CUBE_LOG_INFO("RemoveNodeList for kad_prefix:%s remove node:%s",
                      HexEncode(KadKeyPrefixToString(kad_prefix)).c_str(),
                      HexEncode(item.nid_).c_str());
    }
    if (found_remove_self) {
        return RemoveNetwork(kad_prefix);
    }

    bool ret = connection_manager_wrapper_->RemoveNodeList(kad_prefix, remove_nodes);
    /*
    // no need do this again, eg. remove some node in subnet1, no need remove this node from root
    network if (KadKeyPrefixToString(kad_prefix) != KadKeyPrefixToString(DefaultKadKeyPrefix)) {
        CUBE_LOG_WARN("not DefaultKadKeyPrefix");
        // UpdateNodeList for sub_net, still update to root network
        connection_manager_wrapper_->RemoveNodeList(DefaultKadKeyPrefix, remove_nodes);
    }
    */

    CUBE_LOG_INFO("remove nodes, remove size:%u", remove_nodes.size());
    {  // metrics
        auto duration = Metrics::GetDuration(begin);
        CETINA_GAUGE_SET(K_CUBENET_ADD_NETWORK_DURATION, duration);  // detection + network join time
    }
    return ret;
}

bool P2pNetworkImpl::UpdateNodeList(const std::vector<NodeDetail>& add_nodes,
                                    const std::vector<NodeDetail>& remove_nodes,
                                    KadKeyPrefix kad_prefix) {
    auto begin = std::chrono::steady_clock::now();
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_UpdateNodeList")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    // do something check
    for (const auto& item : add_nodes) {
        if (item.nid_.empty()) {
            CUBE_LOG_WARN("UpdateNodeList failed, empty nid");
            return false;
        }
        if (item.endpoints_.empty()) {
            CUBE_LOG_WARN("UpdateNodeList failed, empty endpoints");
            return false;
        }
        CUBE_LOG_INFO("UpdateNodeList for kad_prefix:%s add node:%s",
                      HexEncode(KadKeyPrefixToString(kad_prefix)).c_str(),
                      HexEncode(item.nid_).c_str());
    }

    bool found_remove_self = false;
    for (const auto& item : remove_nodes) {
        if (item.nid_.empty()) {
            CUBE_LOG_WARN("UpdateNodeList failed, empty nid");
            return false;
        }
        if (item.endpoints_.empty()) {
            CUBE_LOG_WARN("UpdateNodeList failed, empty endpoints");
            return false;
        }
        if (item.nid_ == global_host_->GetNid()) {
            found_remove_self = true;
            CUBE_LOG_INFO("UpdateNodeList for kad_prefix:%s found remove host_node:%s, will RemoveNetwork",
                          HexEncode(KadKeyPrefixToString(kad_prefix)).c_str(),
                          HexEncode(item.nid_).c_str());
            break;
        }
        CUBE_LOG_INFO("UpdateNodeList for kad_prefix:%s remove node:%s",
                      HexEncode(KadKeyPrefixToString(kad_prefix)).c_str(),
                      HexEncode(item.nid_).c_str());
    }
    // end do something check

    if (found_remove_self) {
        return RemoveNetwork(kad_prefix);
    }

    bool ret = connection_manager_wrapper_->UpdateNodeList(kad_prefix, add_nodes, remove_nodes);
    /*
    // no need do this again, eg. remove some node in subnet1, no need remove this node from root
    network if (KadKeyPrefixToString(kad_prefix) != KadKeyPrefixToString(DefaultKadKeyPrefix)) {
        CUBE_LOG_WARN("not DefaultKadKeyPrefix");
        // UpdateNodeList for sub_net, still update to root network
        connection_manager_wrapper_->UpdateNodeList(DefaultKadKeyPrefix, add_nodes, remove_nodes);
    }
    */

    CUBE_LOG_INFO("update nodes, add size:%zu remove size:%zu", add_nodes.size(), remove_nodes.size());
    {  // metrics
        auto duration = Metrics::GetDuration(begin);
        CETINA_GAUGE_SET(K_CUBENET_ADD_NETWORK_DURATION, duration);  // detection + network join time
    }
    return ret;
}

bool P2pNetworkImpl::AddNetwork(KadKeyPrefix kad_key, const std::vector<NodeDetail>& seeds) {
    auto ret = AddNetwork(kad_key, seeds, true);
    if (ret) {
        if (KadKeyPrefixToString(kad_key) != KadKeyPrefixToString(DefaultKadKeyPrefix)) {
            std::vector<NodeDetail> add(seeds);
            std::vector<NodeDetail> remove;
            // add to root network
            UpdateNodeList(add, remove, DefaultKadKeyPrefix);
        }
    }
    return ret;
}

bool P2pNetworkImpl::AddNetwork(KadKeyPrefix kad_prefix,
                                const std::vector<NodeDetail>& seeds,
                                const SubNetworkRoutingOptions& subnet_routing_options) {
    auto ret = AddNetwork(kad_prefix, seeds, subnet_routing_options, true);
    if (ret) {
        if (KadKeyPrefixToString(kad_prefix) != KadKeyPrefixToString(DefaultKadKeyPrefix)) {
            std::vector<NodeDetail> add(seeds);
            std::vector<NodeDetail> remove;
            // add to root network
            UpdateNodeList(add, remove, DefaultKadKeyPrefix);
        }
    }
    return ret;
}

bool P2pNetworkImpl::AddNetwork(KadKeyPrefix kad_key, const std::vector<NodeDetail>& seeds, bool start) {
    auto begin = std::chrono::steady_clock::now();
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_AddNetWork")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    for (const auto& item : seeds) {
        CUBE_LOG_INFO("AddNetwork seed: nid:%s ip:%s port:%u protocol:%u address_type:%u pubkey:%s",
                      HexEncode(item.nid_),
                      item.endpoints_[0].ip_,
                      item.endpoints_[0].port_,
                      item.endpoints_[0].protocol_,
                      item.endpoints_[0].address_type_,
                      HexEncode(item.pubkey_));
    }
    auto node_endpoints = connection_manager_wrapper_->GetNodeEndPoints();
    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_ = kad_key;
    kadkey->nid_ = root_kad_key_->nid_;
    auto host_node_info = std::make_shared<HostNodeInfo>();
    host_node_info->Init(node_endpoints, kadkey);

    if (network_manager_->GetNeighborTable(kadkey->GetKadKeyPrefix())) {
        CUBE_LOG_ERROR("AddNetwork failed, neighbor table:%s already exist", HexEncode(host_node_info->Xid()));
        return false;
    }

    connection_manager_wrapper_->AddNetwork(kad_key, host_node_info, seeds, routing_options_);
    auto cm = connection_manager_wrapper_->GetConnectionManager(kadkey->GetKadKeyPrefix());
    if (!cm) {
        CUBE_LOG_ERROR("AddNetwork failed, get connectionmanager:%s failed", HexEncode(host_node_info->Xid()));
        return false;
    }

    auto neighbor_table = std::make_shared<CubemliaTable>(host_node_info, connection_manager_wrapper_, cube_admin_);
    if (!neighbor_table->Initialize(seeds, routing_options_, unicast_options_)) {
        CUBE_LOG_ERROR("AddNetwork failed, neighbor table:%s init failed", HexEncode(host_node_info->Xid()));
        return false;
    }

    if (start) {
        if (!cm->StartUp()) {
            CUBE_LOG_ERROR("AddNetwork failed, connectionmanager:%s start failed", HexEncode(host_node_info->Xid()));
            return false;
        }
        if (!neighbor_table->Startup()) {
            CUBE_LOG_ERROR("AddNetwork failed, neighbor table:%s start failed", HexEncode(host_node_info->Xid()));
            return false;
        }
    }

    network_manager_->AddNeighborTable(kadkey->GetKadKeyPrefix(), neighbor_table);

    {  // metrics
        auto duration = Metrics::GetDurationMS(begin);
        CETINA_GAUGE_SET(K_CUBENET_ADD_NETWORK_DURATION, duration);  // detection + network join time
        CUBE_LOG_INFO("K_CUBENET_ADD_NETWORK_DURATION : %lf", duration);
    }

    CUBE_LOG_INFO("AddNetwork ok of neighbor table:%s", HexEncode(host_node_info->Xid()));
    return true;
}

bool P2pNetworkImpl::AddNetwork(KadKeyPrefix kad_key,
                                const std::vector<NodeDetail>& seeds,
                                const SubNetworkRoutingOptions& subnet_routing_options,
                                bool start) {
    auto begin = std::chrono::steady_clock::now();
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_AddNetWork")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    for (const auto& item : seeds) {
        CUBE_LOG_INFO("AddNetwork seed: nid:%s ip:%s port:%u protocol:%u address_type:%u pubkey:%s",
                      HexEncode(item.nid_),
                      item.endpoints_[0].ip_,
                      item.endpoints_[0].port_,
                      item.endpoints_[0].protocol_,
                      item.endpoints_[0].address_type_,
                      HexEncode(item.pubkey_));
    }

    RoutingOptions tmp_routing_options = routing_options_;
    if (subnet_routing_options.p2p_mesh_type_ == "full") {
        tmp_routing_options.p2p_mesh_type_ = P2pMeshType::kFullMesh;
    } else {
        tmp_routing_options.p2p_mesh_type_ = P2pMeshType::kPartialMesh;
        tmp_routing_options.max_in_degree_nodes_ = subnet_routing_options.max_in_degree_nodes_;
        tmp_routing_options.max_out_degree_nodes_ = subnet_routing_options.max_out_degree_nodes_;
    }

    auto node_endpoints = connection_manager_wrapper_->GetNodeEndPoints();
    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_ = kad_key;
    kadkey->nid_ = root_kad_key_->nid_;
    auto host_node_info = std::make_shared<HostNodeInfo>();
    host_node_info->Init(node_endpoints, kadkey);

    if (network_manager_->GetNeighborTable(kadkey->GetKadKeyPrefix())) {
        CUBE_LOG_ERROR("AddNetwork failed, neighbor table:%s already exist", HexEncode(host_node_info->Xid()));
        return false;
    }

    connection_manager_wrapper_->AddNetwork(kad_key, host_node_info, seeds, tmp_routing_options);
    auto cm = connection_manager_wrapper_->GetConnectionManager(kadkey->GetKadKeyPrefix());
    if (!cm) {
        CUBE_LOG_ERROR("AddNetwork failed, get connectionmanager:%s failed", HexEncode(host_node_info->Xid()));
        return false;
    }

    auto neighbor_table = std::make_shared<CubemliaTable>(host_node_info, connection_manager_wrapper_, cube_admin_);
    if (!neighbor_table->Initialize(seeds, tmp_routing_options, unicast_options_)) {
        CUBE_LOG_ERROR("AddNetwork failed, neighbor table:%s init failed", HexEncode(host_node_info->Xid()));
        return false;
    }

    if (start) {
        if (!cm->StartUp()) {
            CUBE_LOG_ERROR("AddNetwork failed, connectionmanager:%s start failed", HexEncode(host_node_info->Xid()));
            return false;
        }
        if (!neighbor_table->Startup()) {
            CUBE_LOG_ERROR("AddNetwork failed, neighbor table:%s start failed", HexEncode(host_node_info->Xid()));
            return false;
        }
    }

    network_manager_->AddNeighborTable(kadkey->GetKadKeyPrefix(), neighbor_table);

    {  // metrics
        auto duration = Metrics::GetDurationMS(begin);
        CETINA_GAUGE_SET(K_CUBENET_ADD_NETWORK_DURATION, duration);  // detection + network join time
        CUBE_LOG_INFO("K_CUBENET_ADD_NETWORK_DURATION : %lf", duration);
    }

    CUBE_LOG_INFO("AddNetwork ok of neighbor table:%s", HexEncode(host_node_info->Xid()));
    return true;
}

bool P2pNetworkImpl::RemoveNetwork(KadKeyPrefix kad_key) {
    if (KadKeyPrefixToString(kad_key) == KadKeyPrefixToString(DefaultKadKeyPrefix)) {
        CUBE_LOG_WARN("RemoveNetwork failed of DefaultKadKeyPrefix");
        return false;
    }
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_RemoveNetWork")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif

    auto kadkey = std::make_shared<KadKey>();
    kadkey->xprefix_ = kad_key;
    kadkey->nid_ = root_kad_key_->nid_;
    connection_manager_wrapper_->RemoveNetwork(kad_key);

    network_manager_->RemoveNeighborTable(kadkey->GetKadKeyPrefix());

    CUBE_LOG_INFO("RemoveNetwork ok of neighbor table:%s", HexEncode(kadkey->Get()));
    return true;
}

uint32_t P2pNetworkImpl::BroadcastMessage(const KadKeyPrefix& dest_prefix,
                                          std::shared_ptr<bytes> msg,
                                          uint32_t priority,
                                          const std::vector<bytes>& address_list,
                                          uint32_t msg_type,
                                          P2pContext ctx,
                                          const ReturnCodesMapPtr& return_codes_map) {
    if (!gossip_) {
        CUBE_LOG_ERROR(
            "P2pNetworkImpl BroadcastMessage failed, gossip_ is null,"
            "msg_type:%u size:%zu dest_node_list:%zu dest_prefix:%s",
            msg_type,
            msg->size(),
            address_list.size(),
            HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());

        {  // metrics
            auto label = std::make_pair("msg_type", "app-broadcast");
            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
        }
        return CubeErrorCode::kInvalidGossip;
    }
    {  // emtrics
        // default 0. app msg with "app-" prefix
        auto label = std::make_pair("msg_type", "app-broadcast");
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_INBOUND_PKG_NUM, label);
        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_INBOUND_PKG_SIZE, msg->size(), label);
    }

#ifdef CUBE_ENABLE_UT_MODE
    // std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_BroadcastMessage")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    auto neighbor_table = network_manager_->GetNeighborTable(KadKeyPrefixToString(dest_prefix));
    if (!neighbor_table) {
        CUBE_LOG_ERROR(
            "get neighbor_table failed,"
            "msg_type:%u size:%zu dest_node_list:%zu dest_prefix:%s",
            msg_type,
            msg->size(),
            address_list.size(),
            HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
        {  // metrics
            auto label = std::make_pair("msg_type", "app-broadcast");
            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
        }
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }
    std::vector<KadKeyPtr> dest_node_list;
    for (const auto& address : address_list) {
        if (address.size() != NID_SIZE) {
            CUBE_LOG_ERROR("BroadcastMessage failed, invalid address size:%u not equal %u", address.size(), NID_SIZE);
            {  // metrics
                auto label = std::make_pair("msg_type", "app-broadcast");
                CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
            }
            return CubeErrorCode::kInvalidAddress;
        }

        auto kadkey = std::make_shared<KadKey>();
        kadkey->xprefix_ = dest_prefix;
        std::copy(address.begin(), address.end(), kadkey->nid_.nid_);
        dest_node_list.push_back(kadkey);
    }

    auto msg_id = TransportMsgIdIns.Id();
    auto trace_id = ctx.trace_id_;
    auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
    CUBE_LOG_INFO(
        "P2pNetworkImpl BroadcastMessage trace_id[%u], priority %u  block_height %llu, consensus_round %llu, "
        "msg_id:%u, "
        "msg_type:%u, msg_type_app:%u size:%zu dest_node_list:%zu dest_prefix:%s",
        ctx.trace_id_,
        ctx.priority_,
        ctx.block_height_,
        ctx.consensus_round_,
        msg_id,
        p2p_msg_type,
        msg_type,
        msg->size(),
        dest_node_list.size(),
        HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
    uint32_t status =
        gossip_->BroadcastMessage(dest_prefix, msg, msg_type, dest_node_list, priority, msg_id, ctx, return_codes_map);
    if (status != CubeErrorCode::kSuccess) {
        auto label = std::make_pair("msg_type", "app-broadcast");
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
    }
    return status;
}

uint32_t P2pNetworkImpl::MulticastMessage(const KadKeyPrefix& dest_prefix,
                                          std::shared_ptr<bytes> msg,
                                          uint32_t priority,
                                          const std::vector<bytes>& address_list,
                                          uint32_t msg_type,
                                          P2pContext ctx,
                                          const ReturnCodesMapPtr& return_codes_map) {
    if (!gossip_) {
        CUBE_LOG_ERROR(
            "P2pNetworkImpl MulticastMessage failed, gossip_ is null,"
            "msg_type:%u size:%zu dest_node_list:%zu dest_prefix:%s",
            msg_type,
            msg->size(),
            address_list.size(),
            HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());

        {  // metrics
            auto label = std::make_pair("msg_type", "app-multicast");
            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
        }
        return CubeErrorCode::kInvalidGossip;
    }
    {  // emtrics
        // default 0. app msg with "app-" prefix
        auto label = std::make_pair("msg_type", "app-multicast");
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_INBOUND_PKG_NUM, label);
        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_INBOUND_PKG_SIZE, msg->size(), label);
    }
#ifdef CUBE_ENABLE_UT_MODE
    // std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_BroadcastMessage")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    auto neighbor_table = network_manager_->GetNeighborTable(KadKeyPrefixToString(dest_prefix));
    if (!neighbor_table) {
        CUBE_LOG_ERROR(
            "get neighbor_table failed,"
            "msg_type:%u size:%zu dest_node_list:%zu dest_prefix:%s",
            msg_type,
            msg->size(),
            address_list.size(),
            HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
        {  // metrics
            auto label = std::make_pair("msg_type", "app-multicast");
            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
        }
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }
    std::vector<KadKeyPtr> dest_node_list;
    for (const auto& address : address_list) {
        if (address.size() != NID_SIZE) {
            CUBE_LOG_ERROR("MulticastMessage failed, invalid address size:%u not equal %u", address.size(), NID_SIZE);
            {  // metrics
                auto label = std::make_pair("msg_type", "app-multicast");
                CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
            }
            return CubeErrorCode::kInvalidAddress;
        }

        auto kadkey = std::make_shared<KadKey>();
        kadkey->xprefix_ = dest_prefix;
        std::copy(address.begin(), address.end(), kadkey->nid_.nid_);
        dest_node_list.push_back(kadkey);
    }
    if (dest_node_list.empty()) {
        CUBE_LOG_ERROR("MulticastMessage failed, empty dest_node_list");
        return CubeErrorCode::kInvalidAddress;
    }

    auto msg_id = TransportMsgIdIns.Id();
    auto trace_id = ctx.trace_id_;
    auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
    CUBE_LOG_INFO(
        "P2pNetworkImpl MulticastMessage trace_id[%u], priority %u  block_height %llu, consensus_round %llu, "
        "msg_id:%u,msg_type:%u, msg_type_app:%u size:%zu dest_node_list:%zu dest_prefix:%s",
        ctx.trace_id_,
        ctx.priority_,
        ctx.block_height_,
        ctx.consensus_round_,
        msg_id,
        p2p_msg_type,
        msg_type,
        msg->size(),
        dest_node_list.size(),
        HexEncode(KadKeyPrefixToString(dest_prefix)).c_str());
    uint32_t status =
        gossip_->MulticastMessage(dest_prefix, msg, msg_type, dest_node_list, priority, msg_id, ctx, return_codes_map);
    if (status != CubeErrorCode::kSuccess) {
        auto label = std::make_pair("msg_type", "app-multicast");
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
    }
    return status;
}

uint32_t P2pNetworkImpl::SendMessage(KadKey dest_node,
                                     std::shared_ptr<bytes> msg,
                                     uint32_t priority,
                                     uint32_t msg_type,
                                     P2pContext ctx) {
    auto neighbor_table = network_manager_->GetNeighborTable(dest_node.GetKadKeyPrefix());
    if (nullptr == neighbor_table) {
        CUBE_LOG_ERROR("neighbor_table is nullptr. kaykey_prefix:%s dest_node_nid:%s",
                       HexEncode(dest_node.GetKadKeyPrefix()).c_str(),
                       HexSubstr(dest_node.GetNid()).c_str());
        {  // metrics
            auto label = std::make_pair("msg_type", "app-unicast");
            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
        }
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }

    // throw std::runtime_error("Error111");
    {  // monitor
        auto label = std::make_pair("msg_type", "app-unicast");
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_INBOUND_PKG_NUM, label);
        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_INBOUND_PKG_SIZE, msg->size(), label);
    }

    auto msg_id = TransportMsgIdIns.Id();
    auto trace_id = ctx.trace_id_;
    auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
    CUBE_LOG_INFO(
        "P2pNetworkImpl SendMessage dest_node_nid:%s, trace_id[%llu], priority %u  block_height %llu, consensus_round "
        "%llu, "
        "msg_id:%u, msg_type:%u, msg_type_app:%u size:%u",
        HexSubstr(dest_node.GetNid()).c_str(),
        ctx.trace_id_,
        ctx.priority_,
        ctx.block_height_,
        ctx.consensus_round_,
        msg_id,
        p2p_msg_type,
        msg_type,
        msg->size());
    uint32_t status = neighbor_table->SendMessage(dest_node, msg, msg_type, priority, msg_id, ctx);
    if (status != CubeErrorCode::kSuccess) {
        auto label = std::make_pair("msg_type", "app-unicast");
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
    }
    return status;
}

uint32_t P2pNetworkImpl::SendMessage(const KadKeyPrefix& dest_prefix,
                                     const bytes& address,
                                     std::shared_ptr<bytes> msg,
                                     uint32_t priority,
                                     uint32_t msg_type,
                                     P2pContext ctx) {
    if (address.size() != NID_SIZE) {
        CUBE_LOG_WARN("SendMessage failed, invalid address size:%u not equal %u", address.size(), NID_SIZE);
        return CubeErrorCode::kInvalidAddress;
    }
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_SendMessage")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    KadKey kad_key;
    kad_key.xprefix_ = dest_prefix;

    std::copy(address.begin(), address.end(), kad_key.nid_.nid_);

    return SendMessage(kad_key, msg, priority, msg_type, ctx);
}

uint32_t P2pNetworkImpl::SendDirectMessage(KadKey dest_node,
                                           std::shared_ptr<bytes> msg,
                                           uint32_t priority,
                                           uint32_t msg_type,
                                           P2pContext ctx) {
    auto neighbor_table = network_manager_->GetNeighborTable(dest_node.GetKadKeyPrefix());
    if (!neighbor_table) {
        {  // metrics
            auto label = std::make_pair("msg_type", "app-unicast");
            CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
        }
        return CubeErrorCode::kInvalidKadKeyPrefix;
    }
    {  // monitor
        auto label = std::make_pair("msg_type", "app-unicast");
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_INBOUND_PKG_NUM, label);
        CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_INBOUND_PKG_SIZE, msg->size(), label);
    }

    auto msg_id = TransportMsgIdIns.Id();
    auto trace_id = ctx.trace_id_;
    auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
    CUBE_LOG_INFO(
        "P2pNetworkImpl SendDirectMessage dest_node_nid:%s trace_id[%llu], priority %u  block_height %llu, "
        "consensus_round "
        "%llu, msg_id:%u, msg_type:%u, msg_type_app:%u size:%u",
        HexSubstr(dest_node.GetNid()).c_str(),
        ctx.trace_id_,
        ctx.priority_,
        ctx.block_height_,
        ctx.consensus_round_,
        msg_id,
        p2p_msg_type,
        msg_type,
        msg->size());
    uint32_t status = neighbor_table->SendDirectMessage(dest_node, msg, msg_type, priority, msg_id, ctx);
    if (status != CubeErrorCode::kSuccess) {
        auto label = std::make_pair("msg_type", "app-unicast");
        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_UNICAST_BROADCAST_FAILED_NUM, label);
    }
    return status;
}

uint32_t P2pNetworkImpl::SendDirectMessage(const KadKeyPrefix& dest_prefix,
                                           const bytes& address,
                                           std::shared_ptr<bytes> msg,
                                           uint32_t priority,
                                           uint32_t msg_type,
                                           P2pContext ctx) {
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_SendDirectMessage")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    if (address.size() != NID_SIZE) {
        CUBE_LOG_WARN("SendMessage failed, invalid address size:%u not equal %u", address.size(), NID_SIZE);
        return CubeErrorCode::kInvalidAddress;
    }
    KadKey kad_key;
    kad_key.xprefix_ = dest_prefix;

    std::copy(address.begin(), address.end(), kad_key.nid_.nid_);

    return SendDirectMessage(kad_key, msg, priority, msg_type, ctx);
}

bool P2pNetworkImpl::QueryNetworkInfo(CubeInfo& cube_info) {
#ifdef CUBE_ENABLE_UT_MODE
    // std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_QueryNetworkInfo")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    if (!network_manager_) {
        CUBE_LOG_ERROR("QueryNetworkInfo failed, network_manager invalid");
        return false;
    }

    cube_info.multi_cubeinfo_.clear();
    auto neighbor_tables = network_manager_->GetAllNeighborTable();
    for (const auto& nt : neighbor_tables) {
        P2pNetworkInfo p2p_info;
        p2p_info.kad_key_ = *(nt->GetHostNodeInfo()->KadKey());
        auto all_nodes = nt->GetAllNetNode();
        CUBE_LOG_INFO("QueryNetworkInfo get %u netnodes back", all_nodes.size());
        for (const auto& node : all_nodes) {
            NodeDetail nd;
            nd.nid_ = node->Xid().substr(KADKEYPREFIX_SIZE);
            nd.pubkey_ = node->GetPubkey();
            nd.endpoints_ = node->GetEndpoints();
            p2p_info.neighbors_.push_back(nd);
            CUBE_LOG_DEBUG("QueryNetworkInfo get node nid:%s", HexSubstr(nd.nid_));
        }

        cube_info.multi_cubeinfo_.push_back(p2p_info);
    }
    return true;
}

bool P2pNetworkImpl::QueryNeighborsInfo(CubeInfo& cube_info) {
#ifdef CUBE_ENABLE_UT_MODE
    // std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_QueryNeighborsInfo")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    if (!network_manager_) {
        CUBE_LOG_ERROR("QueryNeighborsInfo failed, network_manager invalid");
        return false;
    }

    cube_info.multi_cubeinfo_.clear();
    auto neighbor_tables = network_manager_->GetAllNeighborTable();
    for (const auto& nt : neighbor_tables) {
        P2pNetworkInfo p2p_info;
        p2p_info.kad_key_ = *(nt->GetHostNodeInfo()->KadKey());
        std::vector<NodeInfoPtr> all_nodes = nt->GetAllNeighbor();
        CUBE_LOG_INFO("QueryNeighborsInfo get %u neighbors back", all_nodes.size());
        for (const auto& node : all_nodes) {
            NodeDetail nd;
            nd.nid_ = node->Xid().substr(KADKEYPREFIX_SIZE);
            nd.pubkey_ = node->GetPubkey();
            nd.endpoints_ = node->GetEndpoints();
            p2p_info.neighbors_.push_back(nd);
            CUBE_LOG_DEBUG("QueryNeighborsInfo get node nid:%s", HexSubstr(nd.nid_));
        }

        cube_info.multi_cubeinfo_.push_back(p2p_info);
    }
    return true;
}

#ifdef CUBE_ENABLE_UT_MODE
std::map<std::string, std::vector<std::shared_ptr<DeliverSession>>> P2pNetworkImpl::QueryNeighborsSessionInfo() {
    // key is nid
    std::map<std::string, std::vector<std::shared_ptr<DeliverSession>>> result_map;
    if (!network_manager_) {
        CUBE_LOG_ERROR("QueryNeighborsSessionInfo failed, network_manager invalid");
        return result_map;
    }
    auto transport_impl = connection_manager_wrapper_->GetTransport();
    auto dmap = transport_impl->GetAllDelivers();

    for (const auto& item : dmap) {
        auto nid = item.first;
        auto d = item.second;
        auto s_vec = d->GetAllSession();
        result_map[nid] = s_vec;
    }

    return result_map;
}
#endif

void P2pNetworkImpl::HandleP2pNetworkMessage(const std::shared_ptr<DeliverSession>& session,
                                             const std::shared_ptr<types::TransportMessage>& message) {
    // broadcast message
    if (IsBroadcastAddr(message->dest_node.Acquire<std::string>())) {
        HandleBroadcastMessage(session, message);
    } else {
        HandleUnicastMessage(session, message);
    }

    return;
}

void P2pNetworkImpl::HandleBroadcastMessage(std::shared_ptr<DeliverSession> session,
                                            const std::shared_ptr<types::TransportMessage>& message) {
    auto begin = std::chrono::steady_clock::now();
    std::chrono::time_point<std::chrono::system_clock> handle_before_now = std::chrono::system_clock::now();
    auto handle_before_duration = handle_before_now.time_since_epoch();
    uint64_t handle_before_timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(handle_before_duration).count();
    auto handle_before = static_cast<uint32_t>(handle_before_timestamp & 0xFFFFFFFF);

    auto send_time = message->send_time;
    auto func_queue_end_time = message->func_queue_end_time;
    auto send_packet_queue_end_time = message->send_packet_queue_end_time;
    auto asio_handler_end_time = message->asio_handler_end_time;
    auto t4 = Metrics::GetDurationMS(asio_handler_end_time);
    bool is_call_func_flag = false;

    if (!gossip_) {
        CUBE_LOG_ERROR(
            "gossip_ is null, HandleBroadcastMessage failed, empty handler for msg_type:%d, msg_id:%u, hop_num:%u",
            message->msg_type,
            message->msg_id,
            message->hop_num);
        return;
    }

    if (!call_function_gossip_) {
        CUBE_LOG_ERROR(
            "call_function_gossip_ is null, HandleBroadcastMessage failed, empty handler for msg_type:%d, msg_id:%u, "
            "hop_num:%u",
            message->msg_type,
            message->msg_id,
            message->hop_num);
        return;
    }

    if (!IsBroadcastAddr(message->dest_node.Acquire<std::string>())) {
        return;
    }

    auto ifind = p2p_handlers_.find(message->msg_type);
    if ((ifind == p2p_handlers_.end()) || !(ifind->second)) {
        CUBE_LOG_WARN(
            "HandleBroadcastMessage failed, empty handler for msg_type:%d, msg_id:%u, "
            "hop_num:%u",
            message->msg_type,
            message->msg_id,
            message->hop_num);
        return;
    }
    auto& p2p_handler = ifind->second;

    auto neighbor_table = network_manager_->GetNeighborTable(message->kadkey_prefix.Acquire<std::string>());
    if (!neighbor_table) {
        CUBE_LOG_WARN("HandleP2pNetworkMessage broadcast failed, not found neighbor table:%s of msg_id:%u",
                      HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                      message->msg_id);
        return;
    }

    do {
        // circle happens
        if (neighbor_table->GetHostNodeInfo()->Xid() == message->src_node.Acquire<std::string>()) {
            CUBE_LOG_WARN(
                "HandleP2pNetworkMessage broadcast failed(abort) for msg_type:%u, msg_id:%u hop_num:%u, "
                "circle happen, recv message send from self, src_node: %s, kadkey_prefix: %s, dest_node: %s,"
                "priority: %u, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                "asio_handler_end_time: %u, unicast_type: %u",
                message->msg_type,
                message->msg_id,
                message->hop_num,
                HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                message->priority,
                send_time,
                func_queue_end_time,
                send_packet_queue_end_time,
                asio_handler_end_time,
                message->unicast_type);

            {  // metrics
                auto label = std::make_pair("broadcast_or_unicast", "broadcast");
                CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_CIRCLE_HAPPEN_MSG_NUM, label);
            }
            // return;
            break;
        }

        // judge host in dest_node_list or not
        bool is_target = false;
        auto pro_gossip = message->gossip;
        auto& dest_node_list = pro_gossip->dest_node_list;
        for (size_t i = 0; i < dest_node_list.Size(); ++i) {
            if (dest_node_list[i].Acquire<std::string>() == neighbor_table->GetHostNodeInfo()->Xid()) {
                is_target = true;
                break;
            }
        }
        if (dest_node_list.Size() == 0) {
            is_target = true;
        }

        auto gossip_type = pro_gossip->gossip_type;
        if (gossip_type == kGossipMultilayerMulticast) {
            is_target = true;
        }

        std::shared_ptr<GossipInfo> gossip_info_ptr = nullptr;
        std::shared_ptr<GossipInfo> call_function_gossip_info_ptr = nullptr;

// add data for test call function
#ifdef CUBE_ENABLE_UT_MODE
        if (nullptr != getenv("cube_ut_add_data_for_call_function")) {
            CUBE_LOG_INFO("UT mode: add data for call function");
            gossip_->AddData(message, gossip_info_ptr);
        }
#endif

        bool been_filtered = gossip_->FilterMessage(message, gossip_info_ptr);

        if (!is_target) {
            // been filtered, then continue relay broadcast, do not call handler
            CUBE_LOG_INFO(
                "HandleP2pNetworkMessage broadcast ok for msg_type:%u, msg_id:%u hop_num:%u gossip_type:%u, "
                "been filtered or not target, src_node: %s, dest_node: %s,"
                "kadkey_prefix: %s, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                "asio_handler_end_time: %u, priority: %u, been_filtered:%u, is_target:%u",
                message->msg_type,
                message->msg_id,
                message->hop_num,
                gossip_type,
                HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                send_time,
                func_queue_end_time,
                send_packet_queue_end_time,
                asio_handler_end_time,
                message->priority,
                been_filtered,
                is_target);
        } else {
            bool call_function_not_been_filtered = call_function_gossip_->TryMarkHandlerExecuting(message);
            if (call_function_not_been_filtered) {
                // not been filtered, call handler
                auto raw_data = std::make_shared<bytes>(message->msg.Acquire<std::string>().begin(),
                                                        message->msg.Acquire<std::string>().end());
                CUBE_LOG_DEBUG(
                    "HandleP2pNetworkMessage broadcast ok for msg_type:%u, msg_id:%u, hop_num:%u , "
                    "call handler",
                    message->msg_type,
                    message->msg_id,
                    message->hop_num);

                KadKeyPrefix kadkey_prefix;
                std::memcpy(&kadkey_prefix, message->kadkey_prefix.Acquire<std::string>().data(), KADKEYPREFIX_SIZE);

                std::string src_kadkey_nid = message->src_node.Acquire<std::string>().substr(KADKEYPREFIX_SIZE);
                auto src_node = asBytes(src_kadkey_nid);

                // not been filtered
                p2p_handler(kadkey_prefix, src_node, raw_data);
                call_function_gossip_->FilterMessage(message, call_function_gossip_info_ptr);
                is_call_func_flag = true;

                {  // metrics
                    auto kadkey_prefix_label =
                        std::make_pair("kadkey_prefix", HexEncode(message->kadkey_prefix.Acquire<std::string>()));
                    CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_MSG_HOP_NUM_BROADCAST, message->hop_num, kadkey_prefix_label);
                    CETINA_HISTOGRAM_OBSERVE(K_CUBENET_MSG_HOP_BORADCAST, message->hop_num, 0, 1, 100);
                    auto label = std::make_pair("msg_type", "app-broadcast");
                    CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_MSG_TO_APP_NUM, label);
                    CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_MSG_TO_APP_SIZE, raw_data->size(), label);
                    /* zzy: here is a hot point in flame graph
                    // get rtt
                    auto route_table =
                        network_manager_->GetNeighborTable(KadKeyPrefixToString(kadkey_prefix));
                    if (route_table != nullptr) {
                        auto rtt = route_table->GetRoutePathRtt(message->src_node.Acquire<std::string>());
                        CETINA_GAUGE_SET(K_CUBENET_MSG_ROUTE_DELAY, rtt / 2);
                    }
                    */
                }
            } else {
                CUBE_LOG_INFO(
                    "HandleP2pNetworkMessage broadcast ok for msg_type:%u, msg_id:%u hop_num:%u gossip_type:%u, "
                    "been filtered or not target, src_node: %s, dest_node: %s,"
                    "kadkey_prefix: %s, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                    "asio_handler_end_time: %u, priority: %u, been_filtered:%u, is_target:%u, "
                    "call_function_not_been_filtered:%u",
                    message->msg_type,
                    message->msg_id,
                    message->hop_num,
                    gossip_type,
                    HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                    HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                    HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                    send_time,
                    func_queue_end_time,
                    send_packet_queue_end_time,
                    asio_handler_end_time,
                    message->priority,
                    been_filtered,
                    is_target,
                    call_function_not_been_filtered);
            }
        }  // end if (been_filtered || !is_target) {

        // spt/bfs circle detection
        bool circle_flag = false;
        switch (gossip_type) {
            case kGossipSimple: {
                // do not use repeated_value to detect, use hop_num
                break;
            }

            case kGossipBfs1PathTree: {
                // fall through
                break;
            }

            case kGossipShortestPathTree: {
                std::unique_lock<std::mutex> gip_lock(gossip_info_ptr->bf_mutex_);
                // why >2? because sptbfs broadcast will recv 2 repeated msg
                if (gossip_info_ptr->repeated_value_ > routing_options_.repeated_value_) {
                    // circle happen
                    CUBE_LOG_WARN(
                        "HandleP2pNetworkMessage broadcast failed(abort) for msg_type:%u, msg_id:%u hop_num:%u "
                        "gossip_type:%u, "
                        "circle happen, recv message more than two times, repeated:%u, src_node: %s, dest_node: %s,"
                        "kadkey_prefix: %s, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                        "asio_handler_end_time: %u, priority: %u, repeated_value_:%u, call_function_repeated_value:%u",
                        message->msg_type,
                        message->msg_id,
                        message->hop_num,
                        gossip_type,
                        gossip_info_ptr->repeated_value_,
                        HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                        HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                        HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                        send_time,
                        func_queue_end_time,
                        send_packet_queue_end_time,
                        asio_handler_end_time,
                        message->priority,
                        gossip_info_ptr->repeated_value_,
                        call_function_gossip_info_ptr ? call_function_gossip_info_ptr->repeated_value_ : 0);
                    {  // metrics
                        auto label = std::make_pair("broadcast_or_unicast", "broadcast");
                        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_CIRCLE_HAPPEN_MSG_NUM, label);
                    }
                    // return;
                    circle_flag = true;
                }
                break;
            }

            default: {
                break;
            }
        }
        if (circle_flag) {
            // do not relay continue
            CUBE_LOG_WARN(
                "HandleP2pNetworkMessage broadcast ok for msg_type:%u, msg_id:%u hop_num:%u gossip_type:%u, "
                "been filtered or not target, src_node: %s, dest_node: %s,"
                "kadkey_prefix: %s, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                "asio_handler_end_time: %u, priority: %u, been_filtered:%u, is_target:%u",
                message->msg_type,
                message->msg_id,
                message->hop_num,
                gossip_type,
                HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                send_time,
                func_queue_end_time,
                send_packet_queue_end_time,
                asio_handler_end_time,
                message->priority,
                been_filtered,
                is_target);
            break;
        }

        std::chrono::time_point<std::chrono::system_clock> new_now = std::chrono::system_clock::now();
        auto new_duration = new_now.time_since_epoch();
        uint32_t new_send_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(new_duration).count();
        auto new_send_time = static_cast<uint32_t>(new_send_timestamp & 0xFFFFFFFF);
        message->send_time = new_send_time;

        if (gossip_type == kGossipMultilayerMulticast) {
            gossip_->MulticastMessage(session, message, gossip_info_ptr);
        } else {
            P2pMeshType mesh_type = neighbor_table->GetMeshType();
            if ((mesh_type == P2pMeshType::kFullMesh) && (broadcast_options_.type_ != kGossipSimple)) {
                // no need relay
            } else {
                // continue relay broadcast
                gossip_->BroadcastMessage(session, message, gossip_info_ptr);
            }
        }
    } while (0);

    {  // metrics
        auto duration = Metrics::GetDurationMS(begin);
        CETINA_GAUGE_SET(K_CUBENET_MSG_RELAY_PROCESS_TIME, duration);
        CUBE_LOG_DEBUG("relay msg time duration %lf ms", duration);
    }
    {  // broadcast own

        if (send_time != 0) {
            auto msg_type = message->msg_type;
            std::string msg_kadkey_prefix = message->kadkey_prefix.Acquire<std::string>();
            std::string src_node = message->src_node.Acquire<std::string>();
            auto msg_size = message->msg.Acquire<std::string>().size();
            auto t0 = (func_queue_end_time > send_time) ? (func_queue_end_time - send_time)
                                                        : (send_time - func_queue_end_time);
            auto t1 = (send_packet_queue_end_time > func_queue_end_time)
                          ? (send_packet_queue_end_time - func_queue_end_time)
                          : (func_queue_end_time - send_packet_queue_end_time);
            auto t23 = (asio_handler_end_time > send_packet_queue_end_time)
                           ? (asio_handler_end_time - send_packet_queue_end_time)
                           : (send_packet_queue_end_time - asio_handler_end_time);
            auto t5 = Metrics::GetDurationMS(handle_before);
            auto t15 = Metrics::GetDurationMS(send_time);
            CETINA_GAUGE_SET(K_CUBENET_MSG_BROADCAST_OWN, t15);

            auto p2p_context_message = std::make_shared<types::P2pContextMessage>();
            ssz::Buffer buf{const_cast<uint8_t*>(
                                reinterpret_cast<const uint8_t*>(message->reserved1.Acquire<std::string>().data())),
                            message->reserved1.Acquire<std::string>().size()};

            if (message->reserved1.Acquire<std::string>().size() > 0) {
                auto error = ssz::SSZObjectView<types::P2pContextMessage>(buf).Unpack(*p2p_context_message, 0);
                if (error != ssz::SSZError::OK) {
                    CUBE_LOG_WARN("broadcast message p2p context ssz parse error!");
                    return;
                }
                uint64_t trace_id = p2p_context_message->trace_id;
                auto priority = p2p_context_message->priority;
                uint64_t block_height = p2p_context_message->block_height;
                uint64_t consensus_round = p2p_context_message->consensus_round;
                auto node_id = static_cast<uint16_t>(trace_id >> 48);
                auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
                auto counter = static_cast<uint32_t>(trace_id & 0xFFFFFFFF);
                CUBE_LOG_INFO(
                    "broadcast msg own log, is_call_func_flag: %u, src_node:%s, msg_id:%u, trace_id:%llu, node_id:%u, "
                    "msg_type:%u, counter:%u  priority:%u, block_height:%llu, consensus_round:%llu, kadkey_prefix:%s, "
                    "msg_size:%u, n0[%u], n1[%u], n2[%u], n3[%u], n4[%u], t0[%u], t1[%u], t23[%u], t4[%u], t5[%u], "
                    "total[%u]",
                    is_call_func_flag,
                    HexEncode(src_node).c_str(),
                    message->msg_id,
                    trace_id,
                    node_id,
                    p2p_msg_type,
                    counter,
                    priority,
                    block_height,
                    consensus_round,
                    HexEncode(msg_kadkey_prefix).c_str(),
                    msg_size,
                    send_time,
                    func_queue_end_time,
                    send_packet_queue_end_time,
                    asio_handler_end_time,
                    handle_before,
                    t0,
                    t1,
                    t23,
                    t4,
                    t5,
                    t15);
            } else {
                uint64_t trace_id = 0;
                auto priority = 0;
                uint64_t block_height = 0;
                uint64_t consensus_round = 0;
                auto node_id = 0;
                auto p2p_msg_type = 0;
                auto counter = 0;
                CUBE_LOG_INFO(
                    "broadcast msg own log, is_call_func_flag: %u, src_node:%s, msg_id:%u, trace_id:%llu, node_id:%u, "
                    "msg_type:%u, counter:%u  priority:%u, block_height:%llu, consensus_round:%llu, kadkey_prefix:%s, "
                    "msg_size:%u, n0[%u], n1[%u], n2[%u], n3[%u], n4[%u], t0[%u], t1[%u], t23[%u], t4[%u], t5[%u], "
                    "total[%u]",
                    is_call_func_flag,
                    HexEncode(src_node).c_str(),
                    message->msg_id,
                    trace_id,
                    node_id,
                    p2p_msg_type,
                    counter,
                    priority,
                    block_height,
                    consensus_round,
                    HexEncode(msg_kadkey_prefix).c_str(),
                    msg_size,
                    send_time,
                    func_queue_end_time,
                    send_packet_queue_end_time,
                    asio_handler_end_time,
                    handle_before,
                    t0,
                    t1,
                    t23,
                    t4,
                    t5,
                    t15);
            }

            std::map<std::string, std::string> own_labels;
            own_labels.insert({"src", HexEncode(src_node)});
            own_labels.insert({"dst", HexEncode(message->dest_node.Acquire<std::string>())});
            own_labels.insert({"kadkey_prefix", HexEncode(msg_kadkey_prefix)});
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_FUNC_QUEUE_OWN_WITH_DERICTION, t0, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_SEND_PACKET_QUEUE_OWN_WITH_DERICTION, t1, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_MSG_BROADCAST_t23_OWN_WITH_DERICTION, t23, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_HANDLE_PACKET_QUEUE_OWN_WITH_DERICTION, t4, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_APP_FUNC_HANDLE_OWN_WITH_DERICTION, t5, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_MSG_BROADCAST_OWN_WITH_DERICTION, t15, own_labels);

            CUBE_LOG_DEBUG(
                "broadcast msg own log, src_node:%s, msg_id:%u, msg_size:%u, msg_type:%u, kadkey_prefix:%s, n0[%u], "
                "n1[%u], n2[%u], n3[%u], n4[%u], t0[%u], t1[%u], t23[%u], t4[%u], t5[%u], total[%u]",
                HexEncode(src_node).c_str(),
                message->msg_id,
                msg_size,
                msg_type,
                HexEncode(msg_kadkey_prefix).c_str(),
                send_time,
                func_queue_end_time,
                send_packet_queue_end_time,
                asio_handler_end_time,
                handle_before,
                t0,
                t1,
                t23,
                t4,
                t5,
                t15);
        }
    }
    return;
}

void P2pNetworkImpl::HandleUnicastMessage(std::shared_ptr<DeliverSession> session,
                                          const std::shared_ptr<types::TransportMessage>& message) {
    auto begin = std::chrono::steady_clock::now();
    std::chrono::time_point<std::chrono::system_clock> handle_before_now = std::chrono::system_clock::now();
    auto handle_before_duration = handle_before_now.time_since_epoch();
    uint64_t handle_before_timestamp =
        std::chrono::duration_cast<std::chrono::milliseconds>(handle_before_duration).count();
    auto handle_before = static_cast<uint32_t>(handle_before_timestamp & 0xFFFFFFFF);
    auto send_time = message->send_time;
    auto func_queue_end_time = message->func_queue_end_time;
    auto send_packet_queue_end_time = message->send_packet_queue_end_time;
    auto asio_handler_end_time = message->asio_handler_end_time;
    auto t4 = Metrics::GetDurationMS(asio_handler_end_time);
    bool is_call_func_flag = false;

    if (IsBroadcastAddr(message->dest_node.Acquire<std::string>())) {
        return;
    }

    auto ifind = p2p_handlers_.find(message->msg_type);
    if ((ifind == p2p_handlers_.end()) || !(ifind->second)) {
        CUBE_LOG_WARN(
            "HandleUnicastMessage failed, empty handler for msg_type:%d, msg_id:%u, "
            "hop_num:%u",
            message->msg_type,
            message->msg_id,
            message->hop_num);
        return;
    }
    auto& p2p_handler = ifind->second;

    auto neighbor_table = network_manager_->GetNeighborTable(message->kadkey_prefix.Acquire<std::string>());
    if (!neighbor_table) {
        CUBE_LOG_WARN("HandleP2pNetworkMessage unicast failed, not found neighbor table:%s of msg_id:%u",
                      HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                      message->msg_id);
        return;
    }

    do {
        // circle happens
        if (neighbor_table->GetHostNodeInfo()->Xid() == message->src_node.Acquire<std::string>()) {
            CUBE_LOG_WARN(
                "HandleP2pNetworkMessage unicast failed(abort) for msg_type:%u, msg_id:%u hop_num:%u, "
                "circle happen, recv message send from self, src_node: %s, kadkey_prefix: %s, dest_node: %s,"
                "priority: %u, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                "asio_handler_end_time: %u, unicast_type: %u",
                message->msg_type,
                message->msg_id,
                message->hop_num,
                HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                message->priority,
                send_time,
                func_queue_end_time,
                send_packet_queue_end_time,
                asio_handler_end_time,
                message->unicast_type);
            {  // metrics
                auto label = std::make_pair("broadcast_or_unicast", "unicast");
                CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_CIRCLE_HAPPEN_MSG_NUM, label);
            }
            // return;
            break;
        }

        bool is_target = false;
        if (message->dest_node.Acquire<std::string>() == neighbor_table->GetHostNodeInfo()->Xid()) {
            is_target = true;
        }

        std::shared_ptr<GossipInfo> gossip_info_ptr = nullptr;
        std::shared_ptr<GossipInfo> call_function_gossip_info_ptr = nullptr;

// add data for test call function
#ifdef CUBE_ENABLE_UT_MODE
        if (nullptr != getenv("cube_ut_add_data_for_call_function")) {
            CUBE_LOG_INFO("UT mode: add data for call function");
            gossip_->AddData(message, gossip_info_ptr);
        }
#endif

        // unicast message alse add to gossip_filter
        bool been_filtered = gossip_->FilterMessage(message, gossip_info_ptr);
        if (!is_target) {
            // been filtered, then continue relay broadcast, do not call handler
            // do nothing
            CUBE_LOG_INFO(
                "HandleP2pNetworkMessage unicast ok for msg_type:%u, msg_id:%u hop_num:%u, "
                "been filtered or not target, src_node: %s, dest_node: %s,"
                "kadkey_prefix: %s, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                "asio_handler_end_time: %u, priority: %u, been_filtered:%u, is_target:%u",
                message->msg_type,
                message->msg_id,
                message->hop_num,
                HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                send_time,
                func_queue_end_time,
                send_packet_queue_end_time,
                asio_handler_end_time,
                message->priority,
                been_filtered,
                is_target);
        } else {
            // not been filtered
            bool call_function_not_been_filtered = call_function_gossip_->TryMarkHandlerExecuting(message);
            if (call_function_not_been_filtered) {
                auto raw_data = std::make_shared<bytes>(message->msg.Size());
                std::memcpy(raw_data->data(), message->msg.Data(), message->msg.Size());
                CUBE_LOG_DEBUG(
                    "HandleP2pNetworkMessage unicast ok for msg_type:%u, msg_id:%u, hop_num:%u, call handler",
                    message->msg_type,
                    message->msg_id,
                    message->hop_num);

                const auto& kadkey_prefix_bytes = message->kadkey_prefix;
                KadKeyPrefix kadkey_prefix;
                std::memcpy(&kadkey_prefix, kadkey_prefix_bytes.Data(), KADKEYPREFIX_SIZE);

                bytes src_node;
                src_node.resize(NID_SIZE);
                std::memcpy(src_node.data(), message->src_node.Data() + KADKEYPREFIX_SIZE, NID_SIZE);

                p2p_handler(kadkey_prefix, src_node, raw_data);
                is_call_func_flag = true;

                {  // metrics
                    auto kadkey_prefix_label =
                        std::make_pair("kadkey_prefix", HexEncode(message->kadkey_prefix.Acquire<std::string>()));
                    CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_MSG_HOP_NUM, message->hop_num, kadkey_prefix_label);
                    CETINA_HISTOGRAM_OBSERVE(K_CUBENET_MSG_HOP, message->hop_num, 0, 1, 100);
                    auto label = std::make_pair("msg_type", "app-unicast");
                    CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_MSG_TO_APP_NUM, label);
                    CETINA_GAUGE_ADD_WITH_LABEL(K_CUBENET_MSG_TO_APP_SIZE, raw_data->size(), label);
                    /* zzy: here is a hot point in flame graph
                    // get dst to src deley time
                    auto route_table = network_manager_->GetNeighborTable(KadKeyPrefixToString(kadkey_prefix));
                    if (route_table != nullptr) {
                        auto rtt = route_table->GetRoutePathRtt(message->src_node.Acquire<std::string>());
                        CETINA_GAUGE_SET(K_CUBENET_MSG_ROUTE_DELAY, rtt / 2);
                    }
                    */
                }
            } else {
                CUBE_LOG_WARN(
                    "HandleP2pNetworkMessage unicast ok for msg_type:%u, msg_id:%u hop_num:%u, "
                    "been filtered or not target, src_node: %s, dest_node: %s,"
                    "kadkey_prefix: %s, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                    "asio_handler_end_time: %u, priority: %u, been_filtered:%u, is_target:%u, "
                    "call_function_not_been_filtered:%u",
                    message->msg_type,
                    message->msg_id,
                    message->hop_num,
                    HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                    HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                    HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                    send_time,
                    func_queue_end_time,
                    send_packet_queue_end_time,
                    asio_handler_end_time,
                    message->priority,
                    been_filtered,
                    is_target,
                    call_function_not_been_filtered);
            }
        }  // end if (been_filtered || !is_target) {

        // spt/bfs circle detection
        bool circle_flag = false;
        switch (message->unicast_type) {
            case kUnicastBfs1PathTree: {
                // fall through
                break;
            }

            case kUnicastShortestPathTree: {
                std::unique_lock<std::mutex> gip_lock(gossip_info_ptr->bf_mutex_);
                // why >2? because sptbfs unicast will recv 2 repeated msg
                if (gossip_info_ptr->repeated_value_ > routing_options_.repeated_value_) {
                    // circle happen
                    CUBE_LOG_WARN(
                        "HandleP2pNetworkMessage unicast failed(abort) for msg_type:%u, msg_id:%u hop_num:%u, "
                        "circle happen, recv message more than two times, repeated:%u, src_node: %s,"
                        "kadkey_prefix: %s, dest_node: %s,"
                        "priority: %u, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                        "asio_handler_end_time: %u, unicast_type: %u, repeated_value: %u, "
                        "call_function_repeated_value: %u",
                        message->msg_type,
                        message->msg_id,
                        message->hop_num,
                        gossip_info_ptr->repeated_value_,
                        HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                        HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                        HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                        message->priority,
                        send_time,
                        func_queue_end_time,
                        send_packet_queue_end_time,
                        asio_handler_end_time,
                        message->unicast_type,
                        gossip_info_ptr->repeated_value_,
                        call_function_gossip_info_ptr ? call_function_gossip_info_ptr->repeated_value_ : 0);
                    {  // metrics
                        auto label = std::make_pair("broadcast_or_unicast", "unicast");
                        CETINA_COUNTER_INC_WITH_LABEL(K_CUBENET_CIRCLE_HAPPEN_MSG_NUM, label);
                    }
                    // return;
                    circle_flag = true;
                }
                break;
            }

            default: {
                break;
            }
        }  // end switch
        if (circle_flag) {
            // do not relay continue
            CUBE_LOG_INFO(
                "HandleP2pNetworkMessage unicast ok for msg_type:%u, msg_id:%u hop_num:%u, "
                "been filtered or not target, src_node: %s, dest_node: %s,"
                "kadkey_prefix: %s, send_time: %u, func_queue_end_time: %u, send_packet_queue_end_time: %u,"
                "asio_handler_end_time: %u, priority: %u, been_filtered:%u, is_target:%u",
                message->msg_type,
                message->msg_id,
                message->hop_num,
                HexEncode(message->src_node.Acquire<std::string>()).c_str(),
                HexEncode(message->dest_node.Acquire<std::string>()).c_str(),
                HexEncode(message->kadkey_prefix.Acquire<std::string>()).c_str(),
                send_time,
                func_queue_end_time,
                send_packet_queue_end_time,
                asio_handler_end_time,
                message->priority,
                been_filtered,
                is_target);
            break;
        }

        if (message->dest_node.Acquire<std::string>() != neighbor_table->GetHostNodeInfo()->Xid()) {
            std::chrono::time_point<std::chrono::system_clock> new_now = std::chrono::system_clock::now();
            auto new_duration = new_now.time_since_epoch();
            uint32_t new_send_timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(new_duration).count();
            auto new_send_time = static_cast<uint32_t>(new_send_timestamp & 0xFFFFFFFF);
            message->send_time = new_send_time;
            neighbor_table->SendToClosestNode(message);
            {  // metrics
                auto duration = Metrics::GetDurationMS(begin);
                CETINA_GAUGE_SET(K_CUBENET_MSG_RELAY_PROCESS_TIME, duration);
                CUBE_LOG_DEBUG("relay msg time duration %lf ms", duration);
            }
        }
    } while (0);

    {  // unicast own
        if (send_time != 0) {
            auto msg_type = message->msg_type;
            std::string msg_kadkey_prefix = message->kadkey_prefix.Acquire<std::string>();
            std::string src_node = message->src_node.Acquire<std::string>();
            auto msg_size = message->msg.Acquire<std::string>().size();
            auto t0 = (func_queue_end_time > send_time) ? (func_queue_end_time - send_time)
                                                        : (send_time - func_queue_end_time);
            auto t1 = (send_packet_queue_end_time > func_queue_end_time)
                          ? (send_packet_queue_end_time - func_queue_end_time)
                          : (func_queue_end_time - send_packet_queue_end_time);
            auto t23 = (asio_handler_end_time > send_packet_queue_end_time)
                           ? (asio_handler_end_time - send_packet_queue_end_time)
                           : (send_packet_queue_end_time - asio_handler_end_time);
            auto t5 = Metrics::GetDurationMS(handle_before);
            auto t15 = Metrics::GetDurationMS(send_time);
            CETINA_GAUGE_SET(K_CUBENET_MSG_UNICAST_OWN, t15);

            const auto& p2p_msg_str = message->reserved1;
            auto p2p_context_message = std::make_shared<types::P2pContextMessage>();
            ssz::Buffer buf{
                const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(p2p_msg_str.Acquire<std::string>().data())),
                p2p_msg_str.Acquire<std::string>().size()};

            if (p2p_msg_str.Acquire<std::string>().size() > 0) {
                auto error = ssz::SSZObjectView<types::P2pContextMessage>(buf).Unpack(*p2p_context_message, 0);
                if (error != ssz::SSZError::OK) {
                    CUBE_LOG_ERROR("unicast message p2p context ssz parse error!");
                    return;
                }
                uint64_t trace_id = p2p_context_message->trace_id;
                auto priority = p2p_context_message->priority;
                uint64_t block_height = p2p_context_message->block_height;
                uint64_t consensus_round = p2p_context_message->consensus_round;
                auto node_id = static_cast<uint16_t>(trace_id >> 48);
                auto p2p_msg_type = static_cast<uint16_t>((trace_id >> 32) & 0xFFFF);
                auto counter = static_cast<uint32_t>(trace_id & 0xFFFFFFFF);
                CUBE_LOG_INFO(
                    "unicast msg own log, is_call_func_flag: %u, src_node:%s, msg_id:%u, trace_id:%llu, node_id:%u, "
                    "msg_type:%u, counter:%u  priority:%u, block_height:%llu, consensus_round:%llu, kadkey_prefix:%s, "
                    "msg_size:%u, n0[%u], n1[%u], n2[%u], n3[%u], n4[%u], t0[%u], t1[%u], t23[%u], t4[%u], t5[%u], "
                    "total[%u]",
                    is_call_func_flag,
                    HexEncode(src_node).c_str(),
                    message->msg_id,
                    trace_id,
                    node_id,
                    p2p_msg_type,
                    counter,
                    priority,
                    block_height,
                    consensus_round,
                    HexEncode(msg_kadkey_prefix).c_str(),
                    msg_size,
                    send_time,
                    func_queue_end_time,
                    send_packet_queue_end_time,
                    asio_handler_end_time,
                    handle_before,
                    t0,
                    t1,
                    t23,
                    t4,
                    t5,
                    t15);
            } else {
                uint64_t trace_id = 0;
                auto priority = 0;
                uint64_t block_height = 0;
                uint64_t consensus_round = 0;
                auto node_id = 0;
                auto p2p_msg_type = 0;
                auto counter = 0;
                CUBE_LOG_INFO(
                    "unicast msg own log, is_call_func_flag: %u, src_node:%s, msg_id:%u, trace_id:%llu, node_id:%u, "
                    "msg_type:%u, counter:%u  priority:%u, block_height:%llu, consensus_round:%llu, kadkey_prefix:%s, "
                    "msg_size:%u, n0[%u], n1[%u], n2[%u], n3[%u], n4[%u], t0[%u], t1[%u], t23[%u], t4[%u], t5[%u], "
                    "total[%u]",
                    is_call_func_flag,
                    HexEncode(src_node).c_str(),
                    message->msg_id,
                    trace_id,
                    node_id,
                    p2p_msg_type,
                    counter,
                    priority,
                    block_height,
                    consensus_round,
                    HexEncode(msg_kadkey_prefix).c_str(),
                    msg_size,
                    send_time,
                    func_queue_end_time,
                    send_packet_queue_end_time,
                    asio_handler_end_time,
                    handle_before,
                    t0,
                    t1,
                    t23,
                    t4,
                    t5,
                    t15);
            }

            std::map<std::string, std::string> own_labels;
            own_labels.insert({"src", HexEncode(src_node)});
            own_labels.insert({"dst", HexEncode(message->dest_node.Acquire<std::string>())});
            own_labels.insert({"kadkey_prefix", HexEncode(msg_kadkey_prefix)});

            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_FUNC_QUEUE_OWN_WITH_DERICTION, t0, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_SEND_PACKET_QUEUE_OWN_WITH_DERICTION, t1, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_MSG_UNICAST_t23_OWN_WITH_DERICTION, t23, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_HANDLE_PACKET_QUEUE_OWN_WITH_DERICTION, t4, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_APP_FUNC_HANDLE_OWN_WITH_DERICTION, t5, own_labels);
            CETINA_GAUGE_SET_WITH_LABELS(K_CUBENET_MSG_UNICAST_OWN_WITH_DERICTION, t15, own_labels);

            CUBE_LOG_DEBUG(
                "unicast msg own log, src_node:%s, msg_id:%u, msg_size:%u, "
                "msg_type:%u, kadkey_prefix:%s, n0[%u], n1[%u], n2[%u], "
                "n3[%u], n4[%u], t0[%u], t1[%u], t23[%u], t4[%u], t5[%u], total[%u]",
                HexEncode(src_node).c_str(),
                message->msg_id,
                msg_size,
                msg_type,
                HexEncode(msg_kadkey_prefix).c_str(),
                send_time,
                func_queue_end_time,
                send_packet_queue_end_time,
                asio_handler_end_time,
                handle_before,
                t0,
                t1,
                t23,
                t4,
                t5,
                t15);
        }
    }

    return;
}

void P2pNetworkImpl::MonitorConnectionDegree() {
    auto table_sizes = network_manager_->GetAllNeighborTableSize();
    for (const auto& t : table_sizes) {
        auto label = std::make_pair("kadkey_prefix", HexEncode(t.first));
        CETINA_GAUGE_SET_WITH_LABEL(K_CUBENET_NODE_CONNECTION_NUM, t.second, label);  // connection count
        CETINA_HISTOGRAM_OBSERVE(K_CUBENET_CONNECTION_DEGREE,
                                 t.second,
                                 1,
                                 1,
                                 K_MAX_CONNECTION_DEGREE);  // connect degree histogram
    }
    monitor_metrics_timer_->ExpiresAfter(std::chrono::milliseconds(10000));
    monitor_metrics_timer_->AsyncWait(std::bind(&P2pNetworkImpl::MonitorConnectionDegree, this));
}

bool P2pNetworkImpl::CheckNodeExistAndReachable(const std::string& nid) const {
#ifdef CUBE_ENABLE_UT_MODE
    std::cerr << "UT mode: begin for " << __func__ << std::endl;
    if (nullptr != getenv("cube_ut_force_exception_CheckNodeExistAndReachable")) {
        std::cerr << "UT mode: will raise exception for " << __func__ << std::endl;
        throw std::runtime_error("ERROR_UT_THROW");
    }
#endif
    auto tb_list = network_manager_->GetAllNeighborTable();
    for (const auto& table : tb_list) {
        if (table->CheckNodeExistAndReachable(nid)) {
            return true;
        }
    }

    return false;
}

CubenetOptions P2pNetworkImpl::GetCubenetOptions() {
    return cubenet_options_;
}

bool P2pNetworkImpl::ModifyConfig(const std::map<std::string, std::string>& new_config_map) {
    auto ifind = new_config_map.find("cubenet.p2p.connection_options.heartbeat_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.connection_options.heartbeat_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.heartbeat_interval_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.connection_options.heartbeat_interval:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.check_srtt_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR(
                "cubenet.p2p.connection_options.check_srtt_interval out of "
                "range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.check_srtt_interval_ = uint_value;
        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.connection_options.connection_check_interval:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.connection_check_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR(
                "cubenet.p2p.connection_options.connection_check_interval out of "
                "range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.connection_check_interval_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.connection_options.connection_check_interval:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.findnode_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.routing_options.findnode_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.findnode_interval_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.routing_options.findnode_interval:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.pingnode_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.routing_options.pingnode_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.pingnode_interval_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.routing_options.pingnode_interval:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.max_in_degree_nodes");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.routing_options.max_in_degree_nodes out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.max_in_degree_nodes_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.routing_options.max_in_degree_nodes:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.max_out_degree_nodes");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.routing_options.max_out_degree_nodes out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.max_out_degree_nodes_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.routing_options.max_out_degree_nodes:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.repeated_value");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.routing_options.repeated_value out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        uint32_t old_value = routing_options_.repeated_value_;
        routing_options_.repeated_value_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.routing_options.repeated_value from %u to %u",
                      old_value,
                      uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.srtt_policy");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.connection_options.srtt_policy out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.srtt_policy_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.connection_options.srtt_policy:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.max_client_connection_size");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.connection_options.max_client_connection_size out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.max_client_connection_size_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.connection_options.max_client_connection_size:%u",
                      uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.max_server_connection_size");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.connection_options.max_server_connection_size out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.max_server_connection_size_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.connection_options.max_server_connection_size:%u",
                      uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.max_connection_factor");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.connection_options.max_connection_factor out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.max_connection_factor_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.connection_options.max_connection_factor:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.neighbor_check_interval");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.routing_options.neighbor_check_interval out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.neighbor_check_interval_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.routing_options.neighbor_check_interval:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.routing_options.neighbor_check_expire_time");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.routing_options.neighbor_check_expire_time out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        routing_options_.neighbor_check_expire_time_ = uint_value;

        CUBE_LOG_INFO("modifyconfig ok, reset cubenet.p2p.routing_options.neighbor_check_expire_time:%u", uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.connection_options.heartbeat_lost_count");
    if (ifind != new_config_map.end()) {
        auto value = std::stoul(ifind->second);
        // Check if the converted value fits into uint32_t
        if (value > std::numeric_limits<uint32_t>::max()) {
            CUBE_LOG_ERROR("cubenet.p2p.connection_options.heartbeat_lost_count out of range for uint32_t");
            return false;
        }
        uint32_t uint_value = static_cast<uint32_t>(value);
        connection_options_.heartbeat_lost_count_ = uint_value;

        CUBE_LOG_INFO(
            "modifyconfig ok, reset cubenet.p2p.connection_options.heartbeat_lost_count:%u, and "
            "reset timeout for all sessions of all delivers",
            uint_value);
    }

    ifind = new_config_map.find("cubenet.p2p.broadcast_options.strategy");
    if (ifind != new_config_map.end()) {
        auto strategy = ifind->second;
        if (strategy == "spt") {
            broadcast_options_.type_ = kGossipShortestPathTree;
        } else if (strategy == "bfs1") {
            broadcast_options_.type_ = kGossipBfs1PathTree;
        } else if (strategy == "bfs2") {
            broadcast_options_.type_ = kGossipBfs2PathTree;
        } else if (strategy == "bfs3") {
            broadcast_options_.type_ = kGossipBfs3PathTree;
        } else if (strategy == "sptbfs") {
            broadcast_options_.type_ = kGossipShortestBfsPathTree;
        } else if (strategy == "simple") {
            broadcast_options_.type_ = kGossipSimple;
        } else {
            CUBE_LOG_WARN("Invalid broadcast_options.stategy %s", strategy.c_str());
            return false;
        }
        CUBE_LOG_INFO("gossipcore modifyconfig ok, reset cubenet.p2p.broadcast_options.strategy:%s", strategy);

    }  // end ifind()

    ifind = new_config_map.find("cubenet.admin.permit_remote_debug");
    if (ifind != new_config_map.end()) {
        auto value = ifind->second;
        if (value == std::string("true")) {
            cubenet_options_.admin_options_.permit_remote_debug_ = true;
        } else if (value == std::string("false")) {
            cubenet_options_.admin_options_.permit_remote_debug_ = false;
        } else {
            CUBE_LOG_WARN("cubenet.admin.permit_remote_debug value is not true or false");
            return false;
        }
        CUBE_LOG_INFO("cubenet.admin.permit_remote_debug value is %s", value.c_str());
    }

    ifind = new_config_map.find("cubenet.admin.permit_remote_query");
    if (ifind != new_config_map.end()) {
        auto value = ifind->second;
        if (value == std::string("true")) {
            cubenet_options_.admin_options_.permit_remote_query_ = true;
        } else if (value == std::string("false")) {
            cubenet_options_.admin_options_.permit_remote_query_ = false;
        } else {
            CUBE_LOG_WARN("cubenet.admin.permit_remote_query value is not true or false");
            return false;
        }
        CUBE_LOG_INFO("cubenet.admin.permit_remote_query value is %s", value.c_str());
    }

    return true;
}

bp::ptree P2pNetworkImpl::GetBpCubenetOptions() {
    bp::ptree tree;
    CubenetOptions& options = cubenet_options_;
    tree.put("disable_tls_cert", options.disable_tls_cert_);
    tree.put("enable_compress", options.enable_compress_);
    tree.put("compress_size_limit", options.compress_size_limit_);
    tree.put("compress_type", options.compress_type_);
    tree.put("max_message_size", options.max_message_size_);
    tree.put("handler_thread_cnt", options.handler_thread_cnt_);
    tree.put("worker_thread_cnt", options.worker_thread_cnt_);
    tree.put("inner_worker_thread_cnt", options.inner_worker_thread_cnt_);
    tree.put("private_key_file", options.private_key_file_);
    tree.put("key_passwd", options.key_passwd_);
    tree.put("noise_cipher_suite", options.noise_cipher_suite_);
    tree.put("loadcache_nodes", options.loadcache_nodes_);
    tree.put("permit_remote_debug", options.admin_options_.permit_remote_debug_);
    tree.put("permit_remote_query", options.admin_options_.permit_remote_query_);

    bp::ptree seeds_array;
    for (const auto& seed : options.seeds_options_.seeds_) {
        bp::ptree item;
        item.put("ip", seed.endpoints_[0].ip_);
        item.put("port", seed.endpoints_[0].port_);
        item.put("protocol", seed.endpoints_[0].protocol_);
        item.put("nid", seed.nid_);
        seeds_array.push_back(std::make_pair("", item));
    }
    tree.add_child("seeds", seeds_array);

    bp::ptree hosts_array;
    for (const auto& host : options.host_options_.addresses_) {
        bp::ptree item;
        item.put("ip", host.local_address_.ip_);
        item.put("port", host.local_address_.port_);
        item.put("protocol", host.local_address_.protocol_);
        hosts_array.push_back(std::make_pair("", item));
    }
    tree.add_child("host_configs", hosts_array);

    bp::ptree servers_array;
    for (const auto& server : options.admin_options_.http_server_) {
        bp::ptree item;
        item.put("server_ip", server.server_ip_);
        item.put("server_port", server.server_port_);
        item.put("status", server.status_);
        servers_array.push_back(std::make_pair("", item));
    }
    tree.add_child("http_servers", servers_array);

    bp::ptree connection_options_array;
    connection_options_array.put("heartbeat_interval", options.connection_options_.heartbeat_interval_);
    connection_options_array.put("heartbeat_lost_count", options.connection_options_.heartbeat_lost_count_);
    connection_options_array.put("connection_check_interval", options.connection_options_.connection_check_interval_);
    connection_options_array.put("max_connect_retry_count", options.connection_options_.max_connect_retry_count_);
    connection_options_array.put("check_srtt_interval", options.connection_options_.check_srtt_interval_);
    connection_options_array.put("metirc_network_interval", options.connection_options_.metirc_network_interval_);
    connection_options_array.put("srtt_policy", static_cast<uint32_t>(options.connection_options_.srtt_policy_));
    connection_options_array.put("p2p_mesh_type", static_cast<uint32_t>(options.connection_options_.p2p_mesh_type_));
    connection_options_array.put("max_priority", static_cast<uint32_t>(options.connection_options_.max_priority_));
    connection_options_array.put("enable_dropnode", options.connection_options_.enable_dropnode);
    connection_options_array.put("black_list_expire_time", options.connection_options_.black_list_expire_time_);
    connection_options_array.put("prefer_keep_connect_seeds", options.connection_options_.prefer_keep_connect_seeds_);
    connection_options_array.put("max_find_node_ip_cnt", options.connection_options_.max_find_node_ip_cnt_);
    connection_options_array.put("get_remote_ip_from_connection",
                                 options.connection_options_.get_remote_ip_from_connection_);
    connection_options_array.put("ignore_seeds", options.connection_options_.ignore_seeds_);
    connection_options_array.put("network_access_verify", options.connection_options_.network_access_verify_);
    connection_options_array.put("max_client_connection_size", options.connection_options_.max_client_connection_size_);
    connection_options_array.put("max_server_connection_size", options.connection_options_.max_server_connection_size_);
    connection_options_array.put("max_connection_factor", options.connection_options_.max_connection_factor_);
    bp::ptree zombie_action_tree;
    zombie_action_tree.put("zombie_action",
                           static_cast<uint32_t>(options.connection_options_.zombie_session_options_.zombie_action_));
    zombie_action_tree.put("max_session_idle_time",
                           options.connection_options_.zombie_session_options_.max_session_idle_time_);
    zombie_action_tree.put("all_stat_session_check_interval",
                           options.connection_options_.zombie_session_options_.all_stat_session_check_interval_);
    connection_options_array.add_child("zombie_session_options", zombie_action_tree);
    bp::ptree version_tree;
    version_tree.put("app_version", options.connection_options_.version_info_.app_version_);
    version_tree.put("spec_version", options.connection_options_.version_info_.spec_version_);
    connection_options_array.add_child("version_info", version_tree);
    tree.add_child("connection_options", connection_options_array);

    bp::ptree memory_options_tree;
    memory_options_tree.put("max_mem_limit", options.memory_options_.max_mem_limit_);
    memory_options_tree.put("min_one_channel_mem_limit", options.memory_options_.min_one_channel_mem_limit_);
    memory_options_tree.put("min_one_channel_mem_limit_step_percentage",
                            options.memory_options_.min_one_channel_mem_limit_step_percentage_);
    memory_options_tree.put("read_mem_limit_percentage", options.memory_options_.read_mem_limit_percentage_);
    tree.add_child("memory_options", memory_options_tree);

    bp::ptree routing_options_tree;
    routing_options_tree.put("p2p_mesh_type", static_cast<uint32_t>(options.routing_options_.p2p_mesh_type_));
    routing_options_tree.put("bootstrap_interval", options.routing_options_.bootstrap_interval_);
    routing_options_tree.put("findnode_interval", options.routing_options_.findnode_interval_);
    routing_options_tree.put("pingnode_interval", options.routing_options_.pingnode_interval_);
    routing_options_tree.put("pingnode_begin_wait", options.routing_options_.pingnode_begin_wait_);
    routing_options_tree.put("pingnode_wait_max_cnt", options.routing_options_.pingnode_wait_max_cnt_);
    routing_options_tree.put("routing_exchange_interval", options.routing_options_.routing_exchange_interval_);
    routing_options_tree.put("routing_calculate_interval", options.routing_options_.routing_calculate_interval_);
    routing_options_tree.put("routing_check_dijkstra_interval",
                             options.routing_options_.routing_check_dijkstra_interval_);
    routing_options_tree.put("max_in_degree_nodes", options.routing_options_.max_in_degree_nodes_);
    routing_options_tree.put("max_out_degree_nodes", options.routing_options_.max_out_degree_nodes_);
    routing_options_tree.put("find_nodes_step_size", options.routing_options_.find_nodes_step_size_);
    routing_options_tree.put("boot_max_nodes", options.routing_options_.boot_max_nodes_);
    routing_options_tree.put("find_node_policy", static_cast<uint32_t>(options.routing_options_.find_node_policy_));
    routing_options_tree.put("findnode_limit_size", options.routing_options_.findnode_limit_size_);
    routing_options_tree.put("max_hop_num", options.routing_options_.max_hop_num_);
    routing_options_tree.put("repeated_value", options.routing_options_.repeated_value_);
    routing_options_tree.put("update_endpoint_node_size", options.routing_options_.update_endpoint_node_size_);
    routing_options_tree.put("neighbor_check_interval", options.routing_options_.neighbor_check_interval_);
    routing_options_tree.put("neighbor_check_expire_time", options.routing_options_.neighbor_check_expire_time_);
    tree.add_child("routing_options", routing_options_tree);

    bp::ptree unicast_options_tree;
    unicast_options_tree.put("strategy", static_cast<uint32_t>(options.unicast_options_.type_));
    tree.add_child("unicast_options", unicast_options_tree);

    bp::ptree broadcast_options_tree;
    broadcast_options_tree.put("strategy", static_cast<uint32_t>(options.broadcast_options_.type_));
    bp::ptree simple_options_tree;
    simple_options_tree.put("bloom_filter_element_num",
                            options.broadcast_options_.simple_broadcast_.bloom_filter_element_num_);
    simple_options_tree.put("bloom_filter_false_positive_rate",
                            options.broadcast_options_.simple_broadcast_.bloom_filter_false_positive_rate_);
    simple_options_tree.put("next_relay_num", options.broadcast_options_.simple_broadcast_.next_relay_num_);
    broadcast_options_tree.add_child("simple", simple_options_tree);
    bp::ptree multicast_options_tree;
    multicast_options_tree.put("relay_repeat_count", options.broadcast_options_.mul_multicast_.relay_repeat_count_);
    broadcast_options_tree.add_child("multicast", multicast_options_tree);
    tree.add_child("broadcast_options", broadcast_options_tree);

    bp::ptree metrics_config_tree;
    metrics_config_tree.put("cetina_enable", options.metrics_options_.cetina_enable_);
    metrics_config_tree.put("cetina_job_name", options.metrics_options_.cetina_job_name_);
    metrics_config_tree.put("cetina_remote_host", options.metrics_options_.cetina_remote_host_);
    tree.add_child("metrics_config", metrics_config_tree);
    return tree;
}

CubeAdminPtr P2pNetworkImpl::GetCubeAdmin() const {
    return cube_admin_;
}

}  // namespace cubenet
