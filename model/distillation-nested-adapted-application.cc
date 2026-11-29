/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distillation-nested-adapted-application.h"

#include "distribute-epr-protocol.h"
#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/attribute-container.h"
#include "ns3/log.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("DistillationNestedAdaptedApplication");

NS_OBJECT_ENSURE_REGISTERED(DistillationNestedAdaptedApplication);

TypeId
DistillationNestedAdaptedApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::DistillationNestedAdaptedApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<DistillationNestedAdaptedApplication>()
            .AddAttribute("SrcQubits",
                          "Alice's qubits, one per Bell pair; their number must be a power "
                          "of two, at least two.",
                          AttributeContainerValue<StringValue>(),
                          MakeAttributeContainerAccessor<StringValue>(
                              &DistillationNestedAdaptedApplication::m_srcQubits),
                          MakeAttributeContainerChecker<StringValue>(MakeStringChecker()))
            .AddAttribute("DstQubits",
                          "Bob's qubits, one per Bell pair.",
                          AttributeContainerValue<StringValue>(),
                          MakeAttributeContainerAccessor<StringValue>(
                              &DistillationNestedAdaptedApplication::m_dstQubits),
                          MakeAttributeContainerChecker<StringValue>(MakeStringChecker()))
            .AddAttribute("FlagQubit",
                          "Name of the qubit that records whether every round succeeded.",
                          StringValue("Flag"),
                          MakeStringAccessor(&DistillationNestedAdaptedApplication::m_flagQubit),
                          MakeStringChecker());
    return tid;
}

void
DistillationNestedAdaptedApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_MSG_UNLESS(m_srcQubits.size() == m_dstQubits.size(),
                        "SrcQubits and DstQubits must name the two qubits of the same pairs");
    const std::size_t nPairs = m_srcQubits.size();
    NS_ABORT_MSG_IF(nPairs < 2 || (nPairs & (nPairs - 1)) != 0,
                    "Nested distillation needs a power of two of pairs, got " << nPairs);

    // The flag starts as 1, "every round so far succeeded".
    GetQuantumPhyEntity()->GenerateQubitsPure(GetOwner(), QuantumState::KET_1, {m_flagQubit});
    m_steps.clear();
    m_nextStep = 0;
    Plan(m_srcQubits, m_dstQubits);
    ScheduleNow(&DistillationNestedAdaptedApplication::RunNextStep, this);
}

void
DistillationNestedAdaptedApplication::Plan(const std::vector<std::string>& srcQubits,
                                           const std::vector<std::string>& dstQubits)
{
    NS_LOG_FUNCTION(this << srcQubits.size());
    if (srcQubits.size() > 2)
    {
        Plan(GetFirstHalf(srcQubits), GetFirstHalf(dstQubits));
        Plan(GetSecondHalf(srcQubits), GetSecondHalf(dstQubits));
    }
    else
    {
        for (std::size_t i = 0; i < 2; ++i)
        {
            m_steps.push_back({false, {srcQubits[i]}, {dstQubits[i]}});
        }
    }
    m_steps.push_back({true, srcQubits, dstQubits});
}

void
DistillationNestedAdaptedApplication::RunNextStep()
{
    NS_LOG_FUNCTION(this << m_nextStep);
    if (m_nextStep == m_steps.size())
    {
        GetQuantumPhyEntity()->Compact();
        NotifyFinished();
        return;
    }
    const Step& step = m_steps[m_nextStep++];
    if (step.isRound)
    {
        DistillateOnce(step.srcQubits, step.dstQubits);
        ScheduleNow(&DistillationNestedAdaptedApplication::RunNextStep, this);
    }
    else
    {
        GetEprProtocol()->DistributeEpr(GetPeerOwner(), {step.srcQubits[0], step.dstQubits[0]});
        ScheduleWhenOwned(GetPeerOwner(),
                          step.dstQubits,
                          &DistillationNestedAdaptedApplication::RunNextStep,
                          this);
    }
}

void
DistillationNestedAdaptedApplication::DistillateOnce(const std::vector<std::string>& srcQubits,
                                                     const std::vector<std::string>& dstQubits)
{
    NS_LOG_FUNCTION(this << srcQubits.size());
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;
    const std::size_t half = srcQubits.size() / 2;
    const std::pair<std::string, std::string> goal{srcQubits[0], dstQubits[0]};
    const std::pair<std::string, std::string> meas{srcQubits[half], dstQubits[half]};

    // The local gates of the round, by Alice and by Bob.
    qphyent->ApplyGate(owner, QuantumGate::CNOT, {}, {meas.first, goal.first});
    qphyent->ApplyGate(GetPeerOwner(), QuantumGate::CNOT, {}, {meas.second, goal.second});

    // Bob's qubit takes the parity of the two would-be outcomes, then its
    // negation: 1 means that the round succeeds.
    qphyent->ApplyGate(simulator, QuantumGate::CNOT, {}, {meas.second, meas.first});
    qphyent->PartialTrace({meas.first});
    qphyent->ApplyGate(simulator, QuantumGate::PAULI_X, {}, {meas.second});

    // flag := flag AND success, computed into an ancilla and swapped back.
    const std::string ancilla = qphyent->AllocAncillaQubit();
    qphyent->GenerateQubitsPure(owner, QuantumState::KET_0, {ancilla});
    qphyent->ApplyGate(simulator, QuantumGate::TOFFOLI, {}, {ancilla, meas.second, m_flagQubit});
    qphyent->PartialTrace({meas.second});
    qphyent->ApplyGate(simulator, QuantumGate::SWAP, {}, {ancilla, m_flagQubit});
    qphyent->PartialTrace({ancilla});
}

} // namespace ns3
