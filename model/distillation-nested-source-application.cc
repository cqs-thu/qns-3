/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distillation-nested-source-application.h"

#include "quantum-basis.h"
#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/attribute-container.h"
#include "ns3/log.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("DistillationNestedSourceApplication");

NS_OBJECT_ENSURE_REGISTERED(DistillationNestedSourceApplication);

TypeId
DistillationNestedSourceApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::DistillationNestedSourceApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<DistillationNestedSourceApplication>()
            .AddAttribute("SrcQubits",
                          "Alice's qubits, one per Bell pair; their number must be a power "
                          "of two, at least two.",
                          AttributeContainerValue<StringValue>(),
                          MakeAttributeContainerAccessor<StringValue>(
                              &DistillationNestedSourceApplication::m_srcQubits),
                          MakeAttributeContainerChecker<StringValue>(MakeStringChecker()))
            .AddAttribute("DstQubits",
                          "Bob's qubits, one per Bell pair.",
                          AttributeContainerValue<StringValue>(),
                          MakeAttributeContainerAccessor<StringValue>(
                              &DistillationNestedSourceApplication::m_dstQubits),
                          MakeAttributeContainerChecker<StringValue>(MakeStringChecker()))
            .AddAttribute("StepInterval",
                          "Time between two consecutive steps of the protocol: the "
                          "distribution of a pair or Alice's part of a round.",
                          TimeValue(MilliSeconds(100)),
                          MakeTimeAccessor(&DistillationNestedSourceApplication::m_interval),
                          MakeTimeChecker(Time(0)));
    return tid;
}

uint32_t
DistillationNestedSourceApplication::GetNRoundsDone() const
{
    return m_nRoundsDone;
}

bool
DistillationNestedSourceApplication::IsSuccessful() const
{
    return m_nRoundsDone > 0 && m_win;
}

void
DistillationNestedSourceApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_MSG_UNLESS(m_srcQubits.size() == m_dstQubits.size(),
                        "SrcQubits and DstQubits must name the two qubits of the same pairs");
    const std::size_t nPairs = m_srcQubits.size();
    NS_ABORT_MSG_IF(nPairs < 2 || (nPairs & (nPairs - 1)) != 0,
                    "Nested distillation needs a power of two of pairs, got " << nPairs);
    Distillate(m_srcQubits, m_dstQubits);
}

void
DistillationNestedSourceApplication::Distillate(const std::vector<std::string>& srcQubits,
                                                const std::vector<std::string>& dstQubits)
{
    NS_LOG_FUNCTION(this << srcQubits.size());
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
                     &DistillationNestedSourceApplication::DistributeEpr,
                     this,
                     std::pair<std::string, std::string>{srcQubits[i], dstQubits[i]});
            m_occupied += m_interval;
        }
    }
    Schedule(m_occupied,
             &DistillationNestedSourceApplication::DistillateOnce,
             this,
             srcQubits,
             dstQubits);
    m_occupied += m_interval;
}

void
DistillationNestedSourceApplication::DistillateOnce(const std::vector<std::string>& srcQubits,
                                                    const std::vector<std::string>& dstQubits)
{
    NS_LOG_FUNCTION(this << srcQubits.size());
    // Each half has been distilled into its first pair.
    const std::size_t half = srcQubits.size() / 2;
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    qphyent->ApplyGate(owner, QuantumGate::CNOT, {}, {srcQubits[half], srcQubits[0]});
    const unsigned outcome = qphyent->Measure(owner, srcQubits[half]).outcome;
    // The round over all the pairs is the last one: Bob's protocol ends with it.
    const bool last = srcQubits.size() == m_srcQubits.size();
    SendMessage(QuantumProtocolHeader({outcome == 1, last}, {dstQubits[0], dstQubits[half]}));
}

void
DistillationNestedSourceApplication::HandleMessage(const QuantumProtocolHeader& message,
                                                   const Address& from)
{
    NS_LOG_FUNCTION(this << message << from);
    NS_ABORT_MSG_IF(message.GetBits().size() != 1,
                    "Malformed distillation verdict (" << message << ")");
    ++m_nRoundsDone;
    m_win = m_win && message.GetBits()[0];
    // Distilling n pairs into one takes n - 1 rounds.
    if (m_nRoundsDone + 1 == m_srcQubits.size())
    {
        NotifyFinished();
    }
}

} // namespace ns3
