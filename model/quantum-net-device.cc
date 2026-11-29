/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-net-device.h"

#include "quantum-channel.h"
#include "quantum-node.h"
#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/packet.h"
#include "ns3/simulator.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumNetDevice");

NS_OBJECT_ENSURE_REGISTERED(QuantumNetDevice);

TypeId
QuantumNetDevice::GetTypeId()
{
    static TypeId tid = TypeId("ns3::QuantumNetDevice")
                            .SetParent<NetDevice>()
                            .SetGroupName("Quantum")
                            .AddConstructor<QuantumNetDevice>()
                            .AddTraceSource("Tx",
                                            "A qubit leaves the device.",
                                            MakeTraceSourceAccessor(&QuantumNetDevice::m_txTrace),
                                            "ns3::QuantumNetDevice::QubitTracedCallback")
                            .AddTraceSource("Rx",
                                            "A qubit has entered the device.",
                                            MakeTraceSourceAccessor(&QuantumNetDevice::m_rxTrace),
                                            "ns3::QuantumNetDevice::QubitTracedCallback");
    return tid;
}

QuantumNetDevice::QuantumNetDevice()
{
    NS_LOG_FUNCTION(this);
}

QuantumNetDevice::~QuantumNetDevice()
{
    NS_LOG_FUNCTION(this);
}

void
QuantumNetDevice::DoDispose()
{
    NS_LOG_FUNCTION(this);
    m_node = nullptr;
    m_channel = nullptr;
    m_receiveCallback = QubitReceiveCallback();
    NetDevice::DoDispose();
}

void
QuantumNetDevice::Attach(Ptr<QuantumChannel> channel)
{
    NS_LOG_FUNCTION(this << channel);
    m_channel = channel;
    m_channel->Attach(this);
}

Ptr<QuantumChannel>
QuantumNetDevice::GetQuantumChannel() const
{
    return m_channel;
}

Ptr<QuantumNetDevice>
QuantumNetDevice::GetPeer() const
{
    return m_channel ? m_channel->GetPeer(this) : nullptr;
}

void
QuantumNetDevice::SendQubit(const std::string& qubit, Ptr<Packet> packet)
{
    NS_LOG_FUNCTION(this << qubit << packet);
    NS_ABORT_MSG_UNLESS(m_channel && GetPeer(),
                        "A quantum device must be attached to a channel with two ends before it "
                        "can send; see QuantumChannelHelper");
    Ptr<QuantumNode> quantumNode = m_node->GetObject<QuantumNode>();
    NS_ABORT_MSG_UNLESS(quantumNode,
                        "A quantum device must be on a quantum node; see QuantumNetStackHelper");
    if (!packet)
    {
        packet = Create<Packet>();
    }
    // The qubit leaves the memory now and is in no memory while it travels.
    quantumNode->GetQuantumPhyEntity()->ReleaseQubit(quantumNode->GetOwner(), qubit);
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << quantumNode->GetOwner()
                      << " sends the qubit " << qubit);
    m_txTrace(qubit, packet);
    m_channel->TransmitStart(qubit, packet, this);
}

void
QuantumNetDevice::ReceiveQubit(const std::string& qubit, Ptr<Packet> packet)
{
    NS_LOG_FUNCTION(this << qubit << packet);
    Ptr<QuantumNode> quantumNode = m_node->GetObject<QuantumNode>();
    NS_ABORT_MSG_UNLESS(quantumNode,
                        "A quantum device must be on a quantum node; see QuantumNetStackHelper");
    // The channel acts on the qubit, and the qubit enters the memory.
    if (!quantumNode->GetQuantumPhyEntity()->AcceptQubit(quantumNode->GetOwner(), qubit, m_channel))
    {
        NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " the qubit " << qubit
                          << " does not reach " << quantumNode->GetOwner()
                          << ": it was discarded on the way");
        return;
    }
    NS_LOG_INFO("At " << Simulator::Now().As(Time::S) << " " << quantumNode->GetOwner()
                      << " receives the qubit " << qubit);
    m_rxTrace(qubit, packet);
    if (!m_receiveCallback.IsNull())
    {
        m_receiveCallback(this, qubit, packet);
    }
}

void
QuantumNetDevice::SetQubitReceiveCallback(QubitReceiveCallback callback)
{
    m_receiveCallback = callback;
}

void
QuantumNetDevice::SetIfIndex(const uint32_t index)
{
    m_ifIndex = index;
}

uint32_t
QuantumNetDevice::GetIfIndex() const
{
    return m_ifIndex;
}

Ptr<Channel>
QuantumNetDevice::GetChannel() const
{
    return m_channel;
}

void
QuantumNetDevice::SetAddress(Address address)
{
    NS_LOG_FUNCTION(this << address);
}

Address
QuantumNetDevice::GetAddress() const
{
    return Address();
}

bool
QuantumNetDevice::SetMtu(const uint16_t mtu)
{
    return mtu == 0;
}

uint16_t
QuantumNetDevice::GetMtu() const
{
    return 0;
}

bool
QuantumNetDevice::IsLinkUp() const
{
    // The link is never up for packets, so that no protocol tries to use it.
    return false;
}

void
QuantumNetDevice::AddLinkChangeCallback(Callback<void> callback)
{
    NS_LOG_FUNCTION(this << &callback);
}

bool
QuantumNetDevice::IsBroadcast() const
{
    return false;
}

Address
QuantumNetDevice::GetBroadcast() const
{
    return Address();
}

bool
QuantumNetDevice::IsMulticast() const
{
    return false;
}

Address
QuantumNetDevice::GetMulticast(Ipv4Address multicastGroup) const
{
    return Address();
}

Address
QuantumNetDevice::GetMulticast(Ipv6Address addr) const
{
    return Address();
}

bool
QuantumNetDevice::IsBridge() const
{
    return false;
}

bool
QuantumNetDevice::IsPointToPoint() const
{
    return true;
}

bool
QuantumNetDevice::Send(Ptr<Packet> packet, const Address& dest, uint16_t protocolNumber)
{
    NS_LOG_FUNCTION(this << packet << dest << protocolNumber);
    return false;
}

bool
QuantumNetDevice::SendFrom(Ptr<Packet> packet,
                           const Address& source,
                           const Address& dest,
                           uint16_t protocolNumber)
{
    NS_LOG_FUNCTION(this << packet << source << dest << protocolNumber);
    return false;
}

Ptr<Node>
QuantumNetDevice::GetNode() const
{
    return m_node;
}

void
QuantumNetDevice::SetNode(Ptr<Node> node)
{
    NS_LOG_FUNCTION(this << node);
    m_node = node;
}

bool
QuantumNetDevice::NeedsArp() const
{
    return false;
}

void
QuantumNetDevice::SetReceiveCallback(NetDevice::ReceiveCallback cb)
{
    NS_LOG_FUNCTION(this << &cb);
}

void
QuantumNetDevice::SetPromiscReceiveCallback(PromiscReceiveCallback cb)
{
    NS_LOG_FUNCTION(this << &cb);
}

bool
QuantumNetDevice::SupportsSendFrom() const
{
    return false;
}

} // namespace ns3
