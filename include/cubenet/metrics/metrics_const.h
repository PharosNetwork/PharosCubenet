// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#pragma once

const uint32_t K_MAX_CONNECTION_DEGREE = 50;

const std::string K_CUBENET_INBOUND_PKG_NUM("cubenet_inbound_pkg_num");
const std::string K_CUBENET_INBOUND_PKG_SIZE("cubenet_inbound_pkg_size");
const std::string K_CUBENET_INBOUND_SAVED_PKG_SIZE("cubenet_inbound_saved_pkg_size");
const std::string K_CUBENET_INBOUND_RAW_PKG_SIZE("cubenet_inbound_raw_pkg_size");
const std::string K_CUBENET_INBOUND_COMPRESSION_RATIO("cubenet_inbound_uncompression_ratio");
const std::string K_CUBENET_OUTBOUND_PKG_NUM("cubenet_outbound_pkg_num");
const std::string K_CUBENET_OUTBOUND_PKG_SIZE("cubenet_outbound_pkg_size");
const std::string K_CUBENET_OUTBOUND_COMPRESSION_RATIO("cubenet_outbound_compression_ratio");
const std::string K_CUBENET_OUTBOUND_SAVED_PKG_SIZE("cubenet_outbound_saved_pkg_size");
const std::string K_CUBENET_OUTBOUND_RAW_PKG_SIZE("cubenet_outbound_raw_pkg_size");
const std::string K_CUBENET_OUTBOUND_NOISE_ENCRYPT_RATIO("cubenet_outbound_noise_encrypt_ratio");
const std::string K_CUBENET_INBOUND_NOISE_DECRYPT_RATIO("cubenet_inbound_noise_decrypt_ratio");
const std::string K_CUBENET_ADD_NETWORK_DURATION("cubenet_add_network_duration");
const std::string K_CUBENET_NODE_CONNECTION_NUM("cubenet_node_connection_num");
const std::string K_CUBENET_NODE_CONNECTION_INOUT_DEGREE_NUM("cubenet_node_connection_inout_degree_num");
const std::string K_CUBENET_CONNECTION_DEGREE("cubenet_connection_degree");  // histogram
const std::string K_CUBENET_MSG_HOP("cubenet_msg_hop");                      // histogram unicast
const std::string K_CUBENET_MSG_HOP_NUM("cubenet_msg_hop_num");
const std::string K_CUBENET_MSG_HOP_BORADCAST("cubenet_msg_hop_broadcast");  // histogram broadcast
const std::string K_CUBENET_MSG_HOP_NUM_BROADCAST("cubenet_msg_hop_num_broadcast");
const std::string K_CUBENET_MSG_RELAY_PROCESS_TIME("cubenet_msg_relay_process_time");
const std::string K_CUBENET_MSG_TO_APP_NUM("cubenet_to_app_msg_num");
const std::string K_CUBENET_MSG_TO_APP_SIZE("cubenet_to_app_msg_size");
const std::string K_CUBENET_MSG_UNICAST_OWN("cubenet_msg_unicast_own");
const std::string K_CUBENET_MSG_UNICAST_OWN_WITH_DERICTION("cubenet_msg_unicast_own_with_deriction");
const std::string K_CUBENET_MSG_UNICAST_t23_OWN_WITH_DERICTION("cubenet_msg_unicast_t23_own_with_deriction");
const std::string K_CUBENET_MSG_BROADCAST_OWN("cubenet_msg_broadcast_own");
const std::string K_CUBENET_MSG_BROADCAST_OWN_WITH_DERICTION("cubenet_msg_broadcast_own_with_deriction");
const std::string K_CUBENET_MSG_BROADCAST_t23_OWN_WITH_DERICTION("cubenet_msg_broadcast_t23_own_with_deriction");
const std::string K_CUBENET_NODE_AVG_SRTT_OUT("cubenet_node_avg_srtt_out");
const std::string K_CUBENET_NODE_AVG_SRTT_INOUT("cubenet_node_avg_srtt_inout");
const std::string K_CUBENET_ROUTE_RTT("cubenet_route_rtt");
const std::string K_CUBENET_MSG_ROUTE_DELAY("cubenet_msg_route_delay");
const std::string K_CUBENET_ROUTING_EXCHANGE_SYNC_EVENT(
    "cubenet_routing_exchange_sync_event");                                   // send kRoutingExchangeSyncMessage times
