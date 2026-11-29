/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "quantum-phy-entity.h"

#include "quantum-channel.h"
#include "quantum-error-model.h"
#include "quantum-memory.h"
#include "quantum-node.h"
#include "quantum-operation.h"
#include "tensor-network-backend.h"

#include "ns3/abort.h"
#include "ns3/double.h"
#include "ns3/event-impl.h"
#include "ns3/log.h"
#include "ns3/node.h"
#include "ns3/object-factory.h"
#include "ns3/pointer.h"
#include "ns3/random-variable-stream.h"
#include "ns3/simulator.h"
#include "ns3/type-id.h"

#include <algorithm>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("QuantumPhyEntity");

NS_OBJECT_ENSURE_REGISTERED(QuantumPhyEntity);

TypeId
QuantumPhyEntity::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::QuantumPhyEntity")
            .SetParent<Object>()
            .SetGroupName("Quantum")
            .AddConstructor<QuantumPhyEntity>()
            .AddAttribute("BackendType",
                          "TypeId of the QuantumBackend that stores the quantum state.",
                          TypeIdValue(TensorNetworkBackend::GetTypeId()),
                          MakeTypeIdAccessor(&QuantumPhyEntity::m_backendType),
                          MakeTypeIdChecker())
            .AddAttribute("DefaultMemoryErrorModel",
                          "Memory noise of the qubits of an owner without a model of its own. "
                          "A TimeDephasingErrorModel with default attributes if left unset.",
                          PointerValue(),
                          MakePointerAccessor(&QuantumPhyEntity::m_defaultMemoryModel),
                          MakePointerChecker<QuantumErrorModel>())
            .AddAttribute("DefaultGateErrorModel",
                          "Noise of a gate without a model of its own. "
                          "A GateDephasingErrorModel with default attributes if left unset.",
                          PointerValue(),
                          MakePointerAccessor(&QuantumPhyEntity::m_defaultGateModel),
                          MakePointerChecker<QuantumErrorModel>())
            .AddAttribute("DefaultChannelErrorModel",
                          "Noise of a quantum channel without a model of its own. "
                          "A DepolarizingErrorModel with default attributes if left unset.",
                          PointerValue(),
                          MakePointerAccessor(&QuantumPhyEntity::m_defaultChannelModel),
                          MakePointerChecker<QuantumErrorModel>())
            .AddTraceSource("Measure",
                            "A qubit has been measured.",
                            MakeTraceSourceAccessor(&QuantumPhyEntity::m_measureTrace),
                            "ns3::QuantumPhyEntity::MeasureTracedCallback");
    return tid;
}

QuantumPhyEntity::QuantumPhyEntity()
    : m_simulatorMemory(CreateObject<QuantumMemory>()),
      m_random(CreateObject<UniformRandomVariable>())
{
    NS_LOG_FUNCTION(this);
}

QuantumPhyEntity::~QuantumPhyEntity()
{
    NS_LOG_FUNCTION(this);
}

void
QuantumPhyEntity::NotifyConstructionCompleted()
{
    NS_LOG_FUNCTION(this);
    Object::NotifyConstructionCompleted();
    // Attribute construction has run: create the backend that was asked for
    // and fill in the models the user did not set.
    ObjectFactory factory;
    factory.SetTypeId(m_backendType);
    m_backend = factory.Create<QuantumBackend>();
    if (!m_defaultMemoryModel)
    {
        m_defaultMemoryModel = CreateObject<TimeDephasingErrorModel>();
    }
    if (!m_defaultGateModel)
    {
        m_defaultGateModel = CreateObject<GateDephasingErrorModel>();
    }
    if (!m_defaultChannelModel)
    {
        m_defaultChannelModel = CreateObject<DepolarizingErrorModel>();
    }
}

void
QuantumPhyEntity::DoDispose()
{
    NS_LOG_FUNCTION(this);
    // Release the objects that point back to this entity. The backend stays, so
    // that results can still be read after Simulator::Destroy().
    m_nodes.clear();
    m_waiting.clear();
    Object::DoDispose();
}

Ptr<QuantumBackend>
QuantumPhyEntity::GetBackend() const
{
    return m_backend;
}

