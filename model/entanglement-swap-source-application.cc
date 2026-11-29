/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "entanglement-swap-source-application.h"

#include "quantum-phy-entity.h"

#include "ns3/log.h"
#include "ns3/pair.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("EntanglementSwapSourceApplication");

NS_OBJECT_ENSURE_REGISTERED(EntanglementSwapSourceApplication);

TypeId
EntanglementSwapSourceApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::EntanglementSwapSourceApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<EntanglementSwapSourceApplication>()
            .AddAttribute("Qubits",
                          "The qubit entangled with the previous node and the qubit "
                          "entangled with the next node.",
                          PairValue<StringValue, StringValue>(),
                          MakePairAccessor<StringValue, StringValue>(
                              &EntanglementSwapSourceApplication::m_qubits),
                          MakePairChecker<StringValue, StringValue>());
    return tid;
}

void
EntanglementSwapSourceApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    // The repeater measures once it holds both qubits; one of them comes from
    // the previous node.
    ScheduleWhenOwned(GetOwner(),
                      {m_qubits.first, m_qubits.second},
                      &EntanglementSwapSourceApplication::MeasureAndSend,
                      this);
}

void
EntanglementSwapSourceApplication::MeasureAndSend()
{
    NS_LOG_FUNCTION(this);
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();

    // The rotation into the Bell basis is modeled as noiseless.
    qphyent->ApplyGate(QuantumPhyEntity::SIMULATOR_OWNER,
                       QuantumGate::CNOT,
                       {},
                       {m_qubits.second, m_qubits.first});
    qphyent->ApplyGate(QuantumPhyEntity::SIMULATOR_OWNER,
                       QuantumGate::HADAMARD,
                       {},
                       {m_qubits.first});
    const unsigned zFlag = qphyent->Measure(owner, m_qubits.first).outcome;
    const unsigned xFlag = qphyent->Measure(owner, m_qubits.second).outcome;
    ScheduleNow(&QuantumPhyEntity::PartialTrace,
                qphyent,
                std::vector<std::string>{m_qubits.first, m_qubits.second});

    SendMessage(QuantumProtocolHeader({zFlag == 1, xFlag == 1}));
}

} // namespace ns3
