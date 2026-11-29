/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distillation-nested-destination-application.h"

#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/log.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("DistillationNestedDestinationApplication");

NS_OBJECT_ENSURE_REGISTERED(DistillationNestedDestinationApplication);

TypeId
DistillationNestedDestinationApplication::GetTypeId()
{
    static TypeId tid = TypeId("ns3::DistillationNestedDestinationApplication")
                            .SetParent<QuantumApplication>()
                            .SetGroupName("Quantum")
                            .AddConstructor<DistillationNestedDestinationApplication>();
    return tid;
}

uint32_t
DistillationNestedDestinationApplication::GetNRoundsDone() const
{
    return m_nRoundsDone;
}

bool
DistillationNestedDestinationApplication::IsSuccessful() const
{
    return m_nRoundsDone > 0 && m_win;
}

void
DistillationNestedDestinationApplication::HandleMessage(const QuantumProtocolHeader& message,
                                                        const Address& from)
{
    NS_LOG_FUNCTION(this << message << from);
    NS_ABORT_MSG_IF(message.GetBits().size() != 2 || message.GetNames().size() != 2,
                    "Malformed distillation message (" << message << ")");
    // The rounds are done in the order in which the messages arrive. Alice
    // announces a round after the rounds it builds on, and her messages take
    // the same path, so this is the order in which she announced them.
    const bool outcomeAlice = message.GetBits()[0];
    const bool last = message.GetBits()[1];
    m_rounds.push_back({outcomeAlice, last, message.GetNames()[0], message.GetNames()[1], from});
    if (m_rounds.size() == 1)
    {
        WaitForQubits();
    }
}

void
DistillationNestedDestinationApplication::WaitForQubits()
{
    NS_LOG_FUNCTION(this);
    // The announcement may overtake the qubits.
    ScheduleWhenOwned(GetOwner(),
                      {m_rounds.front().goal, m_rounds.front().meas},
                      &DistillationNestedDestinationApplication::MeasureAndReply,
                      this);
}

void
DistillationNestedDestinationApplication::MeasureAndReply()
{
    NS_LOG_FUNCTION(this);
    const Round round = m_rounds.front();
    m_rounds.pop_front();

    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    qphyent->ApplyGate(owner, QuantumGate::CNOT, {}, {round.meas, round.goal});
    const bool outcomeBob = qphyent->Measure(owner, round.meas).outcome == 1;

    const bool win = round.outcomeAlice == outcomeBob;
    ++m_nRoundsDone;
    m_win = m_win && win;
    SendMessageTo(QuantumProtocolHeader({win}), round.from);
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
