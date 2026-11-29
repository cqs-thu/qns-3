/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distillation-nested-adapted-application.h"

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
                          "of two, at least two. Leave empty on Bob's node, where the "
                          "application only answers.",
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
                          "Name of the qubit that records whether every round succeeded. "
                          "As every qubit name, it must be used once in the network.",
                          StringValue("Flag"),
                          MakeStringAccessor(&DistillationNestedAdaptedApplication::m_flagQubit),
                          MakeStringChecker())
            .AddAttribute("StepInterval",
                          "Time between two consecutive steps of Alice: the distribution of "
                          "a pair or her part of a round. The same as the StepInterval of "
                          "DistillationNestedSourceApplication.",
                          TimeValue(MilliSeconds(100)),
                          MakeTimeAccessor(&DistillationNestedAdaptedApplication::m_interval),
                          MakeTimeChecker(Time(0)));
    return tid;
}

void
DistillationNestedAdaptedApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    if (m_srcQubits.empty())
    {
        // Bob's application only answers. It has no peer; Alice's has one.
        NS_ABORT_MSG_UNLESS(GetPeerOwner().empty(),
                            "The application that starts a nested distillation needs the "
                            "SrcQubits and DstQubits attributes");
        return;
    }
    NS_ABORT_MSG_UNLESS(m_srcQubits.size() == m_dstQubits.size(),
                        "SrcQubits and DstQubits must name the two qubits of the same pairs");
    const std::size_t nPairs = m_srcQubits.size();
    NS_ABORT_MSG_IF(nPairs < 2 || (nPairs & (nPairs - 1)) != 0,
                    "Nested distillation needs a power of two of pairs, got " << nPairs);
    // The flag starts as 1, "every round so far succeeded".
    GetQuantumPhyEntity()->GenerateQubitsPure(GetOwner(), QuantumState::KET_1, {m_flagQubit});
    Distillate(m_srcQubits, m_dstQubits);
}

void
DistillationNestedAdaptedApplication::Distillate(const std::vector<std::string>& srcQubits,
                                                 const std::vector<std::string>& dstQubits)
{
    NS_LOG_FUNCTION(this << srcQubits.size());
    // Alice's steps depend on her own qubits only, so each one gets a time of
    // its own: the pairs and the rounds below this round first.
    if (srcQubits.size() > 2)
    {
        Distillate(GetFirstHalf(srcQubits), GetFirstHalf(dstQubits));
        Distillate(GetSecondHalf(srcQubits), GetSecondHalf(dstQubits));
    }
    else
    {
        for (std::size_t i = 0; i < 2; ++i)
        {
            Schedule(m_occupied,
                     &DistillationNestedAdaptedApplication::DistributeEpr,
                     this,
                     std::pair<std::string, std::string>{srcQubits[i], dstQubits[i]});
            m_occupied += m_interval;
        }
    }
    Schedule(m_occupied,
             &DistillationNestedAdaptedApplication::DistillateOnce,
             this,
             srcQubits,
             dstQubits);
    m_occupied += m_interval;
}

void
DistillationNestedAdaptedApplication::DistillateOnce(const std::vector<std::string>& srcQubits,
                                                     const std::vector<std::string>& dstQubits)
{
    NS_LOG_FUNCTION(this << srcQubits.size());
    // Each half has been distilled into its first pair.
    const std::size_t half = srcQubits.size() / 2;
    // Alice's gate of the round. She does not measure: her qubit of the pair
    // that is given up keeps what would have been her outcome.
    GetQuantumPhyEntity()->ApplyGate(GetOwner(),
                                     QuantumGate::CNOT,
                                     {},
                                     {srcQubits[half], srcQubits[0]});
    // The round over all the pairs is the last one: Bob's protocol ends with it.
    const bool last = srcQubits.size() == m_srcQubits.size();
    SendMessage(
        QuantumProtocolHeader({last},
                              {srcQubits[half], dstQubits[0], dstQubits[half], m_flagQubit}));
}

void
DistillationNestedAdaptedApplication::HandleMessage(const QuantumProtocolHeader& message,
                                                    const Address& from)
{
    NS_LOG_FUNCTION(this << message << from);
    if (!m_srcQubits.empty())
    {
        // Alice: Bob has finished a round. Distilling n pairs into one takes
        // n - 1 rounds.
        NS_ABORT_MSG_UNLESS(message.GetBits().empty() && message.GetNames().empty(),
                            "Malformed distillation reply (" << message << ")");
        ++m_nRoundsDone;
        if (m_nRoundsDone + 1 == m_srcQubits.size())
        {
            // Simplify the state so that reading the result is cheap.
            GetQuantumPhyEntity()->Compact();
            NotifyFinished();
        }
        return;
    }
    const std::vector<std::string>& names = message.GetNames();
    NS_ABORT_MSG_IF(message.GetBits().size() != 1 || names.size() != 4,
                    "Malformed distillation message (" << message << ")");
    // The rounds are done in the order in which the announcements arrive.
    // Alice announces a round after the rounds it builds on, and her messages
    // take the same path, so this is the order in which she announced them.
    m_rounds.push_back({names[0], names[1], names[2], names[3], message.GetBits()[0], from});
    if (m_rounds.size() == 1)
    {
        WaitForQubits();
    }
}

void
DistillationNestedAdaptedApplication::WaitForQubits()
{
    NS_LOG_FUNCTION(this);
    // The announcement may overtake the qubits.
    ScheduleWhenOwned(GetOwner(),
                      {m_rounds.front().dstGoal, m_rounds.front().dstMeasured},
                      &DistillationNestedAdaptedApplication::FinishRound,
                      this);
}

void
DistillationNestedAdaptedApplication::FinishRound()
{
    NS_LOG_FUNCTION(this);
    const Round round = m_rounds.front();
    m_rounds.pop_front();
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;

    // Bob's gate of the round.
    qphyent->ApplyGate(GetOwner(), QuantumGate::CNOT, {}, {round.dstMeasured, round.dstGoal});
    // Bob's qubit takes the parity of the two would-be outcomes, then its
    // negation: 1 means that the round succeeds.
    qphyent->ApplyGate(simulator, QuantumGate::CNOT, {}, {round.dstMeasured, round.srcMeasured});
    qphyent->PartialTrace({round.srcMeasured});
    qphyent->ApplyGate(simulator, QuantumGate::PAULI_X, {}, {round.dstMeasured});
    // flag := flag AND success, computed into an ancilla and swapped back.
    const std::string ancilla = qphyent->AllocAncillaQubit();
    qphyent->GenerateQubitsPure(simulator, QuantumState::KET_0, {ancilla});
    qphyent->ApplyGate(simulator,
                       QuantumGate::TOFFOLI,
                       {},
                       {ancilla, round.dstMeasured, round.flag});
    qphyent->PartialTrace({round.dstMeasured});
    qphyent->ApplyGate(simulator, QuantumGate::SWAP, {}, {ancilla, round.flag});
    qphyent->PartialTrace({ancilla});

    // Tell Alice that the round is done, as Bob's verdict does in the sampled protocol.
    SendMessageTo(QuantumProtocolHeader(), round.from);
    if (!m_rounds.empty())
    {
        WaitForQubits();
    }
    if (round.last)
    {
        // The pair that is left is the result: Bob has no more work to do on it.
        NotifyFinished();
    }
}

} // namespace ns3
