#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

"""
Network topology generation tool
Generate corresponding connection dictionary structure based on input topology type and node list
"""
import json
import sys
from typing import List, Dict


def generate_bus_topology(nodes: List[str]) -> Dict[str, List[str]]:
    """
    Generate bus topology
    All nodes are connected to a backbone line
    """
    if len(nodes) <= 1:
        return {}

    connections = {}
    for i, node in enumerate(nodes):
        connections[node] = []
        # Connect to previous node (if not the first)
        if i > 0:
            connections[node].append(nodes[i - 1])
        # Connect to next node (if not the last)
        if i < len(nodes) - 1:
            connections[node].append(nodes[i + 1])

    return connections


def generate_ring_topology(nodes: List[str]) -> Dict[str, List[str]]:
    """
    Generate ring topology
    Each node is connected to the previous and next node, forming a ring
    """
    if len(nodes) <= 1:
        return {}

    connections = {}
    n = len(nodes)
    for i, node in enumerate(nodes):
        connections[node] = []
        # Connect to previous node
        connections[node].append(nodes[(i - 1) % n])
        # Connect to next node
        connections[node].append(nodes[(i + 1) % n])

    return connections


def generate_mesh_topology(nodes: List[str]) -> Dict[str, List[str]]:
    """
    Generate mesh topology (fully connected)
    Each node is directly connected to all other nodes
    """
    if len(nodes) <= 1:
        return {}

    connections = {}
    for i, node in enumerate(nodes):
        connections[node] = []
        for j, other_node in enumerate(nodes):
            if i != j:
                connections[node].append(other_node)

    return connections


def generate_star_topology(nodes: List[str]) -> Dict[str, List[str]]:
    """
    Generate star topology
    One center node is connected to all other nodes
    """
    if len(nodes) <= 1:
        return {}

    connections = {}
    center_node = nodes[0]  # Select the first node as the center node

    # Initialize connection list for all nodes
    for node in nodes:
        connections[node] = []

    # Center node connects to all other nodes
    for node in nodes[1:]:
        connections[center_node].append(node)
        connections[node].append(center_node)

    return connections


def generate_tree_topology(nodes: List[str]) -> Dict[str, List[str]]:
    """
    Generate tree topology
    Connect nodes according to binary tree structure
    """
    if len(nodes) <= 1:
        return {}

    connections = {}
    for node in nodes:
        connections[node] = []

    # Connect according to binary tree structure
    for i in range(1, len(nodes)):
        # Parent node index
        parent_index = (i - 1) // 2
        if parent_index < len(nodes):
            parent_node = nodes[parent_index]
            current_node = nodes[i]
            # Establish bidirectional connection
            connections[parent_node].append(current_node)
            connections[current_node].append(parent_node)

    return connections


def generate_hybrid_topology(nodes: List[str]) -> Dict[str, List[str]]:
    """
    Generate hybrid topology
    Combines features of star and bus topologies
    """
    if len(nodes) <= 1:
        return {}

    # If number of nodes is less than or equal to 3, use bus topology
    if len(nodes) <= 3:
        return generate_bus_topology(nodes)

    connections = {}
    for node in nodes:
        connections[node] = []

    # First 3 nodes form bus topology
    connections[nodes[0]].append(nodes[1])
    connections[nodes[1]].extend([nodes[0], nodes[2]])
    connections[nodes[2]].append(nodes[1])

    # Remaining nodes form star topology with the 2nd node as center
    center_node = nodes[1]
    for node in nodes[3:]:
        connections[center_node].append(node)
        connections[node].append(center_node)

    return connections


def generate_topology(topology_type: str, nodes: List[str]) -> Dict[str, List[str]]:
    """
    Generate corresponding connection dictionary based on topology type
    """
    topology_functions = {
        'bus': generate_bus_topology,
        'ring': generate_ring_topology,
        'mesh': generate_mesh_topology,
        'star': generate_star_topology,
        'tree': generate_tree_topology,
        'hybrid': generate_hybrid_topology
    }

    if topology_type not in topology_functions:
        raise ValueError(f"Unsupported topology type: {topology_type}")

    return topology_functions[topology_type](nodes)