void
QuantumPhyEntity::SetBackend(Ptr<QuantumBackend> backend)
{
    NS_LOG_FUNCTION(this << backend);
    NS_ABORT_MSG_UNLESS(backend, "A quantum physical entity needs a backend");
    NS_ABORT_MSG_UNLESS(m_qubitTime.empty(), "The backend cannot be replaced once qubits exist");
    m_backend = backend;
}

Ptr<QuantumNode>
QuantumPhyEntity::AddNode(Ptr<Node> node, const std::string& owner)
{
    NS_LOG_FUNCTION(this << node << owner);
    NS_ABORT_MSG_IF(owner.empty(), "A quantum node needs an owner name");
    NS_ABORT_MSG_IF(owner == SIMULATOR_OWNER, "The owner name " << owner << " is reserved");
    NS_ABORT_MSG_IF(m_nodes.count(owner), "The owner name " << owner << " is already in use");
    NS_ABORT_MSG_IF(node->GetObject<QuantumNode>(), "The node is already a quantum node");

    Ptr<QuantumNode> quantumNode = CreateObject<QuantumNode>(Ptr<QuantumPhyEntity>(this), owner);
    node->AggregateObject(quantumNode);
    m_nodes[owner] = quantumNode;
    m_owners.push_back(owner);
    return quantumNode;
}

Ptr<QuantumNode>
QuantumPhyEntity::GetQuantumNode(const std::string& owner) const
{
    auto it = m_nodes.find(owner);
    NS_ABORT_MSG_IF(it == m_nodes.end(), "No quantum node is owned by " << owner);
    return it->second;
}

std::vector<std::string>
QuantumPhyEntity::GetOwners() const
{
    return m_owners;
}

Ptr<QuantumMemory>
QuantumPhyEntity::GetMemory(const std::string& owner) const
{
    return owner == SIMULATOR_OWNER ? m_simulatorMemory : GetQuantumNode(owner)->GetQuantumMemory();
}

void
QuantumPhyEntity::RegisterQubits(const std::string& owner, const std::vector<std::string>& qubits)
{
    Ptr<QuantumMemory> memory = GetMemory(owner);
    Ptr<QuantumErrorModel> model = GetMemoryModel(owner);
    for (const auto& qubit : qubits)
    {
        memory->AddQubit(qubit);
        m_qubitModel[qubit] = model;
        m_qubitTime[qubit] = Simulator::Now();
    }
    NotifyOwned();
}

Ptr<QuantumErrorModel>
QuantumPhyEntity::GetMemoryModel(const std::string& owner) const
{
    // A node holds its own memory noise model; the entity has the default.
    Ptr<QuantumErrorModel> model =
        owner == SIMULATOR_OWNER ? nullptr : GetQuantumNode(owner)->GetMemoryErrorModel();
    return model ? model : m_defaultMemoryModel;
}

void
QuantumPhyEntity::GenerateQubitsPure(const std::string& owner,
                                     const QuantumTensorData& data,
                                     const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    m_backend->GenerateQubitsPure(owner, data, qubits);
    RegisterQubits(owner, qubits);
}

void
QuantumPhyEntity::GenerateQubitsMixed(const std::string& owner,
                                      const QuantumTensorData& data,
                                      const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    m_backend->GenerateQubitsMixed(owner, data, qubits);
    RegisterQubits(owner, qubits);
}

void
QuantumPhyEntity::ApplyGate(const std::string& owner,
                            const std::string& gate,
                            const QuantumTensorData& data,
                            const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << gate << qubits.size());
    NS_ABORT_MSG_UNLESS(IsOwner(owner, qubits),
                        owner << " applies " << gate << " to a qubit it does not own");
    for (const auto& qubit : qubits)
    {
        ApplyMemoryNoise(qubit);
    }
    m_backend->ApplyGate(owner, gate, data, qubits);
    if (owner != SIMULATOR_OWNER)
    {
        ApplyGateNoise(owner, gate, qubits);
    }
}

void
QuantumPhyEntity::ApplyOperation(const QuantumOperation& operation,
                                 const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << qubits.size());
    m_backend->ApplyOperation(operation, qubits);
    for (const auto& qubit : qubits)
    {
        m_qubitTime[qubit] = Simulator::Now();
    }
}

