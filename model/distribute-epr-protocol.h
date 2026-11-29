/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTRIBUTE_EPR_PROTOCOL_H
#define DISTRIBUTE_EPR_PROTOCOL_H

#include "ns3/object.h"
#include "ns3/ptr.h"
#include "ns3/traced-callback.h"

#include <string>
#include <utility>
#include <vector>

namespace ns3
{

class Packet;
class QuantumNetDevice;

/**
 * @ingroup quantum
 * The link-layer service that distributes Bell pairs between nodes.
 *
 * QuantumNetStackHelper aggregates one instance to every quantum node. A
 * protocol that needs entanglement asks the instance of its own node:
 *
 * @code
 *   GetNode()->GetObject<DistributeEprProtocol>()->DistributeEpr("Bob", {"A0", "B0"});
 * @endcode
 *
 * The node creates the pair, keeps the first qubit and sends the second one
 * through its QuantumNetDevice, over the quantum channel that links it to the
 * destination. A packet with the names of the two qubits travels with the
 * qubit. When the qubit arrives, after the delay and under the noise of the
 * channel, the instance of the destination fires the EprReceived trace
 * source. The two nodes must be linked by a quantum channel; see
 * QuantumChannelHelper. No classical network is involved.
 *
 * The protocol listens to the Rx trace source of the quantum devices and
 * marks its packets with a packet tag. A simulation can therefore send qubits
 * of its own through the same devices, and use
 * QuantumNetDevice::SetQubitReceiveCallback() for them.
 */
class DistributeEprProtocol : public Object
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    DistributeEprProtocol();
    ~DistributeEprProtocol() override;

    /**
     * Create a Bell pair on this node and send its second qubit to another node.
     *
     * @param dstOwner Owner name of the node that receives the second qubit.
     * @param epr Unique names of the two qubits; the first stays on this node.
     */
    void DistributeEpr(const std::string& dstOwner, const std::pair<std::string, std::string>& epr);

    /**
     * TracedCallback signature for a distributed Bell pair.
     *
     * @param peer Owner name of the node at the other end.
     * @param srcQubit Name of the qubit that stayed at the source.
     * @param dstQubit Name of the qubit that went to the destination.
     */
    typedef void (*EprTracedCallback)(const std::string& peer,
                                      const std::string& srcQubit,
                                      const std::string& dstQubit);

  protected:
    void DoInitialize() override;
    void DoDispose() override;

  private:
    /**
     * Listen for the qubits that arrive at the quantum devices of the node:
     * connect to the Rx trace source of each device, once.
     */
    void ListenToDevices();

    /**
     * Take delivery of a qubit; sink of the Rx trace source of a device.
     *
     * @param device The device at which the qubit arrived.
     * @param qubit Name of the qubit.
     * @param packet The packet that came with it. If this protocol sent it, it
     *               has the tag of the protocol and a QuantumProtocolHeader
     *               with the two qubit names of the pair.
     */
    void ReceiveQubit(Ptr<QuantumNetDevice> device,
                      const std::string& qubit,
                      Ptr<const Packet> packet);

    /// The devices whose Rx trace source this instance is connected to.
    std::vector<Ptr<QuantumNetDevice>> m_devices;

    /// Trace fired at the source when a pair has been sent.
    TracedCallback<const std::string&, const std::string&, const std::string&> m_sentTrace;
    /// Trace fired at the destination when a qubit has arrived.
    TracedCallback<const std::string&, const std::string&, const std::string&> m_receivedTrace;
};

} // namespace ns3

#endif /* DISTRIBUTE_EPR_PROTOCOL_H */
