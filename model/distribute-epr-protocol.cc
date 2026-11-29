/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distribute-epr-protocol.h"

#include "quantum-basis.h"
#include "quantum-net-device.h"
#include "quantum-node.h"
#include "quantum-phy-entity.h"
#include "quantum-protocol-header.h"

#include "ns3/abort.h"
#include "ns3/inet-socket-address.h"
#include "ns3/inet6-socket-address.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/packet.h"
#include "ns3/simulator.h"
#include "ns3/tag.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("DistributeEprProtocol");

namespace
{

/**
 * Get the port of a socket address.
 *
 * @param address An InetSocketAddress or an Inet6SocketAddress.
 * @return The port.
 */
uint16_t
GetPort(const Address& address)
{
    if (InetSocketAddress::IsMatchingType(address))
    {
        return InetSocketAddress::ConvertFrom(address).GetPort();
    }
    NS_ABORT_MSG_UNLESS(Inet6SocketAddress::IsMatchingType(address),
                        "The address of an application that is to receive a qubit is not an IP "
                        "address with a port. Check the Remote attribute of the application "
                        "that distributes the pair, and the Local attribute of the one that "
                        "receives");
    return Inet6SocketAddress::ConvertFrom(address).GetPort();
}

} // namespace

/**
 * @ingroup quantum
 * Packet tag that marks the packets of DistributeEprProtocol and names the
 * application that the qubit is for.
 *
 * A quantum device carries the qubits of every user of the node. The tag
 * tells the protocol which packets are its own, so that it does not read a
 * packet that somebody else sent with a qubit.
 */
class DistributeEprTag : public Tag
{
  public:
    DistributeEprTag() = default;

    /**
     * Constructor.
     *
     * @param port Port on which the application that the qubit is for
     *             receives; 0 if the qubit is for no application.
     */
    explicit DistributeEprTag(uint16_t port);

    /**
     * Get the port of the application that the qubit is for.
     *
     * @return The port; 0 if the qubit is for no application.
     */
    uint16_t GetPort() const;

    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();
    TypeId GetInstanceTypeId() const override;
    uint32_t GetSerializedSize() const override;
    void Serialize(TagBuffer i) const override;
    void Deserialize(TagBuffer i) override;
    void Print(std::ostream& os) const override;

  private:
    uint16_t m_port{0}; //!< Port of the receiving application, or 0
};

NS_OBJECT_ENSURE_REGISTERED(DistributeEprTag);

TypeId
DistributeEprTag::GetTypeId()
{
    static TypeId tid = TypeId("ns3::DistributeEprTag")
                            .SetParent<Tag>()
                            .SetGroupName("Quantum")
                            .AddConstructor<DistributeEprTag>();
    return tid;
}

TypeId
DistributeEprTag::GetInstanceTypeId() const
{
    return GetTypeId();
}

DistributeEprTag::DistributeEprTag(uint16_t port)
    : m_port(port)
{
}

uint16_t
DistributeEprTag::GetPort() const
{
    return m_port;
}

uint32_t
DistributeEprTag::GetSerializedSize() const
{
    return 2;
}

void
DistributeEprTag::Serialize(TagBuffer i) const
{
    i.WriteU16(m_port);
}

void
DistributeEprTag::Deserialize(TagBuffer i)
{
    m_port = i.ReadU16();
}

void
DistributeEprTag::Print(std::ostream& os) const
{
    os << "DistributeEpr port " << m_port;
}

NS_OBJECT_ENSURE_REGISTERED(DistributeEprProtocol);

TypeId
DistributeEprProtocol::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::DistributeEprProtocol")
            .SetParent<Object>()
            .SetGroupName("Quantum")
            .AddConstructor<DistributeEprProtocol>()
            .AddTraceSource("EprSent",
                            "This node has created a Bell pair and sent one qubit of it.",
                            MakeTraceSourceAccessor(&DistributeEprProtocol::m_sentTrace),
                            "ns3::DistributeEprProtocol::EprTracedCallback")
            .AddTraceSource("EprReceived",
                            "One qubit of a Bell pair has arrived at this node.",
                            MakeTraceSourceAccessor(&DistributeEprProtocol::m_receivedTrace),
                            "ns3::DistributeEprProtocol::EprTracedCallback");
    return tid;
}

DistributeEprProtocol::DistributeEprProtocol()
{
    NS_LOG_FUNCTION(this);
}

DistributeEprProtocol::~DistributeEprProtocol()
{
    NS_LOG_FUNCTION(this);
}

void
DistributeEprProtocol::NotifyNewAggregate()
{
    NS_LOG_FUNCTION(this);
    if (!m_node)
    {
        m_node = GetObject<Node>();
        if (m_node)
        {
            // The node reports the devices it has now and those it gets later.
            m_node->RegisterDeviceAdditionListener(
                MakeCallback(&DistributeEprProtocol::NotifyDeviceAdded, this));
        }
    }
    Object::NotifyNewAggregate();
}