def generate_iptables_rules(connections: Dict[str, List[str]], port_in: int = 19250, port_out: int = 19250,
                            outer_nodes: List[str] = [], is_connect_consensus: bool = True) -> Dict[str, List[str]]:
    """
    Generate iptables rules for each node based on connection dictionary

    Args:
        connections: Node connection dictionary
        port_in: Receive port, default 19000
        port_out: Send port, default 19000
        outer_nodes: External node IPs
        is_connect_consensus: Whether all nodes connect to consensus nodes

    Returns:
        iptables rules list for each node
    """
    rules = {}
    index = 0
    if len(outer_nodes) >= len(connections.keys()):
        reset_outer_nodes = outer_nodes[:]
    else:
        reset_outer_nodes = []
        outer_nodes_index = 0
        for _ in connections.keys():
            reset_outer_nodes.append(outer_nodes[outer_nodes_index])
            if outer_nodes_index < len(outer_nodes)-1:
                outer_nodes_index += 1
            else:
                outer_nodes_index = 0

    for node, connected_nodes in connections.items():
        node_rules = []

        # Allow local loopback access
        node_rules.append(f"iptables -A INPUT -i lo -j ACCEPT")
        node_rules.append(f"iptables -A OUTPUT -o lo -j ACCEPT")

        # Set input rules: only allow connected nodes to access specified port
        if connected_nodes:
            # First reject all connections to specified port
            node_rules.append(f"iptables -A INPUT -p tcp --dport {port_in} -j DROP")
            # Allow specified nodes to access specified port
            for connected_node in connected_nodes:
                node_rules.append(f"iptables -I INPUT -p tcp -s {connected_node} --dport {port_in} -j ACCEPT")

        # Set output rules: only allow sending data to connected nodes on specified port
        if connected_nodes:
            # First reject all connections to specified port
            node_rules.append(f"iptables -A OUTPUT -p tcp --dport {port_out} -j DROP")
            # Allow sending data to specified nodes on specified port
            for connected_node in connected_nodes:
                node_rules.append(f"iptables -I OUTPUT -p tcp -d {connected_node} --dport {port_out} -j ACCEPT")

        if index == 0 and outer_nodes and not is_connect_consensus:
            # Allow external nodes to access specified port
            node_rules.append(f"iptables -I INPUT -p tcp -s {outer_nodes[0]} --dport {port_in} -j ACCEPT")
            node_rules.append(f"iptables -I OUTPUT -p tcp -d {outer_nodes[0]} --dport {port_out} -j ACCEPT")

        if is_connect_consensus:
            # Allow external nodes to access specified port
            node_rules.append(f"iptables -I INPUT -p tcp -s {reset_outer_nodes[index]} --dport {port_in} -j ACCEPT")
            node_rules.append(f"iptables -I OUTPUT -p tcp -d {reset_outer_nodes[index]} --dport {port_out} -j ACCEPT")

        index += 1

        rules[node] = node_rules

    return rules


def main():
    if len(sys.argv) < 3:
        # Use English output to avoid encoding issues
        print("Usage: python generate_network_topology.py <topology_type> <node_list> <outer_node>")
        print("Example: python generate_network_topology.py ring 127.0.0.1,127.0.0.2,127.0.0.3,127.0.0.4 127.0.0.5")
        print("Supported topology types: bus, ring, mesh, star, tree, hybrid")
        sys.exit(1)

    topology_type = sys.argv[1].lower()
    nodes_str = sys.argv[2]
    outer_nodes_str = sys.argv[3]
    nodes = nodes_str.split(',')
    outer_nodes = outer_nodes_str.split(',')

    # Remove whitespace before and after node names
    nodes = [node.strip() for node in nodes]
    nodes_rules = {}

    try:
        connections = generate_topology(topology_type, nodes)
        print(connections)
        # Use English output to avoid encoding issues
        print(f"{topology_type} topology structure:")
        for node, connected_nodes in connections.items():
            print(f"  {node} -> {connected_nodes}")

        # Generate iptables rules
        print("iptables rules:")
        rules = generate_iptables_rules(connections, outer_nodes=outer_nodes, is_connect_consensus=False)
        for node, node_rules in rules.items():
            print(f"\nRules for node {node}:")
            for rule in node_rules:
                print(f"  {rule}")
                if not nodes_rules.get(node):
                    nodes_rules[node] = rule
                else:
                    nodes_rules[node] = f"{nodes_rules[node]};{rule}"
        print(f"\nNode rules collection: {json.dumps(nodes_rules, indent=4)}")

        with open("node_rules.json", "w") as f:
            json.dump(nodes_rules, f, indent=4)
    except ValueError as e:
        # Use English output to avoid encoding issues
        print(f"Error: {e}")
        sys.exit(1)


if __name__ == "__main__":
    main()
