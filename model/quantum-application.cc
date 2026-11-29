/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-application.h"

#include "distribute-epr-protocol.h"
#include "quantum-node.h"
#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/address.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/packet.h"
#include "ns3/simulator.h"
#include "ns3/string.h"
#include "ns3/uinteger.h"

#include <algorithm>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumApplication");

NS_OBJECT_ENSURE_REGISTERED(QuantumApplication);

TypeId
QuantumApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::QuantumApplication")
            .SetParent<Application>()
            .SetGroupName("Quantum")
            .AddAttribute("Local",
                          "The address on which the application receives messages, made of "
                          "an IP address of its node and a UDP port. If not set, the "
                          "application only receives replies to its own messages.",
                          AddressValue(),
                          MakeAddressAccessor(&QuantumApplication::m_local),
                          MakeAddressChecker())
            .AddAttribute("Remote",
                          "The address of the peer, made of its IP address and its UDP port.",
                          AddressValue(),
                          MakeAddressAccessor(&QuantumApplication::m_remote),
                          MakeAddressChecker())
            .AddAttribute("PeerOwner",
                          "Owner name of the node that the application works with, "
                          "if the protocol has one.",
                          StringValue(),
                          MakeStringAccessor(&QuantumApplication::m_peerOwner),
                          MakeStringChecker())
            .AddAttribute("PacketSize",
                          "Minimum size of a message in bytes, header included; shorter "
                          "messages are padded with zeros.",
                          UintegerValue(0),
                          MakeUintegerAccessor(&QuantumApplication::m_packetSize),
                          MakeUintegerChecker<uint32_t>())
            .AddTraceSource("Tx",
                            "A message is sent.",
                            MakeTraceSourceAccessor(&QuantumApplication::m_txTrace),
                            "ns3::Packet::TracedCallback")
            .AddTraceSource("Rx",
                            "A message is received.",
                            MakeTraceSourceAccessor(&QuantumApplication::m_rxTrace),
                            "ns3::Packet::TracedCallback")
            .AddTraceSource("Finished",
                            "The protocol of the application has finished.",
                            MakeTraceSourceAccessor(&QuantumApplication::m_finishedTrace),
                            "ns3::QuantumApplication::FinishedTracedCallback");
    return tid;
}

QuantumApplication::QuantumApplication()
{
    NS_LOG_FUNCTION(this);
}

QuantumApplication::~QuantumApplication()
{
    NS_LOG_FUNCTION(this);
}

void
QuantumApplication::DoDispose()
{
    NS_LOG_FUNCTION(this);
    CancelEvents();
    m_messenger.Close();
    Application::DoDispose();
}

void
QuantumApplication::StartApplication()
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_MSG_UNLESS(GetNode()->GetObject<QuantumNode>(),
                        "A quantum application must be installed on a quantum node; "
                        "see QuantumNetStackHelper");
    m_messenger.Open(GetNode(), MakeCallback(&QuantumApplication::Receive, this));
    if (!m_local.IsInvalid())
    {
        m_messenger.Listen(m_local);
    }
    DoStartApplication();
}

void
QuantumApplication::StopApplication()
{
    NS_LOG_FUNCTION(this);
    CancelEvents();
    m_messenger.Close();
}

void
QuantumApplication::Track(const EventId& event)
{
    if (m_events.size() >= m_pruneAt)
    {
        std::erase_if(m_events, [](const EventId& e) { return e.IsExpired(); });
        m_pruneAt = std::max<std::size_t>(64, 2 * m_events.size());
    }
    m_events.push_back(event);
}

void
QuantumApplication::WaitFor(const std::string& owner,
                            const std::vector<std::string>& qubits,
                            const Ptr<EventImpl>& event)
{
    std::erase_if(m_waiting, [](const Ptr<EventImpl>& e) { return e->GetReferenceCount() == 1; });
    m_waiting.push_back(event);
    GetQuantumPhyEntity()->WhenOwned(owner, qubits, event);
}

void
QuantumApplication::CancelEvents()
{
    for (auto& event : m_events)
    {
        Simulator::Cancel(event);
    }
    m_events.clear();
    for (auto& event : m_waiting)
    {
        event->Cancel();
    }
    m_waiting.clear();
}

void
QuantumApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
}

void
QuantumApplication::HandleMessage(const QuantumProtocolHeader& message, const Address& from)
{
    NS_LOG_FUNCTION(this << message << from);
}

void
QuantumApplication::Receive(Ptr<Packet> packet, const Address& from)
{
    m_rxTrace(packet);
    QuantumProtocolHeader message;
    packet->RemoveHeader(message);
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << GetOwner() << " received ("
                      << message << ")");
    HandleMessage(message, from);
}

void
QuantumApplication::SendMessage(const QuantumProtocolHeader& message)
{
    NS_LOG_FUNCTION(this << message);
    NS_ABORT_MSG_IF(m_remote.IsInvalid(),
                    "The Remote attribute of a quantum application of " << GetOwner()
                                                                        << " is not set");
    SendMessageTo(message, m_remote);
}

void
QuantumApplication::SendMessageTo(const QuantumProtocolHeader& message, const Address& to)
{
    NS_LOG_FUNCTION(this << message << to);
    NS_ABORT_MSG_UNLESS(m_messenger.IsOpen(),
                        "A quantum application of " << GetOwner() << " sends while not running");
    // The header, padded with zeros up to the minimum size.
    const uint32_t size = message.GetSerializedSize();
    Ptr<Packet> packet = Create<Packet>(m_packetSize > size ? m_packetSize - size : 0);
    packet->AddHeader(message);
    m_txTrace(packet);
    m_messenger.SendTo(packet, to);
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << GetOwner() << " sent (" << message
                      << ")");
}

void
QuantumApplication::NotifyFinished()
{
    NS_LOG_FUNCTION(this);
    m_finishedTrace(this);
}

Ptr<QuantumPhyEntity>
QuantumApplication::GetQuantumPhyEntity() const
{
    // Like a socket, the entity is reached through the node.
    Ptr<QuantumNode> quantumNode = GetNode() ? GetNode()->GetObject<QuantumNode>() : nullptr;
    NS_ABORT_MSG_UNLESS(quantumNode,
                        "A quantum application must be installed on a quantum node; "
                        "see QuantumNetStackHelper");
    return quantumNode->GetQuantumPhyEntity();
}

Ptr<DistributeEprProtocol>
QuantumApplication::GetEprProtocol() const
{
    Ptr<DistributeEprProtocol> protocol = GetNode()->GetObject<DistributeEprProtocol>();
    NS_ABORT_MSG_UNLESS(protocol,
                        "The node of " << GetOwner() << " has no Bell pair service; "
                                       << "install the quantum stack with QuantumNetStackHelper");
    return protocol;
}

std::string
QuantumApplication::GetPeerOwner() const
{
    return m_peerOwner;
}

std::string
QuantumApplication::GetOwner() const
{
    Ptr<QuantumNode> quantumNode = GetNode() ? GetNode()->GetObject<QuantumNode>() : nullptr;
    NS_ABORT_MSG_UNLESS(quantumNode,
                        "A quantum application must be installed on a quantum node; "
                        "see QuantumNetStackHelper");
    return quantumNode->GetOwner();
}

} // namespace ns3