void
DistributeEprProtocol::DoDispose()
{
    NS_LOG_FUNCTION(this);
    for (const auto& device : m_devices)
    {
        device->TraceDisconnectWithoutContext(
            "Rx",
            MakeCallback(&DistributeEprProtocol::ReceiveQubit, this, device));
    }
    m_devices.clear();
    m_applications.clear();
    m_node = nullptr;
    Object::DoDispose();
}

void
DistributeEprProtocol::NotifyDeviceAdded(Ptr<NetDevice> device)
{
    NS_LOG_FUNCTION(this << device);
    Ptr<QuantumNetDevice> quantumDevice = DynamicCast<QuantumNetDevice>(device);
    if (quantumDevice)
    {
        // A trace source takes any number of sinks, so the receive callback
        // of the device stays free for the simulation.
        quantumDevice->TraceConnectWithoutContext(
            "Rx",
            MakeCallback(&DistributeEprProtocol::ReceiveQubit, this, quantumDevice));
        m_devices.push_back(quantumDevice);
    }
}

void
DistributeEprProtocol::DistributeEpr(const std::string& dstOwner,
                                     const std::pair<std::string, std::string>& epr)
{
    NS_LOG_FUNCTION(this << dstOwner << epr.first << epr.second);
    Send(dstOwner, epr, 0);
}

void
DistributeEprProtocol::DistributeEprTo(const std::string& dstOwner,
                                       const std::pair<std::string, std::string>& epr,
                                       const Address& to)
{
    NS_LOG_FUNCTION(this << dstOwner << epr.first << epr.second << to);
    Send(dstOwner, epr, GetPort(to));
}

void
DistributeEprProtocol::Bind(const Address& local, const Object* application)
{
    NS_LOG_FUNCTION(this << local << application);
    const uint16_t port = GetPort(local);
    const bool isNew = m_applications.emplace(port, application).second;
    NS_ABORT_MSG_UNLESS(isNew,
                        "Two applications of " << GetObject<QuantumNode>()->GetOwner()
                                               << " receive on port " << port
                                               << ": a node runs one receiving application per "
                                                  "service");
}

void
DistributeEprProtocol::Send(const std::string& dstOwner,
                            const std::pair<std::string, std::string>& epr,
                            uint16_t port)
{
    Ptr<QuantumNode> quantumNode = GetObject<QuantumNode>();
    NS_ABORT_MSG_UNLESS(quantumNode,
                        "DistributeEprProtocol must be aggregated to a quantum node; "
                        "see QuantumNetStackHelper");
    const std::string srcOwner = quantumNode->GetOwner();
    Ptr<QuantumNetDevice> device = quantumNode->GetDeviceTo(dstOwner);
    NS_ABORT_MSG_UNLESS(device,
                        "No quantum channel links " << srcOwner << " and " << dstOwner
                                                    << "; create one with QuantumChannelHelper");
    quantumNode->GetQuantumPhyEntity()->GenerateQubitsPure(srcOwner,
                                                           QuantumState::BELL,
                                                           {epr.first, epr.second});
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(QuantumProtocolHeader({}, {epr.first, epr.second}));
    packet->AddPacketTag(DistributeEprTag(port));
    device->SendQubit(epr.second, packet);
    m_sentTrace(dstOwner, epr.first, epr.second);
}

void
DistributeEprProtocol::ReceiveQubit(Ptr<QuantumNetDevice> device,
                                    const std::string& qubit,
                                    Ptr<const Packet> packet)
{
    NS_LOG_FUNCTION(this << device << qubit << packet);
    // A qubit that was not sent by this protocol comes without the tag, and
    // its packet is not for this protocol to read.
    DistributeEprTag tag;
    if (!packet->PeekPacketTag(tag))
    {
        return;
    }
    QuantumProtocolHeader message;
    packet->PeekHeader(message);
    if (tag.GetPort() != 0)
    {
        // The qubit is for one application of this node, which uses it from
        // now on. This happens in the event in which the qubit arrives, so no
        // step of another protocol can come in between.
        Ptr<QuantumNode> quantumNode = GetObject<QuantumNode>();
        const auto it = m_applications.find(tag.GetPort());
        NS_ABORT_MSG_IF(it == m_applications.end(),
                        "The qubit " << qubit << " arrives at " << quantumNode->GetOwner()
                                     << " for an application that receives on port "
                                     << tag.GetPort()
                                     << ", and the node has none. Install the application "
                                        "before the qubit arrives; it need not have started");
        quantumNode->GetQuantumPhyEntity()->HoldQubits({qubit}, it->second);
    }
    const std::string srcOwner = device->GetPeer()->GetNode()->GetObject<QuantumNode>()->GetOwner();
    m_receivedTrace(srcOwner, message.GetNames()[0], qubit);
}

} // namespace ns3
