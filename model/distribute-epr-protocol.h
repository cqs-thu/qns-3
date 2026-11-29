/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTRIBUTE_EPR_PROTOCOL_H
#define DISTRIBUTE_EPR_PROTOCOL_H

#include "ns3/address.h"
#include "ns3/object.h"
#include "ns3/ptr.h"
#include "ns3/traced-callback.h"

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ns3
{

class NetDevice;
class Node;
class Packet;
class QuantumNetDevice;

/**
 * @ingroup quantum
 * The link-layer service that distributes Bell pairs between nodes.
 *
 * QuantumNetStackHelper aggregates one instance to every quantum node. A
 * protocol that needs entanglement asks the instance of its own node. An
 * application does so with QuantumApplication::DistributeEpr(), which sends
 * the second qubit of the pair to its peer application:
 *
 * @code
 *   DistributeEpr({"A0", "B0"});
 * @endcode
 *
 * The node creates the pair, keeps the first qubit and sends the second one
 * through its QuantumNetDevice, over the quantum channel that links it to the
 * destination. A packet travels with the qubit. It has the names of the two
 * qubits and names the application that the qubit is for, by the port on
 * which that application receives its messages. When the qubit arrives,
 * after the delay and under the noise of the channel, the instance of the
 * destination makes that application the holder of the qubit (see
 * QuantumPhyEntity::HoldQubits()) and fires the EprReceived trace source.
 * From its first moment at the node the qubit is therefore in use by the
 * protocol it was made for, and no other protocol of the node can take it.
 * The application must be installed on the node before the qubit arrives; it
 * need not have started. The two nodes must be linked by a quantum channel;
 * see QuantumChannelHelper. No classical network is involved.
 *
 * The port plays the role of the Purpose ID in the link layer protocol of
 * Dahlberg et al. (SIGCOMM 2019), which leads the reply to a request for
 * entanglement to the right application at both nodes.
 *
 * A simulation script can ask for a pair that is for no application, with
 * DistributeEpr(): nobody holds its qubits, and the first application that
 * waits for one of them takes it.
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
     * Create a Bell pair on this node and send its second qubit to another
     * node, for no application in particular: nobody holds the qubit when it
     * arrives.
     *
     * @param dstOwner Owner name of the node that receives the second qubit.
     * @param epr Unique names of the two qubits; the first stays on this node.
     */
    void DistributeEpr(const std::string& dstOwner, const std::pair<std::string, std::string>& epr);

    /**
     * Create a Bell pair on this node and send its second qubit to an
     * application of another node, which holds the qubit from the moment it
     * arrives.
     *
     * @param dstOwner Owner name of the node that receives the second qubit.
     * @param epr Unique names of the two qubits; the first stays on this node.
     * @param to Socket address on which the application receives its
     *           messages: its Local attribute.
     */
    void DistributeEprTo(const std::string& dstOwner,
                         const std::pair<std::string, std::string>& epr,
                         const Address& to);

    /**
     * Make an application of this node the receiver of the qubits that are
     * sent to its address. QuantumApplication calls this when ns-3
     * initializes it, so that it gets its qubits whether or not it has started.
     *
     * @param local Socket address on which the application receives.
     * @param application The application. The pointer only identifies it and
     *                    is never followed.
     */
    void Bind(const Address& local, const Object* application);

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
    void DoDispose() override;
    void NotifyNewAggregate() override;

  private:
    /**
     * Listen for the qubits that arrive at a quantum device of the node:
     * connect to its Rx trace source. The node calls this once for each of
     * its devices, whenever the device is added.
     *
     * @param device A device of the node, of any kind.
     */
    void NotifyDeviceAdded(Ptr<NetDevice> device);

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

    /**
     * Create a Bell pair on this node and send its second qubit.
     *
     * @param dstOwner Owner name of the node that receives the second qubit.
     * @param epr Unique names of the two qubits; the first stays on this node.
     * @param port Port of the application that the second qubit is for; 0 if
     *             it is for no application.
     */
    void Send(const std::string& dstOwner,
              const std::pair<std::string, std::string>& epr,
              uint16_t port);

    Ptr<Node> m_node; //!< The node this instance is aggregated to
    /// The applications of the node that receive qubits, by their port.
    std::map<uint16_t, const Object*> m_applications;
    /// The devices whose Rx trace source this instance is connected to.
    std::vector<Ptr<QuantumNetDevice>> m_devices;

    /// Trace fired at the source when a pair has been sent.
    TracedCallback<const std::string&, const std::string&, const std::string&> m_sentTrace;
    /// Trace fired at the destination when a qubit has arrived.
    TracedCallback<const std::string&, const std::string&, const std::string&> m_receivedTrace;
};

} // namespace ns3

#endif /* DISTRIBUTE_EPR_PROTOCOL_H */