const std::string K_CUBENET_CONN_APP_NODES_NUM("cubenet_conn_app_nodes");     // app_nodes size
const std::string K_CUBENET_CONN_ALL_NODES_NUM("cubenet_conn_all_nodes");     // all_nodes size
const std::string K_CUBENET_CONN_WAIT_CONN_NUM("cubenet_conn_waiting_conn");  // waiting connect size
const std::string K_CUBENET_CONN_WAIT_REMOVE_NUM("cubenet_conn_waiting_remove");  // waiting remove size
const std::string K_CUBENET_CONN_WAIT_UP_NUM("cubenet_conn_waiting_up");          // waiting up size
const std::string K_CUBENET_CONN_WAIT_DOWN_NUM("cubenet_conn_waiting_down");      // waiting down size
const std::string K_CUBENET_CONN_FAILED_PING_NUM("cubenet_conn_failed_ping");     // failed ping size
const std::string K_CUBENET_CONN_WORKING_CONN_NUM("cubenet_conn_working_conn");   // working conn size
const std::string K_CUBENET_CONN_BLACK_LIST_NODES_NUM("cubenet_conn_black_list_nodes_num");
const std::string K_CUBENET_CONN_DELIVER_NUM("cubenet_conn_deliver");  // all deliver size

const std::string K_CUBENET_MSG_SIZE("cubenet_msg_size");  // current msg size

const std::string K_CUBENET_UNICAST_OWN("cubenet_unicast_own");                // unicast own
const std::string K_CUBENET_BROADCAST_OWN("cubenet_broadcast_own");            // broadcast own
const std::string K_CUBENET_UNICAST_MSG_RATE("cubenet_unicast_msg_rate");      // unicast msg rate
const std::string K_CUBENET_BROADCAST_MSG_RATE("cubenet_broadcast_msg_rate");  // broadcast msg rate

const std::string K_CUBENET_BROADCAST_SINGLE_OWN("cubenet_broadcast_single_own");  // broadcast own single msg
const std::string K_CUBENET_BROADCAST_SINGLE_MSG_RATE(
    "cubenet_broadcast_single_msg_rate");  // broadcast rate single msg

const std::string K_CUBENET_FUNC_QUEUE_OWN("cubenet_func_queue_own");  // cubenet func queue end_time
const std::string K_CUBENET_FUNC_QUEUE_OWN_WITH_DERICTION(
    "cubenet_func_queue_own_with_deriction");                                        // cubenet func queue end_time
const std::string K_CUBENET_SEND_PACKET_QUEUE_OWN("cubenet_send_packet_queue_own");  // cubenet packet queue end time
const std::string K_CUBENET_SEND_PACKET_QUEUE_OWN_WITH_DERICTION(
    "cubenet_send_packet_queue_own_with_deriction");  // cubenet packet queue end time
const std::string K_CUBENET_CURRENT_PACKET_QUEUE_SIZE(
    "cubenet_current_packet_queue_size");  // cubenet current packet queue size
const std::string K_CUBENET_HANDLE_PACKET_QUEUE_OWN(
    "cubenet_handle_packet_queue_own");  // cubenet current packet queue size
const std::string K_CUBENET_HANDLE_PACKET_QUEUE_OWN_WITH_DERICTION(
    "cubenet_handle_packet_queue_own_with_deriction");                   // cubenet current packet queue size
const std::string K_CUBENET_ASIO_HANDLE_OWN("cubenet_asio_handle_own");  // cubenet asio handle own

const std::string K_CUBENET_APP_FUNC_HANDLE_OWN_WITH_DERICTION(
    "cubenet_app_func_handle_own_with_deriction");  // cubenet app function handle own

