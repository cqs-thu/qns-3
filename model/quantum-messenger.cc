/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-messenger.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/packet.h"
#include "ns3/socket.h"
#include "ns3/udp-socket-factory.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumMessenger");

// Defined here, where Node and Socket are complete types.
QuantumMessenger::QuantumMessenger() = default;

QuantumMessenger::~QuantumMessenger()
{
    Close();
}

void
QuantumMessenger::Open(Ptr<Node> node, Handler handler)
{
    NS_LOG_FUNCTION(this << node);
    Close();
    m_node = node;
    m_handler = handler;
}

bool
QuantumMessenger::IsOpen() const
{
    return bool(m_node);
}

void
QuantumMessenger::Listen(const Address& local)
{
    NS_LOG_FUNCTION(this << local);
    NS_ABORT_MSG_UNLESS(IsOpen(), "A messenger must be opened before it can listen");
    m_recvSocket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
    NS_ABORT_MSG_IF(m_recvSocket->Bind(local) == -1,
                    "Failed to bind to " << local
                                         << ". If a second application of this node receives "
                                            "for the same service: a node runs one receiving "
                                            "application per service");
    m_recvSocket->SetRecvCallback(MakeCallback(&QuantumMessenger::HandleRead, this));
}

void
QuantumMessenger::SendTo(Ptr<Packet> packet, const Address& to)
{
    NS_LOG_FUNCTION(this << packet << to);
    NS_ABORT_MSG_UNLESS(IsOpen(), "A messenger must be opened before it can send");
    if (!m_sendSocket)
    {
        m_sendSocket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
        m_sendSocket->SetRecvCallback(MakeCallback(&QuantumMessenger::HandleRead, this));
    }
    m_sendSocket->SendTo(packet, 0, to);
}

void
QuantumMessenger::Close()
{
    NS_LOG_FUNCTION(this);
    for (auto& socket : {m_sendSocket, m_recvSocket})
    {
        if (socket)
        {
            socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
            socket->Close();
        }
    }
    m_sendSocket = nullptr;
    m_recvSocket = nullptr;
    m_node = nullptr;
    m_handler = Handler();
}

void
QuantumMessenger::HandleRead(Ptr<Socket> socket)
{
    NS_LOG_FUNCTION(this << socket);
    Address from;
    while (Ptr<Packet> packet = socket->RecvFrom(from))
    {
        if (!m_handler.IsNull())
        {
            m_handler(packet, from);
        }
    }
}

} // namespace ns3
