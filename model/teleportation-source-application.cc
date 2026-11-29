/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-source-application.h"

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

NS_LOG_COMPONENT_DEFINE("TeleportationSourceApplication");

NS_OBJECT_ENSURE_REGISTERED(TeleportationSourceApplication);

TypeId
TeleportationSourceApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::TeleportationSourceApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<TeleportationSourceApplication>()
            .AddAttribute("Qubits",
                          "Alice's qubit to teleport and her half of the Bell pair.",
                          PairValue<StringValue, StringValue>(),
                          MakePairAccessor<StringValue, StringValue>(
                              &TeleportationSourceApplication::m_qubits),
                          MakePairChecker<StringValue, StringValue>())
            .AddAttribute("Qubit",
                          "Bob's half of the Bell pair.",
                          StringValue(),
                          MakeStringAccessor(&TeleportationSourceApplication::m_qubit),
                          MakeStringChecker())
            .AddAttribute("Input",
                          "State to prepare Alice's qubit in. Leave unset if the qubit "
                          "exists. Alice then measures when her node has the qubit and no "
                          "other protocol of the node holds it, for example the previous "
                          "hop of a chain of teleportations, which holds it until it is "
                          "corrected. The Bell pair is created when the application starts "
                          "all the same.",
                          PointerValue(),
                          MakePointerAccessor(&TeleportationSourceApplication::m_input),
                          MakePointerChecker<Qubit>())
            .AddAttribute("LocalOperationDelay",
                          "Time that Alice waits between the creation of the Bell pair and "
                          "her Bell measurement. Her two qubits stay on her node, so the wait "
                          "need not cover the distribution of the pair.",
                          TimeValue(MilliSeconds(100)),
                          MakeTimeAccessor(&TeleportationSourceApplication::m_delay),
                          MakeTimeChecker(Time(0)));
    return tid;
}

void
TeleportationSourceApplication::DoDispose()
{
    NS_LOG_FUNCTION(this);
    m_input = nullptr;
    QuantumApplication::DoDispose();
}

void
TeleportationSourceApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    if (m_input)
    {
        GetQuantumPhyEntity()->GenerateQubitsPure(GetOwner(),
                                                  m_input->GetStateVector(),
                                                  {m_qubits.first});
    }
    DistributeEpr({m_qubits.second, m_qubit});
    // Alice's two qubits are on her node: her measurement depends on nothing
    // that Bob does, and does not wait for his half of the pair to arrive.
    Schedule(m_delay, &TeleportationSourceApplication::WaitForQubits, this);
}

void
TeleportationSourceApplication::WaitForQubits()
{
    NS_LOG_FUNCTION(this);
    // The qubit to teleport may be the result of another protocol of this
    // node, which holds it until it has finished with it; it may also still
    // be on its way to that protocol.
    ScheduleWhenOwned(GetOwner(),
                      {m_qubits.first, m_qubits.second},
                      &TeleportationSourceApplication::MeasureAndSend,
                      this);
}

void
TeleportationSourceApplication::MeasureAndSend()
{
    NS_LOG_FUNCTION(this);
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    // Bell measurement of Alice's two qubits.
    qphyent->ApplyGate(owner, QuantumGate::CNOT, {}, {m_qubits.second, m_qubits.first});
    qphyent->ApplyGate(owner, QuantumGate::HADAMARD, {}, {m_qubits.first});
    const unsigned zFlag = qphyent->Measure(owner, m_qubits.first).outcome;
    const unsigned xFlag = qphyent->Measure(owner, m_qubits.second).outcome;
    SendMessage(QuantumProtocolHeader({zFlag == 1, xFlag == 1}));
    // Alice's part is over.
    NotifyFinished();
}

} // namespace ns3
