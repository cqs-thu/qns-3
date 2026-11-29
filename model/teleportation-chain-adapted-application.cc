/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-chain-adapted-application.h"

#include "quantum-phy-entity.h"
#include "qubit.h"

#include "ns3/abort.h"
#include "ns3/log.h"
#include "ns3/pair.h"
#include "ns3/pointer.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("TeleportationChainAdaptedApplication");

NS_OBJECT_ENSURE_REGISTERED(TeleportationChainAdaptedApplication);

TypeId
TeleportationChainAdaptedApplication::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::TeleportationChainAdaptedApplication")
            .SetParent<QuantumApplication>()
            .SetGroupName("Quantum")
            .AddConstructor<TeleportationChainAdaptedApplication>()
            .AddAttribute("Epr",
                          "The Bell pair to share with the next node: the local qubit and "
                          "the qubit sent onward. Both empty at the last node.",
                          PairValue<StringValue, StringValue>(),
                          MakePairAccessor<StringValue, StringValue>(
                              &TeleportationChainAdaptedApplication::m_epr),
                          MakePairChecker<StringValue, StringValue>())
            .AddAttribute("Input",
                          "The qubit to teleport; set at the first node only.",
                          PointerValue(),
                          MakePointerAccessor(&TeleportationChainAdaptedApplication::m_input),
                          MakePointerChecker<Qubit>())
            .AddAttribute("LocalOperationDelay",
                          "Time between the creation of the Bell pair and the local "
                          "operations. The qubits involved are on the node, so the wait need "
                          "not cover the distribution of the pair.",
                          TimeValue(MilliSeconds(100)),
                          MakeTimeAccessor(&TeleportationChainAdaptedApplication::m_delay),
                          MakeTimeChecker(Time(0)));
    return tid;
}

void
TeleportationChainAdaptedApplication::DoDispose()
{
    NS_LOG_FUNCTION(this);
    m_input = nullptr;
    QuantumApplication::DoDispose();
}

void
TeleportationChainAdaptedApplication::DoStartApplication()
{
    NS_LOG_FUNCTION(this);
    if (!m_input)
    {
        return;
    }
    // The first node of the chain starts the teleportation.
    m_qubits.first = m_input->GetName();
    if (!m_input->GetStateVector().empty())
    {
        GetQuantumPhyEntity()->GenerateQubitsPure(GetOwner(),
                                                  m_input->GetStateVector(),
                                                  {m_qubits.first});
    }
    // The qubit to teleport may also be one that the script made or that
    // another protocol of the node frees; the application takes it first.
    ScheduleWhenOwned(GetOwner(),
                      {m_qubits.first},
                      &TeleportationChainAdaptedApplication::Teleport,
                      this);
}

void
TeleportationChainAdaptedApplication::Teleport()
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_MSG_IF(GetPeerOwner().empty(),
                    "A node that teleports onward needs a PeerOwner attribute; only the last "
                    "node of a teleportation chain has none");
    m_qubits.second = m_epr.first;
    m_qubit = m_epr.second;
    DistributeEpr(m_epr);
    Schedule(m_delay, &TeleportationChainAdaptedApplication::RotateAndSend, this);
}

void
TeleportationChainAdaptedApplication::RotateAndSend()
{
    NS_LOG_FUNCTION(this);
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;

    // Rotate the two local qubits into the Bell basis; they become the flags
    // that select the X and Z corrections.
    qphyent->ApplyGate(owner, QuantumGate::CNOT, {}, {m_qubits.second, m_qubits.first});
    qphyent->ApplyGate(owner, QuantumGate::HADAMARD, {}, {m_qubits.first});

    if (!m_input)
    {
        // Fold the flags of the previous node into the local flags. This stands
        // in for forwarding classical outcomes, hence the noiseless owner.
        qphyent->ApplyGate(simulator,
                           QuantumGate::CNOT,
                           {},
                           {m_qubits.second, m_qubitsPred.second});
        qphyent->PartialTrace({m_qubitsPred.second});
        qphyent->ApplyGate(simulator, QuantumGate::CNOT, {}, {m_qubits.first, m_qubitsPred.first});
        qphyent->PartialTrace({m_qubitsPred.first});
    }

    // Tell the next node the names of the qubits involved in this hop.
    SendMessage(QuantumProtocolHeader({}, {m_qubits.first, m_qubits.second, m_qubit}));
    // The part of this node is over. Its two flags stay in its memory until
    // the next node has folded them into its own.
    NotifyFinished();
}

void
TeleportationChainAdaptedApplication::HandleMessage(const QuantumProtocolHeader& message,
                                                    const Address& from)
{
    NS_LOG_FUNCTION(this << message << from);
    const std::vector<std::string>& fields = message.GetNames();
    NS_ABORT_MSG_IF(fields.size() != 3, "Malformed teleportation message (" << message << ")");
    m_qubitsPred = {fields[0], fields[1]};
    m_qubits.first = fields[2];
    // The names may overtake the qubit; the node goes on when it holds it.
    ScheduleWhenOwned(GetOwner(),
                      {m_qubits.first},
                      &TeleportationChainAdaptedApplication::Proceed,
                      this);
}

void
TeleportationChainAdaptedApplication::Proceed()
{
    NS_LOG_FUNCTION(this);
    if (!m_epr.first.empty() || !m_epr.second.empty())
    {
        Teleport();
        return;
    }

    // The last node applies the corrections, controlled by the flags.
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    qphyent->ApplyControlledOperation(owner,
                                      QuantumGate::PAULI_X,
                                      QuantumGate::CNOT,
                                      {},
                                      {m_qubitsPred.second},
                                      {m_qubits.first});
    qphyent->PartialTrace({m_qubitsPred.second});
    qphyent->ApplyControlledOperation(owner,
                                      QuantumGate::PAULI_Z,
                                      QuantumGate::CZ,
                                      {},
                                      {m_qubitsPred.first},
                                      {m_qubits.first});
    qphyent->PartialTrace({m_qubitsPred.first});
    // Simplify the state so that reading the result is cheap.
    qphyent->Compact();
    NotifyFinished();
}

} // namespace ns3
