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
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/packet.h"
#include "ns3/simulator.h"
#include "ns3/tag.h"

#include <algorithm>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("DistributeEprProtocol");

/**
 * @ingroup quantum
 * Packet tag that marks the packets of DistributeEprProtocol.
 *
 * A quantum device carries the qubits of every user of the node. The tag
 * tells the protocol which packets are its own, so that it does not read a
 * packet that somebody else sent with a qubit.
 */
class DistributeEprTag : public Tag
{
  public:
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
    /// The tag carries one byte: the version of the packet format.
    static constexpr uint8_t VERSION{1};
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

uint32_t
DistributeEprTag::GetSerializedSize() const
{
    return 1;
}

void
DistributeEprTag::Serialize(TagBuffer i) const
{
    i.WriteU8(VERSION);
}

void
DistributeEprTag::Deserialize(TagBuffer i)
{
    const uint8_t version = i.ReadU8();
    NS_ABORT_MSG_IF(version != VERSION,
                    "A DistributeEprTag of version " << +version << " cannot be read");
}

void
DistributeEprTag::Print(std::ostream& os) const
{
    os << "DistributeEpr version " << +VERSION;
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
DistributeEprProtocol::DoInitialize()
{
    NS_LOG_FUNCTION(this);
    ListenToDevices();
    Object::DoInitialize();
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
    Object::DoDispose();
}

void
DistributeEprProtocol::ListenToDevices()
{
    Ptr<Node> node = GetObject<Node>();
    for (uint32_t i = 0; node && i < node->GetNDevices(); ++i)
    {
        Ptr<QuantumNetDevice> device = DynamicCast<QuantumNetDevice>(node->GetDevice(i));
        if (device && std::find(m_devices.begin(), m_devices.end(), device) == m_devices.end())
        {
            // A trace source takes any number of sinks, so the receive
            // callback of the device stays free for the simulation.
            device->TraceConnectWithoutContext(
                "Rx",
                MakeCallback(&DistributeEprProtocol::ReceiveQubit, this, device));
            m_devices.push_back(device);
        }
    }
}

void
DistributeEprProtocol::DistributeEpr(const std::string& dstOwner,
                                     const std::pair<std::string, std::string>& epr)
{
    NS_LOG_FUNCTION(this << dstOwner << epr.first << epr.second);
    Ptr<QuantumNode> quantumNode = GetObject<QuantumNode>();
    NS_ABORT_MSG_UNLESS(quantumNode,
                        "DistributeEprProtocol must be aggregated to a quantum node; "
                        "see QuantumNetStackHelper");
    const std::string srcOwner = quantumNode->GetOwner();
    Ptr<QuantumNetDevice> device = quantumNode->GetDeviceTo(dstOwner);
    NS_ABORT_MSG_UNLESS(device,
                        "No quantum channel links " << srcOwner << " and " << dstOwner
                                                    << "; create one with QuantumChannelHelper");
    // The receiving end may have been linked after the simulation started.
    Ptr<DistributeEprProtocol> peer =
        device->GetPeer()->GetNode()->GetObject<DistributeEprProtocol>();
    if (peer)
    {
        peer->ListenToDevices();
    }

    quantumNode->GetQuantumPhyEntity()->GenerateQubitsPure(srcOwner,
                                                           QuantumState::BELL,
                                                           {epr.first, epr.second});
    Ptr<Packet> packet = Create<Packet>();
    packet->AddHeader(QuantumProtocolHeader({}, {epr.first, epr.second}));
    packet->AddPacketTag(DistributeEprTag());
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
    NS_ABORT_MSG_IF(message.GetNames().size() != 2,
                    "A packet of DistributeEprProtocol names " << message.GetNames().size()
                                                               << " qubit(s) instead of 2");
    const std::string srcOwner = device->GetPeer()->GetNode()->GetObject<QuantumNode>()->GetOwner();
    m_receivedTrace(srcOwner, message.GetNames()[0], qubit);
}

} // namespace ns3