const std::string K_CUBENET_ALL_CONNECTION_NUM("cubenet_all_connection_num");    // cubenet all connection num
const std::string K_CUBENET_FAIL_CONNECTION_NUM("cubenet_fail_connection_num");  // cubenet fail connection num
const std::string K_CUBENET_PROCESS_IS_ALIVE("cubenet_process_is_alive");        // cubenet process is alive

const std::string K_CUBENET_INNER_WORKER_THREAD_TASKS_NUM(
    "cubenet_inner_worker_thread_tasks_num");  // cubenet inner worker thread tasks num
const std::string K_CUBENET_WORKER_THREAD_TASKS_NUM(
    "cubenet_worker_thread_tasks_num");  // cubenet worker thread tasks num
const std::string K_CUBENET_HADLER_THREAD_TASKS_NUM(
    "cubenet_handler_thread_tasks_num");  // cubenet handler thread tasks num

// p2p node
const std::string K_P2P_NODE_TRANSACTION_MSG_MAP_SIZE("p2p_node_transaction_msg_map_size");
const std::string K_P2P_NODE_PROPOSAL_MSG_MAP_SIZE("p2p_node_proposal_msg_map_size");
const std::string K_P2P_NODE_FST_VOTE_MSG_MAP_SIZE("p2p_node_fst_vote_msg_map_size");
const std::string K_P2P_NODE_SCD_VOTE_MSG_MAP_SIZE("p2p_node_scd_vote_msg_map_size");
const std::string K_P2P_NODE_THD_VOTE_MSG_MAP_SIZE("p2p_node_thd_vote_msg_map_size");
const std::string K_P2P_NODE_NODE_BLOCKHEIGHT("p2p_node_node_blockheight");
const std::string K_P2P_NODE_NODE_TRANSACTION_NOT_FOUND_NUM("p2p_node_transaction_not_find_num");
const std::string K_P2P_NODE_FETCH_TRANSACTION_REQ_NUM("p2p_node_fetch_transaction_req_num");
const std::string K_P2P_NODE_FETCH_TRANSACTION_RSP_NUM("p2p_node_fetch_transaction_rsp_num");

const std::string K_P2P_NODE_EXEC_STATE("p2p_node_exec_state");
const std::string K_P2P_NODE_RECV_STATE("p2p_node_recv_state");

const std::string K_CUBENET_MAX_HOP_NUM_MSG_NUM("cubenet_max_hop_num_msg_num");  // cubenet max_hop_num message num
const std::string K_CUBENET_NOISE_HANDSHAKE_FAILED_NUM("cubenet_noise_handshake_failed_num");
const std::string K_CUBENET_CHANNEL_DISCONNECT_NUM("cubenet_channel_disconnect_num");
const std::string K_CUBENET_TCP_READ_WRITE_ERROR_NUM("cubenet_tcp_read_write_error_num");
const std::string K_CUBENET_NOISE_ENCRYPT_DECRYPT_ERROR_NUM("cubenet_noise_encrypt_decrypt_error_num");
const std::string K_CUBENET_UNICAST_BROADCAST_FAILED_NUM("cubenet_unicast_broadcast_failed_num");
const std::string K_CUBENET_SESSION_ONERROR_NUM("cubenet_session_onerror_num");
const std::string K_CUBENET_HANDSHAKE_UPDATE_SESSION_NUM("cubenet_handshake_update_session_num");
const std::string K_CUBENET_SESSION_WITH_PRIORITY_EXIST("cubenet_session_with_priority_exist");
const std::string K_CUBENET_SESSION_WITH_PRIORITY_USING("cubenet_session_with_priority_using");
const std::string K_CUBENET_ACCEPT_NUM("cubenet_accept_num");
const std::string K_CUBENET_HEARTBEAT_TIMEOUT_NUM("cubenet_heartbeat_timeout_num");
const std::string K_CUBENET_QUERY_ROUTE_FAILED_NUM("cubenet_query_route_failed_num");
const std::string K_CUBENET_CHANNEL_CREATE_NUM("cubenet_channel_create_num");
const std::string K_CUBENET_CHANNEL_DELETE_NUM("cubenet_channel_delete_num");
const std::string K_CUBENET_CHANNEL_EXIST_NUM("cubenet_channel_exist_num");
const std::string K_CUBENET_SESSION_CREATE_NUM("cubenet_session_create_num");
const std::string K_CUBENET_SESSION_DELETE_NUM("cubenet_session_delete_num");
const std::string K_CUBENET_SESSION_EXIST_NUM("cubenet_session_exist_num");
const std::string K_CUBENET_DELIVER_CREATE_NUM("cubenet_deliver_create_num");
const std::string K_CUBENET_DELIVER_DELETE_NUM("cubenet_deliver_delete_num");
const std::string K_CUBENET_DELIVER_EXIST_NUM("cubenet_deliver_exist_num");
const std::string K_CUBENET_ZOMBIE_SESSION_NUM("cubenet_zombie_session_num");

