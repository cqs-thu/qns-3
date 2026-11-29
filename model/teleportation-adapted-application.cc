/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-adapted-application.h"

#include "distribute-epr-protocol.h"
#include "quantum-phy-entity.h"
#include "qubit.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/pair.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("TeleportationAdaptedApplication");

NS_OBJECT_ENSURE_REGISTERED(TeleportationAdaptedApplication);

TypeId
TeleportationAdaptedApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::TeleportationAdaptedApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<TeleportationAdaptedApplication>()
            .AddAttribute("LastOwner",
                          "Owner at the end of the teleportation chain; the application "
                          "contracts the tensor network if this is Bob.",
                          StringValue(),
                          MakeStringAccessor(&TeleportationAdaptedApplication::m_lastOwner),
                          MakeStringChecker())
            .AddAttribute("Qubits",
                          "Alice's qubit to teleport and her half of the Bell pair.",
                          PairValue<StringValue, StringValue>(),
                          MakePairAccessor<StringValue, StringValue>(
                              &TeleportationAdaptedApplication::m_qubits),
                          MakePairChecker<StringValue, StringValue>())
            .AddAttribute("Qubit",
                          "Bob's half of the Bell pair.",
                          StringValue(),
                          MakeStringAccessor(&TeleportationAdaptedApplication::m_qubit),
                          MakeStringChecker())
            .AddAttribute("Input",
                          "State to prepare Alice's qubit in. Leave unset if the qubit "
                          "exists. Alice then rotates when her node has the qubit and no "
                          "other protocol holds it there, for example the previous hop of "
                          "a chain of teleportations, which holds it until it is corrected.",
                          PointerValue(),
                          MakePointerAccessor(&TeleportationAdaptedApplication::m_input),
                          MakePointerChecker<Qubit>())
            .AddAttribute("LocalOperationDelay",
                          "Time between the creation of the Bell pair and the local "
                          "operations. The qubits involved are on the node, so the wait need "
                          "not cover the distribution of the pair.",
                          TimeValue(MilliSeconds(100)),
                          MakeTimeAccessor(&TeleportationAdaptedApplication::m_delay),
                          MakeTimeChecker(Time(0)));
    return tid;
}

void
TeleportationAdaptedApplication::DoDispose()
{
    NS_LOG_FUNCTION(this);
    m_input = nullptr;
    QuantumApplication::DoDispose();
}

void
TeleportationAdaptedApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    if (m_input)
    {
        GetQuantumPhyEntity()->GenerateQubitsPure(GetOwner(),
                                                  m_input->GetStateVector(),
                                                  {m_qubits.first});
    }
    GetEprProtocol()->DistributeEpr(GetPeerOwner(), {m_qubits.second, m_qubit});
    // This application acts for Bob too, so Bob's node has no application
    // that the qubit could be sent to. It holds the qubit there itself: until
    // it has corrected it, the qubit is not ready for another protocol of
    // Bob's node.
    Hold({m_qubit});
    Schedule(m_delay, &TeleportationAdaptedApplication::WaitForQubits, this);
}

void
TeleportationAdaptedApplication::WaitForQubits()
{
    NS_LOG_FUNCTION(this);
    // The qubit to teleport may be the result of another protocol, which
    // holds it until it has finished with it.
    ScheduleWhenOwned(GetOwner(),
                      {m_qubits.first, m_qubits.second},
                      &TeleportationAdaptedApplication::Rotate,
                      this);
}

void
TeleportationAdaptedApplication::Rotate()
{
    NS_LOG_FUNCTION(this);
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string srcOwner = GetOwner();
    // Rotate Alice's two qubits into the Bell basis. They are not measured:
    // they become the flags that select Bob's corrections.
    qphyent->ApplyGate(srcOwner, QuantumGate::CNOT, {}, {m_qubits.second, m_qubits.first});
    qphyent->ApplyGate(srcOwner, QuantumGate::HADAMARD, {}, {m_qubits.first});
    // The corrections need Bob's half of the pair, which may still be on its way.
    ScheduleWhenOwned(GetPeerOwner(), {m_qubit}, &TeleportationAdaptedApplication::Correct, this);
}

void
TeleportationAdaptedApplication::Correct()
{
    NS_LOG_FUNCTION(this);
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string dstOwner = GetPeerOwner();

    // Bob's corrections, controlled by Alice's qubits instead of her outcomes.
    qphyent->ApplyControlledOperation(dstOwner,
                                      QuantumGate::PAULI_X,
                                      QuantumGate::CNOT,
                                      {},
                                      {m_qubits.second},
                                      {m_qubit});
    qphyent->PartialTrace({m_qubits.second});
    qphyent->ApplyControlledOperation(dstOwner,
                                      QuantumGate::PAULI_Z,
                                      QuantumGate::CZ,
                                      {},
                                      {m_qubits.first},
                                      {m_qubit});
    qphyent->PartialTrace({m_qubits.first});

    if (m_lastOwner == dstOwner)
    {
        // Simplify the state so that reading the result is cheap.
        qphyent->Compact();
    }
    NotifyFinished();
}

} // namespace ns3
