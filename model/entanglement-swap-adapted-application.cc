/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "entanglement-swap-adapted-application.h"

#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/attribute-container.h"
#include "ns3/log.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("EntanglementSwapAdaptedApplication");

NS_OBJECT_ENSURE_REGISTERED(EntanglementSwapAdaptedApplication);

TypeId
EntanglementSwapAdaptedApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::EntanglementSwapAdaptedApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<EntanglementSwapAdaptedApplication>()
            .AddAttribute("QubitsFormer",
                          "Per node, the qubit entangled with the previous node.",
                          AttributeContainerValue<StringValue>(),
                          MakeAttributeContainerAccessor<StringValue>(
                              &EntanglementSwapAdaptedApplication::m_qubitsFormer),
                          MakeAttributeContainerChecker<StringValue>(MakeStringChecker()))
            .AddAttribute("QubitsLatter",
                          "Per node, the qubit entangled with the next node.",
                          AttributeContainerValue<StringValue>(),
                          MakeAttributeContainerAccessor<StringValue>(
                              &EntanglementSwapAdaptedApplication::m_qubitsLatter),
                          MakeAttributeContainerChecker<StringValue>(MakeStringChecker()));
    return tid;
}

void
EntanglementSwapAdaptedApplication::DoDispose()
{
    NS_LOG_FUNCTION(this);
    QuantumApplication::DoDispose();
}

void
EntanglementSwapAdaptedApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_MSG_UNLESS(m_qubitsFormer.size() == m_qubitsLatter.size() &&
                            m_qubitsFormer.size() >= 2,
                        "QubitsFormer and QubitsLatter must name the qubits of the same nodes");
    // The chain is swapped once every pair is in place: node i shares its
    // latter qubit with the former qubit of node i + 1.
    std::vector<std::string> qubits;
    for (std::size_t rank = 0; rank + 1 < m_qubitsFormer.size(); ++rank)
    {
        qubits.push_back(m_qubitsLatter[rank]);
        qubits.push_back(m_qubitsFormer[rank + 1]);
    }
    ScheduleWhenOwned(QuantumPhyEntity::SIMULATOR_OWNER,
                      qubits,
                      &EntanglementSwapAdaptedApplication::EntanglementSwapping,
                      this);
}

void
EntanglementSwapAdaptedApplication::EntanglementSwapping()
{
    NS_LOG_FUNCTION(this);
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::size_t nNodes = m_qubitsFormer.size();
    const std::string lastQubit = m_qubitsFormer[nNodes - 1];

    // The ancillas accumulate the parity of the X and Z flags of all repeaters.
    const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;
    const std::string flagX = qphyent->AllocAncillaQubit();
    const std::string flagZ = qphyent->AllocAncillaQubit();
    qphyent->GenerateQubitsPure(simulator, QuantumState::KET_0, {flagX});
    qphyent->GenerateQubitsPure(simulator, QuantumState::KET_0, {flagZ});

    for (std::size_t rank = 1; rank + 1 < nNodes; ++rank)
    {
        const std::string former = m_qubitsFormer[rank];
        const std::string latter = m_qubitsLatter[rank];

        // Rotate the two qubits of the repeater into the Bell basis.
        qphyent->ApplyGate(simulator, QuantumGate::CNOT, {}, {latter, former});
        qphyent->ApplyGate(simulator, QuantumGate::HADAMARD, {}, {former});

        // Fold its flags into the ancillas, then discard its qubits.
        qphyent->ApplyGate(simulator, QuantumGate::CNOT, {}, {flagX, latter});
        qphyent->PartialTrace({latter});
        qphyent->ApplyGate(simulator, QuantumGate::CNOT, {}, {flagZ, former});
        qphyent->PartialTrace({former});
    }

    // The corrections of the last node, controlled by the ancillas.
    const std::string owner = GetOwner();
    qphyent->ApplyControlledOperation(owner,
                                      QuantumGate::PAULI_X,
                                      QuantumGate::CNOT,
                                      {},
                                      {flagX},
                                      {lastQubit});
    qphyent->PartialTrace({flagX});
    qphyent->ApplyControlledOperation(owner,
                                      QuantumGate::PAULI_Z,
                                      QuantumGate::CZ,
                                      {},
                                      {flagZ},
                                      {lastQubit});
    qphyent->PartialTrace({flagZ});

    // Simplify the state so that reading the result is cheap.
    qphyent->Compact();
    NotifyFinished();
}

} // namespace ns3
