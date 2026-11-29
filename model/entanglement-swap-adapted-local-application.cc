/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "entanglement-swap-adapted-local-application.h"

#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/attribute-container.h"
#include "ns3/double.h"
#include "ns3/log.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("EntanglementSwapAdaptedLocalApplication");

NS_OBJECT_ENSURE_REGISTERED(EntanglementSwapAdaptedLocalApplication);

TypeId
EntanglementSwapAdaptedLocalApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::EntanglementSwapAdaptedLocalApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<EntanglementSwapAdaptedLocalApplication>()
            .AddAttribute("QubitsFormer",
                          "Per node, the qubit entangled with the previous node.",
                          AttributeContainerValue<StringValue>(),
                          MakeAttributeContainerAccessor<StringValue>(
                              &EntanglementSwapAdaptedLocalApplication::m_qubitsFormer),
                          MakeAttributeContainerChecker<StringValue>(MakeStringChecker()))
            .AddAttribute("QubitsLatter",
                          "Per node, the qubit entangled with the next node.",
                          AttributeContainerValue<StringValue>(),
                          MakeAttributeContainerAccessor<StringValue>(
                              &EntanglementSwapAdaptedLocalApplication::m_qubitsLatter),
                          MakeAttributeContainerChecker<StringValue>(MakeStringChecker()))
            .AddAttribute(
                "EprFidelity",
                "Fidelity of each Bell pair of the chain.",
                DoubleValue(0.95),
                MakeDoubleAccessor(&EntanglementSwapAdaptedLocalApplication::m_eprFidelity),
                MakeDoubleChecker<double>(0.0, 1.0));
    return tid;
}

void
EntanglementSwapAdaptedLocalApplication::DoDispose()
{
    NS_LOG_FUNCTION(this);
    QuantumApplication::DoDispose();
}

void
EntanglementSwapAdaptedLocalApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    ScheduleNow(&EntanglementSwapAdaptedLocalApplication::EntanglementSwapping, this);
}

void
EntanglementSwapAdaptedLocalApplication::EntanglementSwapping()
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_MSG_UNLESS(m_qubitsFormer.size() == m_qubitsLatter.size() &&
                            m_qubitsFormer.size() >= 3,
                        "QubitsFormer and QubitsLatter must name the qubits of the same nodes, "
                        "at least three");
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::size_t nNodes = m_qubitsFormer.size();
    const QuantumTensorData pair = MakeWernerState(m_eprFidelity);

    // Share a pair between two neighbors.
    auto generatePair = [&](std::size_t rank) {
        ScheduleNow(&QuantumPhyEntity::GenerateQubitsMixed,
                    qphyent,
                    QuantumPhyEntity::SIMULATOR_OWNER,
                    pair,
                    std::vector<std::string>{m_qubitsLatter[rank], m_qubitsFormer[rank + 1]});
    };
    // Apply a noiseless gate.
    auto applyGate = [&](const std::string& gate, const std::vector<std::string>& qubits) {
        ScheduleNow(&QuantumPhyEntity::ApplyGate,
                    qphyent,
                    QuantumPhyEntity::SIMULATOR_OWNER,
                    gate,
                    QuantumTensorData{},
                    qubits);
    };
    auto traceOut = [&](const std::string& qubit) {
        ScheduleNow(&QuantumPhyEntity::PartialTrace, qphyent, std::vector<std::string>{qubit});
    };

    generatePair(0);
    generatePair(1);
    // Rotate the two qubits of node 1 into the Bell basis; they are its flags.
    applyGate(QuantumGate::CNOT, {m_qubitsLatter[1], m_qubitsFormer[1]});
    applyGate(QuantumGate::HADAMARD, {m_qubitsFormer[1]});

    for (std::size_t rank = 2; rank + 1 < nNodes; ++rank)
    {
        generatePair(rank);
        const std::string former = m_qubitsFormer[rank];
        const std::string latter = m_qubitsLatter[rank];
        applyGate(QuantumGate::CNOT, {latter, former});
        applyGate(QuantumGate::HADAMARD, {former});

        // Fold the flags of the previous node into the flags of this node,
        // then discard the qubits of the previous node.
        const std::string formerPred = m_qubitsFormer[rank - 1];
        const std::string latterPred = m_qubitsLatter[rank - 1];
        applyGate(QuantumGate::CNOT, {latter, latterPred});
        traceOut(latterPred);
        applyGate(QuantumGate::CNOT, {former, formerPred});
        traceOut(formerPred);
    }

    // The corrections of the last node, controlled by the flags of the last repeater.
    const std::string owner = GetOwner();
    const std::string lastQubit = m_qubitsFormer[nNodes - 1];
    const std::string flagX = m_qubitsLatter[nNodes - 2];
    const std::string flagZ = m_qubitsFormer[nNodes - 2];
    ScheduleNow(&QuantumPhyEntity::ApplyControlledOperation,
                qphyent,
                owner,
                QuantumGate::PAULI_X,
                QuantumGate::CNOT,
                QuantumTensorData{},
                std::vector<std::string>{flagX},
                std::vector<std::string>{lastQubit});
    traceOut(flagX);
    ScheduleNow(&QuantumPhyEntity::ApplyControlledOperation,
                qphyent,
                owner,
                QuantumGate::PAULI_Z,
                QuantumGate::CZ,
                QuantumTensorData{},
                std::vector<std::string>{flagZ},
                std::vector<std::string>{lastQubit});
    traceOut(flagZ);

    ScheduleNow(&QuantumPhyEntity::Compact, qphyent);
    ScheduleNow(&EntanglementSwapAdaptedLocalApplication::NotifyFinished, this);
}

} // namespace ns3