void
QuantumPhyEntity::ApplyControlledOperation(const std::string& origOwner,
                                           const std::string& origGate,
                                           const std::string& gate,
                                           const QuantumTensorData& data,
                                           const std::vector<std::string>& controlQubits,
                                           const std::vector<std::string>& targetQubits)
{
    NS_LOG_FUNCTION(this << origOwner << origGate << gate);
    // A controlled gate takes its targets first; see the standard gates.
    std::vector<std::string> qubits = targetQubits;
    qubits.insert(qubits.end(), controlQubits.begin(), controlQubits.end());
    // The gate stands for an operation of origOwner that a classical message
    // would have selected, so the qubits may be at different nodes.
    NS_ABORT_MSG_UNLESS(IsOwner(SIMULATOR_OWNER, qubits),
                        origOwner << " applies " << origGate
                                  << " while one of the qubits is crossing a channel");
    for (const auto& qubit : qubits)
    {
        ApplyMemoryNoise(qubit);
    }
    m_backend->ApplyGate(SIMULATOR_OWNER, gate, data, qubits);
    if (origOwner != SIMULATOR_OWNER)
    {
        ApplyGateNoise(origOwner, origGate, targetQubits);
    }
}

QuantumMeasurement
QuantumPhyEntity::Measure(const std::string& owner, const std::string& qubit)
{
    NS_LOG_FUNCTION(this << owner << qubit);
    NS_ABORT_MSG_UNLESS(IsOwner(owner, {qubit}),
                        owner << " measures the qubit " << qubit << " it does not own");
    // The noise of the other qubits commutes with this measurement: they get
    // it when they are next touched or read.
    ApplyMemoryNoise(qubit);
    const QuantumMeasurement result = m_backend->Measure(owner, qubit, m_random->GetValue());
    m_measureTrace(owner, qubit, result.outcome, result.distribution[result.outcome]);
    return result;
}

double
QuantumPhyEntity::PostSelect(const std::string& owner, const std::string& qubit, unsigned outcome)
{
    NS_LOG_FUNCTION(this << owner << qubit << outcome);
    NS_ABORT_MSG_UNLESS(IsOwner(owner, {qubit}),
                        owner << " post-selects the qubit " << qubit << " it does not own");
    ApplyMemoryNoise(qubit);
    return m_backend->PostSelect(owner, qubit, outcome);
}

QuantumTensorData
QuantumPhyEntity::PeekDensityMatrix(const std::string& owner,
                                    const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    NS_ABORT_MSG_UNLESS(IsOwner(owner, qubits), owner << " peeks at a qubit it does not own");
    // The state as it is now: the qubits have waited since they were last used.
    for (const auto& qubit : qubits)
    {
        ApplyMemoryNoise(qubit);
    }
    return m_backend->PeekDensityMatrix(owner, qubits);
}

void
QuantumPhyEntity::PartialTrace(const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << qubits.size());
    // Noise on a qubit that is discarded changes nothing.
    m_backend->PartialTrace(qubits);
}

void
QuantumPhyEntity::Compact()
{
    NS_LOG_FUNCTION(this);
    m_backend->Compact();
}

double
QuantumPhyEntity::CalculateFidelity(const std::pair<std::string, std::string>& epr)
{
    NS_LOG_FUNCTION(this << epr.first << epr.second);
    NS_ABORT_MSG_UNLESS(IsOwner(SIMULATOR_OWNER, {epr.first, epr.second}),
                        "A qubit of the pair " << epr.first << ", " << epr.second
                                               << " is crossing a channel");
    ApplyMemoryNoise(epr.first);
    ApplyMemoryNoise(epr.second);
    return m_backend->CalculateFidelity(epr);
}

std::string
QuantumPhyEntity::AllocAncillaQubit()
{
    return ANCILLA_PREFIX + std::to_string(m_ancillaCount++);
}

void
QuantumPhyEntity::SetErrorModel(Ptr<QuantumErrorModel> model, const std::string& qubit)
{
    NS_LOG_FUNCTION(this << model << qubit);
    NS_LOG_LOGIC("The qubit " << qubit << " gets the " << model->GetDescription());
    m_qubitModel[qubit] = model;
}

void
QuantumPhyEntity::ReleaseQubit(const std::string& owner, const std::string& qubit)
{
    NS_LOG_FUNCTION(this << owner << qubit);
    NS_ABORT_MSG_IF(owner == SIMULATOR_OWNER, "The simulator has no quantum device");
    NS_ABORT_MSG_UNLESS(IsOwner(owner, {qubit}),
                        owner << " sends the qubit " << qubit << " it does not own");
    // The qubit has waited in the memory until now.
    ApplyMemoryNoise(qubit);
    GetMemory(owner)->RemoveQubit(qubit);
    m_inFlight.insert(qubit);
}

