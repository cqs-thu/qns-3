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
    const std::string flagX = qphyent->AllocAncillaQubit();
    const std::string flagZ = qphyent->AllocAncillaQubit();
    ScheduleNow(&QuantumPhyEntity::GenerateQubitsPure,
                qphyent,
                QuantumPhyEntity::SIMULATOR_OWNER,
                QuantumState::KET_0,
                std::vector<std::string>{flagX});
    ScheduleNow(&QuantumPhyEntity::GenerateQubitsPure,
                qphyent,
                QuantumPhyEntity::SIMULATOR_OWNER,
                QuantumState::KET_0,
                std::vector<std::string>{flagZ});

    for (std::size_t rank = 1; rank + 1 < nNodes; ++rank)
    {
        const std::string former = m_qubitsFormer[rank];
        const std::string latter = m_qubitsLatter[rank];

        // Rotate the two qubits of the repeater into the Bell basis.
        ScheduleNow(&QuantumPhyEntity::ApplyGate,
                    qphyent,
                    QuantumPhyEntity::SIMULATOR_OWNER,
                    QuantumGate::CNOT,
                    QuantumTensorData{},
                    std::vector<std::string>{latter, former});
        ScheduleNow(&QuantumPhyEntity::ApplyGate,
                    qphyent,
                    QuantumPhyEntity::SIMULATOR_OWNER,
                    QuantumGate::HADAMARD,
                    QuantumTensorData{},
                    std::vector<std::string>{former});

        // Fold its flags into the ancillas, then discard its qubits.
        ScheduleNow(&QuantumPhyEntity::ApplyGate,
                    qphyent,
                    QuantumPhyEntity::SIMULATOR_OWNER,
                    QuantumGate::CNOT,
                    QuantumTensorData{},
                    std::vector<std::string>{flagX, latter});
        ScheduleNow(&QuantumPhyEntity::PartialTrace, qphyent, std::vector<std::string>{latter});
        ScheduleNow(&QuantumPhyEntity::ApplyGate,
                    qphyent,
                    QuantumPhyEntity::SIMULATOR_OWNER,
                    QuantumGate::CNOT,
                    QuantumTensorData{},
                    std::vector<std::string>{flagZ, former});
        ScheduleNow(&QuantumPhyEntity::PartialTrace, qphyent, std::vector<std::string>{former});
    }

    // The corrections of the last node, controlled by the ancillas.
    const std::string owner = GetOwner();
    ScheduleNow(&QuantumPhyEntity::ApplyControlledOperation,
                qphyent,
                owner,
                QuantumGate::PAULI_X,
                QuantumGate::CNOT,
                QuantumTensorData{},
                std::vector<std::string>{flagX},
                std::vector<std::string>{lastQubit});
    ScheduleNow(&QuantumPhyEntity::PartialTrace, qphyent, std::vector<std::string>{flagX});
    ScheduleNow(&QuantumPhyEntity::ApplyControlledOperation,
                qphyent,
                owner,
                QuantumGate::PAULI_Z,
                QuantumGate::CZ,
                QuantumTensorData{},
                std::vector<std::string>{flagZ},
                std::vector<std::string>{lastQubit});
    ScheduleNow(&QuantumPhyEntity::PartialTrace, qphyent, std::vector<std::string>{flagZ});

    ScheduleNow(&QuantumPhyEntity::Compact, qphyent);
    ScheduleNow(&EntanglementSwapAdaptedApplication::NotifyFinished, this);
}

} // namespace ns3
