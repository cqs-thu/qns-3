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

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("DistributeEprProtocol");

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
    Object::DoDispose();
}

void
DistributeEprProtocol::ListenToDevices()
{
    Ptr<Node> node = GetObject<Node>();
    for (uint32_t i = 0; node && i < node->GetNDevices(); ++i)
    {
        if (Ptr<QuantumNetDevice> device = DynamicCast<QuantumNetDevice>(node->GetDevice(i)))
        {
            device->SetQubitReceiveCallback(
                MakeCallback(&DistributeEprProtocol::ReceiveQubit, this));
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
    device->SendQubit(epr.second, packet);
    m_sentTrace(dstOwner, epr.first, epr.second);
}

void
DistributeEprProtocol::ReceiveQubit(Ptr<QuantumNetDevice> device,
                                    const std::string& qubit,
                                    Ptr<Packet> packet)
{
    NS_LOG_FUNCTION(this << device << qubit << packet);
    QuantumProtocolHeader message;
    // A qubit that was not sent by this protocol comes without the names.
    if (packet->GetSize() == 0 || packet->RemoveHeader(message) == 0 ||
        message.GetNames().size() != 2)
    {
        return;
    }
    const std::string srcOwner = device->GetPeer()->GetNode()->GetObject<QuantumNode>()->GetOwner();
    m_receivedTrace(srcOwner, message.GetNames()[0], qubit);
}

} // namespace ns3
