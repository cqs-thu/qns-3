/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-destination-application.h"

#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("TeleportationDestinationApplication");

NS_OBJECT_ENSURE_REGISTERED(TeleportationDestinationApplication);

TypeId
TeleportationDestinationApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::TeleportationDestinationApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<TeleportationDestinationApplication>()
            .AddAttribute("Qubit",
                          "Bob's half of the Bell pair.",
                          StringValue(),
                          MakeStringAccessor(&TeleportationDestinationApplication::m_qubit),
                          MakeStringChecker());
    return tid;
}

void
TeleportationDestinationApplication::HandleMessage(const QuantumProtocolHeader& message,
                                                   const Address& from)
{
    NS_LOG_FUNCTION(this << message << from);
    NS_ABORT_MSG_IF(message.GetBits().size() != 2,
                    "Malformed teleportation outcomes (" << message << ")");
    const bool zFlag = message.GetBits()[0];
    const bool xFlag = message.GetBits()[1];
    // The outcomes may overtake the qubit; the corrections wait for it.
    ScheduleWhenOwned(GetOwner(),
                      {m_qubit},
                      &TeleportationDestinationApplication::Correct,
                      this,
                      zFlag,
                      xFlag);
}

void
TeleportationDestinationApplication::Correct(bool zFlag, bool xFlag)
{
    NS_LOG_FUNCTION(this << zFlag << xFlag);
    // The identity is applied as a gate so that both branches suffer gate noise.
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    qphyent->ApplyGate(owner, xFlag ? QuantumGate::PAULI_X : QuantumGate::IDENTITY, {}, {m_qubit});
    qphyent->ApplyGate(owner, zFlag ? QuantumGate::PAULI_Z : QuantumGate::IDENTITY, {}, {m_qubit});
    NotifyFinished();
}

} // namespace ns3
