/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-source-application.h"

#include "distribute-epr-protocol.h"
#include "quantum-phy-entity.h"
#include "qubit.h"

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
                          "State to prepare Alice's qubit in; leave unset if the qubit exists.",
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
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();

    if (m_input)
    {
        ScheduleNow(&QuantumPhyEntity::GenerateQubitsPure,
                    qphyent,
                    owner,
                    m_input->GetStateVector(),
                    std::vector<std::string>{m_qubits.first});
    }

    Ptr<DistributeEprProtocol> distributor = GetEprProtocol();
    ScheduleNow(&DistributeEprProtocol::DistributeEpr,
                distributor,
                GetPeerOwner(),
                std::pair<std::string, std::string>{m_qubits.second, m_qubit});

    // Bell measurement of Alice's two qubits.
    Schedule(m_delay,
             &QuantumPhyEntity::ApplyGate,
             qphyent,
             owner,
             QuantumGate::CNOT,
             QuantumTensorData{},
             std::vector<std::string>{m_qubits.second, m_qubits.first});
    Schedule(m_delay,
             &QuantumPhyEntity::ApplyGate,
             qphyent,
             owner,
             QuantumGate::HADAMARD,
             QuantumTensorData{},
             std::vector<std::string>{m_qubits.first});
    Schedule(m_delay, &TeleportationSourceApplication::MeasureAndSend, this);
}

void
TeleportationSourceApplication::MeasureAndSend()
{
    NS_LOG_FUNCTION(this);
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    const unsigned zFlag = qphyent->Measure(owner, m_qubits.first).outcome;
    const unsigned xFlag = qphyent->Measure(owner, m_qubits.second).outcome;
    SendMessage(QuantumProtocolHeader({zFlag == 1, xFlag == 1}));
}

} // namespace ns3
