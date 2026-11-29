/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distillation-source-application.h"

#include "distribute-epr-protocol.h"
#include "quantum-phy-entity.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/pair.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("DistillationSourceApplication");

NS_OBJECT_ENSURE_REGISTERED(DistillationSourceApplication);

TypeId
DistillationSourceApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::DistillationSourceApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<DistillationSourceApplication>()
            .AddAttribute("EprGoal",
                          "The pair to keep: Alice's qubit and Bob's qubit.",
                          PairValue<StringValue, StringValue>(),
                          MakePairAccessor<StringValue, StringValue>(
                              &DistillationSourceApplication::m_eprGoal),
                          MakePairChecker<StringValue, StringValue>())
            .AddAttribute("EprMeasured",
                          "The pair to measure: Alice's qubit and Bob's qubit.",
                          PairValue<StringValue, StringValue>(),
                          MakePairAccessor<StringValue, StringValue>(
                              &DistillationSourceApplication::m_eprMeas),
                          MakePairChecker<StringValue, StringValue>())
            .AddAttribute("StepInterval",
                          "Time between the distribution of the first pair, the distribution "
                          "of the second pair, and Alice's measurement.",
                          TimeValue(MilliSeconds(100)),
                          MakeTimeAccessor(&DistillationSourceApplication::m_interval),
                          MakeTimeChecker(Time(0)));
    return tid;
}

bool
DistillationSourceApplication::IsDone() const
{
    return m_done;
}

bool
DistillationSourceApplication::IsSuccessful() const
{
    return m_done && m_win;
}

void
DistillationSourceApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    Ptr<DistributeEprProtocol> distributor = GetEprProtocol();
    ScheduleNow(&DistributeEprProtocol::DistributeEpr, distributor, GetPeerOwner(), m_eprGoal);
    Schedule(m_interval,
             &DistributeEprProtocol::DistributeEpr,
             distributor,
             GetPeerOwner(),
             m_eprMeas);
    Schedule(2 * m_interval, &DistillationSourceApplication::MeasureAndSend, this);
}

void
DistillationSourceApplication::MeasureAndSend()
{
    NS_LOG_FUNCTION(this);
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    qphyent->ApplyGate(owner, QuantumGate::CNOT, {}, {m_eprMeas.first, m_eprGoal.first});
    const unsigned outcome = qphyent->Measure(owner, m_eprMeas.first).outcome;
    SendMessage(QuantumProtocolHeader({outcome == 1}));
}

void
DistillationSourceApplication::HandleMessage(const QuantumProtocolHeader& message,
                                             const Address& from)
{
    NS_LOG_FUNCTION(this << message << from);
    NS_ABORT_MSG_IF(message.GetBits().size() != 1,
                    "Malformed distillation verdict (" << message << ")");
    m_done = true;
    m_win = message.GetBits()[0];
    NotifyFinished();
}

} // namespace ns3
