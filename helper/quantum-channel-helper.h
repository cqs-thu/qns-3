/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_CHANNEL_HELPER_H
#define QUANTUM_CHANNEL_HELPER_H

#include "ns3/net-device-container.h"
#include "ns3/node-container.h"
#include "ns3/object-factory.h"
#include "ns3/ptr.h"

#include <string>

namespace ns3
{

class Node;
class QuantumChannel;

/**
 * @ingroup quantum
 * Links two nodes by a quantum channel, as PointToPointHelper links two nodes
 * by a point-to-point channel.
 */
class QuantumChannelHelper
{
  public:
    QuantumChannelHelper();

    /**
     * Set an attribute of the channels that Install() creates, for example
     * "Delay" or "ErrorModel".
     *
     * @param name Name of the attribute.
     * @param value Value of the attribute.
     */
    void SetChannelAttribute(const std::string& name, const AttributeValue& value);

    /**
     * Link two nodes: create a quantum channel and a QuantumNetDevice on each
     * node.
     *
     * @param a The node at the source end.
     * @param b The node at the destination end.
     * @return The two devices, that of @p a first.
     */
    NetDeviceContainer Install(Ptr<Node> a, Ptr<Node> b) const;

    /**
     * Link two nodes.
     *
     * @param c Two nodes, the source end first.
     * @return The two devices.
     */
    NetDeviceContainer Install(const NodeContainer& c) const;

    /**
     * Find the quantum channel that links two nodes.
     *
     * @param a One node.
     * @param b The other node.
     * @return The channel, or null if the nodes are not linked.
     */
    static Ptr<QuantumChannel> GetChannel(Ptr<Node> a, Ptr<Node> b);

  private:
    ObjectFactory m_channelFactory; //!< Creates the channels
};

} // namespace ns3

#endif /* QUANTUM_CHANNEL_HELPER_H */