const std::string K_CUBENET_TCP_TX_QUEUE_NUM("cubenet_tcp_tx_queue_num");      // cubenet tcp connection count
const std::string K_CUBENET_TCP_RX_QUEUE_NUM("cubenet_tcp_rx_queue_num");      // cubenet tcp connection count
const std::string K_CUBENET_TCP_RETRANS_NUM("cubenet_tcp_retrans_num");        // cubenet tcp connection count
const std::string K_CUBENET_TCP_CONNECTION_NUM("cubenet_tcp_connection_num");  // cubenet tcp connection count
/* available TCP status, which will be appended to
    {"00", "UNKNOWN"},   {"01", "ESTABLISHED"}, {"02", "SYN_SENT"},
    {"03", "SYN_RECV"},  {"04", "FIN_WAIT1"},   {"05", "FIN_WAIT2"},
    {"06", "TIME_WAIT"}, {"07", "CLOSE"},       {"08", "CLOSE_WAIT"},
    {"09", "LAST_ACK"},  {"0A", "LISTEN"},      {"0B", "CLOSING"}
*/
const std::string K_CUBENET_TCP_HEADER("cubenet_tcp_connection_num_");
const std::string K_CUBENET_TOTAL_MEMORY("cubenet_total_memory");
const std::string K_CUBENET_TOTAL_WRITE_MEMORY("cubenet_total_write_memory");
const std::string K_CUBENET_TOTAL_READ_MEMORY("cubenet_total_read_memory");
const std::string K_CUBENET_TOTAL_DROP_MEMORY("cubenet_total_drop_memory");
const std::string K_CUBENET_CIRCLE_HAPPEN_MSG_NUM("cubenet_circle_happen_msg_num");
const std::string K_CUBENET_THREAD_IS_ALIVE("cubenet_thread_is_alive");

const std::string K_CUBENET_DIJKSTRA_NODES_NUMS("cubenet_dijkstra_nodes_nums");
const std::string K_CUBENET_DIJKSTRA_NODES_ERROR_NUMS("cubenet_dijkstra_nodes_error_nums");

// lightnet
const std::string K_CUBENET_LIGHTNET_SESSION_CREATE_NUM("cubenet_lightnet_session_create_num");
const std::string K_CUBENET_LIGHTNET_SESSION_DELETE_NUM("cubenet_lightnet_session_delete_num");
const std::string K_CUBENET_LIGHTNET_SESSION_EXIST_NUM("cubenet_lightnet_session_exist_num");

const std::string K_CUBENET_LIGHTNET_TOTAL_MEMORY("cubenet_lightnet_total_memory");
const std::string K_CUBENET_LIGHTNET_TOTAL_WRITE_MEMORY("cubenet_lightnet_total_write_memory");
const std::string K_CUBENET_LIGHTNET_TOTAL_READ_MEMORY("cubenet_lightnet_total_read_memory");
const std::string K_CUBENET_LIGHTNET_WORKER_THREAD_TASKS_NUM("cubenet_lightnet_worker_thread_tasks_num");
