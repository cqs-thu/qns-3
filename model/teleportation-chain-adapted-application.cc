/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-chain-adapted-application.h"

#include "distribute-epr-protocol.h"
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
    NS_ABORT_MSG_IF(GetPeerOwner().empty(),
                    "The first node of a teleportation chain needs a PeerOwner attribute");
    m_qubits.first = m_input->GetName();
    if (!m_input->GetStateVector().empty())
    {
        ScheduleNow(&QuantumPhyEntity::GenerateQubitsPure,
                    GetQuantumPhyEntity(),
                    GetOwner(),
                    m_input->GetStateVector(),
                    std::vector<std::string>{m_qubits.first});
    }
    Teleport();
}

void
TeleportationChainAdaptedApplication::Teleport()
{
    NS_LOG_FUNCTION(this);
    NS_ABORT_MSG_IF(GetPeerOwner().empty(),
                    "The last node of a teleportation chain cannot teleport");
    Ptr<QuantumPhyEntity> qphyent = GetQuantumPhyEntity();
    const std::string owner = GetOwner();
    m_qubits.second = m_epr.first;
    m_qubit = m_epr.second;

    Ptr<DistributeEprProtocol> distributor = GetEprProtocol();
    ScheduleNow(&DistributeEprProtocol::DistributeEpr, distributor, GetPeerOwner(), m_epr);

    // Rotate the two local qubits into the Bell basis; they become the flags
    // that select the X and Z corrections.
    Schedule(m_delay,
             &QuantumPhyEntity::ApplyGate,
             qphyent,
             owner,
             QuantumGate::CNOT,
             QuantumTensorData{},
             std::vector<std::string>{m_qubits.second, m_qubits.first});
    Schedule(m_delay,
             &QuantumPhyEntity::ApplyGate,
             qphyent,
             owner,
             QuantumGate::HADAMARD,
             QuantumTensorData{},
             std::vector<std::string>{m_qubits.first});

    if (!m_input)
    {
        // Fold the flags of the previous node into the local flags. This stands
        // in for forwarding classical outcomes, hence the noiseless owner.
        Schedule(m_delay,
                 &QuantumPhyEntity::ApplyGate,
                 qphyent,
                 QuantumPhyEntity::SIMULATOR_OWNER,
                 QuantumGate::CNOT,
                 QuantumTensorData{},
                 std::vector<std::string>{m_qubits.second, m_qubitsPred.second});
        Schedule(m_delay,
                 &QuantumPhyEntity::PartialTrace,
                 qphyent,
                 std::vector<std::string>{m_qubitsPred.second});
        Schedule(m_delay,
                 &QuantumPhyEntity::ApplyGate,
                 qphyent,
                 QuantumPhyEntity::SIMULATOR_OWNER,
                 QuantumGate::CNOT,
                 QuantumTensorData{},
                 std::vector<std::string>{m_qubits.first, m_qubitsPred.first});
        Schedule(m_delay,
                 &QuantumPhyEntity::PartialTrace,
                 qphyent,
                 std::vector<std::string>{m_qubitsPred.first});
    }

    Schedule(m_delay, &TeleportationChainAdaptedApplication::Send, this);
}

void
TeleportationChainAdaptedApplication::Send()
{
    NS_LOG_FUNCTION(this);
    SendMessage(QuantumProtocolHeader({}, {m_qubits.first, m_qubits.second, m_qubit}));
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
    ScheduleNow(&QuantumPhyEntity::ApplyControlledOperation,
                qphyent,
                owner,
                QuantumGate::PAULI_X,
                QuantumGate::CNOT,
                QuantumTensorData{},
                std::vector<std::string>{m_qubitsPred.second},
                std::vector<std::string>{m_qubits.first});
    ScheduleNow(&QuantumPhyEntity::PartialTrace,
                qphyent,
                std::vector<std::string>{m_qubitsPred.second});
    ScheduleNow(&QuantumPhyEntity::ApplyControlledOperation,
                qphyent,
                owner,
                QuantumGate::PAULI_Z,
                QuantumGate::CZ,
                QuantumTensorData{},
                std::vector<std::string>{m_qubitsPred.first},
                std::vector<std::string>{m_qubits.first});
    ScheduleNow(&QuantumPhyEntity::PartialTrace,
                qphyent,
                std::vector<std::string>{m_qubitsPred.first});
    ScheduleNow(&QuantumPhyEntity::Compact, qphyent);
    ScheduleNow(&TeleportationChainAdaptedApplication::NotifyFinished, this);
}

} // namespace ns3