void
QuantumPhyEntity::AcceptQubit(const std::string& owner,
                              const std::string& qubit,
                              Ptr<QuantumChannel> channel)
{
    NS_LOG_FUNCTION(this << owner << qubit << channel);
    m_inFlight.erase(qubit);
    if (!IsValid({qubit}))
    {
        // The qubit was discarded on the way.
        return;
    }
    // The channel acts for the time of flight; then the memory of the new
    // owner takes over.
    Ptr<QuantumErrorModel> model =
        channel->GetErrorModel() ? channel->GetErrorModel() : m_defaultChannelModel;
    NS_LOG_LOGIC("The qubit " << qubit << " crossed the channel to " << owner << " with the "
                              << model->GetDescription());
    ApplyOperation(model->GetOperation(channel->GetDelay()), {qubit});
    GetMemory(owner)->AddQubit(qubit);
    m_qubitModel[qubit] = GetMemoryModel(owner);
    NotifyOwned();
}

void
QuantumPhyEntity::WhenOwned(const std::string& owner,
                            const std::vector<std::string>& qubits,
                            const Ptr<EventImpl>& event)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    if (IsValid(qubits) && IsOwner(owner, qubits))
    {
        Simulator::ScheduleNow(event);
        return;
    }
    m_waiting.push_back({owner, qubits, event});
}

void
QuantumPhyEntity::NotifyOwned()
{
    for (std::size_t i = 0; i < m_waiting.size();)
    {
        if (IsValid(m_waiting[i].qubits) && IsOwner(m_waiting[i].owner, m_waiting[i].qubits))
        {
            Simulator::ScheduleNow(m_waiting[i].event);
            m_waiting.erase(m_waiting.begin() + i);
        }
        else
        {
            ++i;
        }
    }
}

void
QuantumPhyEntity::ApplyMemoryNoise(const std::string& qubit)
{
    auto timeIt = m_qubitTime.find(qubit);
    NS_ABORT_MSG_IF(timeIt == m_qubitTime.end(), "The qubit " << qubit << " does not exist");
    const Time elapsed = Simulator::Now() - timeIt->second;
    if (!elapsed.IsStrictlyPositive())
    {
        return;
    }
    Ptr<QuantumErrorModel> model = m_qubitModel.at(qubit);
    NS_LOG_LOGIC("The qubit " << qubit << " waited " << elapsed.As(Time::S) << " under the "
                              << model->GetDescription());
    ApplyOperation(model->GetOperation(elapsed), {qubit});
}

void
QuantumPhyEntity::ApplyGateNoise(const std::string& owner,
                                 const std::string& gate,
                                 const std::vector<std::string>& qubits)
{
    // A node holds the noise models of its gates; the entity has the default.
    Ptr<QuantumErrorModel> model = GetQuantumNode(owner)->GetGateErrorModel(gate);
    if (!model)
    {
        model = m_defaultGateModel;
    }
    for (const auto& qubit : qubits)
    {
        NS_LOG_LOGIC("The gate " << gate << " of " << owner << " leaves the qubit " << qubit
                                 << " with the " << model->GetDescription());
        ApplyOperation(model->GetOperation(Time(0)), {qubit});
    }
}

bool
QuantumPhyEntity::IsValid(const std::vector<std::string>& qubits) const
{
    return m_backend->IsValid(qubits);
}

bool
QuantumPhyEntity::IsOwner(const std::string& owner, const std::vector<std::string>& qubits) const
{
    if (owner == SIMULATOR_OWNER)
    {
        // The simulator reaches every qubit, except one that is crossing a channel.
        return std::none_of(qubits.begin(), qubits.end(), [this](const std::string& qubit) {
            return m_inFlight.count(qubit) > 0;
        });
    }
    Ptr<QuantumMemory> memory = GetMemory(owner);
    return std::all_of(qubits.begin(), qubits.end(), [&memory](const std::string& qubit) {
        return memory->HasQubit(qubit);
    });
}

int64_t
QuantumPhyEntity::AssignStreams(int64_t stream)
{
    NS_LOG_FUNCTION(this << stream);
    m_random->SetStream(stream);
    return 1 + m_backend->AssignStreams(stream + 1);
}

} // namespace ns3
