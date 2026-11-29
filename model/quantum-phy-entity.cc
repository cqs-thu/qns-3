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
#include <iterator>
#include <utility>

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
                          "TypeId of the QuantumBackend that stores the quantum state. The "
                          "backend is created when it is first needed, and the attribute "
                          "cannot change after that.",
                          TypeIdValue(TensorNetworkBackend::GetTypeId()),
                          MakeTypeIdAccessor(&QuantumPhyEntity::SetBackendType,
                                             &QuantumPhyEntity::GetBackendType),
                          MakeTypeIdChecker())
            .AddAttribute("DefaultMemoryErrorModel",
                          "Memory noise of the qubits of an owner without a model of its own. "
                          "The noise of the model must add up over time; see "
                          "QuantumErrorModel::IsTimeAdditive(). "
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
    // The event holds a plain pointer to this entity.
    m_notifyEvent.Cancel();
}

void
QuantumPhyEntity::NotifyConstructionCompleted()
{
    NS_LOG_FUNCTION(this);
    Object::NotifyConstructionCompleted();
    // Attribute construction has run: fill in the models the user did not set.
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
    // Release the objects that point back to this entity.
    m_nodes.clear();
    m_waiting.clear();
    m_notifyEvent.Cancel();
    Object::DoDispose();
}

void
QuantumPhyEntity::SetBackendType(TypeId type)
{
    NS_ABORT_MSG_IF(m_backend && type != m_backendType,
                    "BackendType is set to " << type.GetName() << " after the backend "
                                             << m_backend->GetInstanceTypeId().GetName()
                                             << " was created; set it before the first qubit "
                                                "is created");
    m_backendType = type;
}

TypeId
QuantumPhyEntity::GetBackendType() const
{
    return m_backendType;
}

Ptr<QuantumBackend>
QuantumPhyEntity::GetBackend() const
{
    if (!m_backend)
    {
        // The backend is created at first use, so that a simulation that
        // replaces it with SetBackend() never starts the engine of the default.
        ObjectFactory factory;
        factory.SetTypeId(m_backendType);
        m_backend = factory.Create<QuantumBackend>();
    }
    return m_backend;
}

void
QuantumPhyEntity::SetBackend(Ptr<QuantumBackend> backend)
{
    NS_LOG_FUNCTION(this << backend);
    NS_ABORT_MSG_UNLESS(backend, "A quantum physical entity needs a backend");
    NS_ABORT_MSG_UNLESS(m_qubits.empty(), "The backend cannot be replaced once qubits exist");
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
    if (owner == SIMULATOR_OWNER)
    {
        return m_simulatorMemory;
    }
    Ptr<QuantumMemory> memory = GetQuantumNode(owner)->m_memory;
    NS_ABORT_MSG_UNLESS(memory,
                        "The node of " << owner
                                       << " is disposed; use the quantum network before "
                                          "Simulator::Destroy()");
    return memory;
}

void
QuantumPhyEntity::ReserveNames(const std::vector<std::string>& qubits)
{
    for (const auto& qubit : qubits)
    {
        // An ancilla name is valid once: when the qubit it was allocated for is created.
        NS_ABORT_MSG_IF(qubit.starts_with(ANCILLA_PREFIX) && !m_ancillaNames.erase(qubit),
                        "The qubit name " << qubit << " is reserved: the names that start with "
                                          << ANCILLA_PREFIX << " come from AllocAncillaQubit()");
    }
}

void
QuantumPhyEntity::RegisterQubits(const std::string& owner, const std::vector<std::string>& qubits)
{
    Ptr<QuantumMemory> memory = GetMemory(owner);
    Ptr<QuantumErrorModel> model = GetMemoryModel(owner);
    for (const auto& qubit : qubits)
    {
        memory->AddQubit(qubit);
        m_qubits[qubit] = {owner, Simulator::Now(), model};
    }
    NotifyOwned();
}

void
QuantumPhyEntity::RequireTimeAdditive(Ptr<QuantumErrorModel> model, const std::string& where)
{
    NS_ABORT_MSG_UNLESS(model->IsTimeAdditive(),
                        "The " << model->GetDescription() << " cannot be the memory noise of "
                               << where
                               << ": its noise does not add up over the waiting time. A memory "
                                  "needs a model such as TimeDephasingErrorModel; this one "
                                  "fits a quantum channel or a gate");
}

Ptr<QuantumErrorModel>
QuantumPhyEntity::GetMemoryModel(const std::string& owner) const
{
    // A node holds its own memory noise model; the entity has the default.
    Ptr<QuantumErrorModel> model =
        owner == SIMULATOR_OWNER ? nullptr : GetQuantumNode(owner)->GetMemoryErrorModel();
    if (!model)
    {
        model = m_defaultMemoryModel;
    }
    RequireTimeAdditive(model, "the qubits of " + owner);
    return model;
}

void
QuantumPhyEntity::GenerateQubitsPure(const std::string& owner,
                                     const QuantumTensorData& data,
                                     const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    ReserveNames(qubits);
    GetBackend()->GenerateQubitsPure(owner, data, qubits);
    RegisterQubits(owner, qubits);
}

void
QuantumPhyEntity::GenerateQubitsMixed(const std::string& owner,
                                      const QuantumTensorData& data,
                                      const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    ReserveNames(qubits);
    GetBackend()->GenerateQubitsMixed(owner, data, qubits);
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
    GetBackend()->ApplyGate(owner, gate, data, qubits);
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
    NS_ABORT_MSG_UNLESS(IsOwner(SIMULATOR_OWNER, qubits),
                        "An operation is applied to a qubit that does not exist or is crossing "
                        "a channel");
    // The qubits have waited until now.
    for (const auto& qubit : qubits)
    {
        ApplyMemoryNoise(qubit);
    }
    GetBackend()->ApplyOperation(operation, qubits);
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
                                  << " to a qubit that does not exist or is crossing a channel");
    for (const auto& qubit : qubits)
    {
        ApplyMemoryNoise(qubit);
    }
    GetBackend()->ApplyGate(SIMULATOR_OWNER, gate, data, qubits);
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
    const QuantumMeasurement result = GetBackend()->Measure(owner, qubit, m_random->GetValue());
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
    return GetBackend()->PostSelect(owner, qubit, outcome);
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
    return GetBackend()->PeekDensityMatrix(owner, qubits);
}

void
QuantumPhyEntity::PartialTrace(const std::vector<std::string>& qubits)
{
    NS_LOG_FUNCTION(this << qubits.size());
    // Noise on a qubit that is discarded changes nothing.
    GetBackend()->PartialTrace(qubits);
    for (const auto& qubit : qubits)
    {
        auto it = m_qubits.find(qubit);
        if (it == m_qubits.end())
        {
            continue;
        }
        // A qubit that is crossing a channel is in no memory.
        if (!it->second.owner.empty())
        {
            GetMemory(it->second.owner)->RemoveQubit(qubit);
        }
        m_qubits.erase(it);
    }
}

void
QuantumPhyEntity::Compact()
{
    NS_LOG_FUNCTION(this);
    GetBackend()->Compact();
}

double
QuantumPhyEntity::CalculateFidelity(const std::pair<std::string, std::string>& epr)
{
    NS_LOG_FUNCTION(this << epr.first << epr.second);
    NS_ABORT_MSG_UNLESS(IsOwner(SIMULATOR_OWNER, {epr.first, epr.second}),
                        "A qubit of the pair " << epr.first << ", " << epr.second
                                               << " does not exist or is crossing a channel");
    ApplyMemoryNoise(epr.first);
    ApplyMemoryNoise(epr.second);
    return GetBackend()->CalculateFidelity(epr);
}

std::string
QuantumPhyEntity::AllocAncillaQubit()
{
    std::string name = ANCILLA_PREFIX + std::to_string(m_ancillaCount++);
    m_ancillaNames.insert(name);
    return name;
}

void
QuantumPhyEntity::SetErrorModel(Ptr<QuantumErrorModel> model, const std::string& qubit)
{
    NS_LOG_FUNCTION(this << model << qubit);
    NS_ABORT_MSG_UNLESS(model, "The memory noise of the qubit " << qubit << " needs a model");
    RequireTimeAdditive(model, "the qubit " + qubit);
    auto it = m_qubits.find(qubit);
    NS_ABORT_MSG_IF(it == m_qubits.end() || it->second.owner.empty(),
                    "The memory noise of the qubit "
                        << qubit
                        << " cannot be set: the qubit does not exist or is crossing a "
                           "channel");
    NS_LOG_LOGIC("The qubit " << qubit << " gets the " << model->GetDescription());
    // The model that the qubit had until now accounts for the time until now.
    ApplyMemoryNoise(qubit);
    it->second.model = model;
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
    m_qubits.at(qubit).owner.clear();
}

bool
QuantumPhyEntity::AcceptQubit(const std::string& owner,
                              const std::string& qubit,
                              Ptr<QuantumChannel> channel)
{
    NS_LOG_FUNCTION(this << owner << qubit << channel);
    auto it = m_qubits.find(qubit);
    if (it == m_qubits.end())
    {
        // The qubit was discarded on the way.
        return false;
    }
    QubitRecord& record = it->second;
    NS_ABORT_MSG_UNLESS(record.owner.empty(),
                        "The qubit " << qubit << " arrives at " << owner
                                     << " without having been sent; see ReleaseQubit()");
    // The channel acts for the time of flight, which began when the memory
    // noise of the sender ended; then the memory of the new owner takes over.
    Ptr<QuantumErrorModel> model =
        channel->GetErrorModel() ? channel->GetErrorModel() : m_defaultChannelModel;
    const Time flight = Simulator::Now() - record.upToDate;
    NS_LOG_LOGIC("The qubit " << qubit << " crossed the channel to " << owner << " in "
                              << flight.As(Time::S) << " with the " << model->GetDescription());
    GetBackend()->ApplyOperation(model->GetOperation(flight), {qubit});
    record = {owner, Simulator::Now(), GetMemoryModel(owner)};
    GetMemory(owner)->AddQubit(qubit);
    NotifyOwned();
    return true;
}

void
QuantumPhyEntity::WhenOwned(const std::string& owner,
                            const std::vector<std::string>& qubits,
                            const Ptr<EventImpl>& event)
{
    NS_LOG_FUNCTION(this << owner << qubits.size());
    m_waiting.push_back({owner, qubits, event});
    NotifyOwned();
}

void
QuantumPhyEntity::NotifyOwned()
{
    // The waiting events are looked at in an event of their own, after the
    // event that changed the ownership has finished. A node that creates a
    // pair and sends one half in the same event holds both qubits only in
    // between, and that must not start a protocol step.
    if (!m_waiting.empty() && !m_notifyEvent.IsPending())
    {
        m_notifyEvent = Simulator::ScheduleNow(&QuantumPhyEntity::RunOwned, this);
    }
}

void
QuantumPhyEntity::RunOwned()
{
    NS_LOG_FUNCTION(this);
    // An event that runs here can change who owns what and can register new
    // events, so each condition is tested right before its event runs, and
    // the new events are appended to m_waiting in the meantime.
    std::vector<Waiting> waiting;
    waiting.swap(m_waiting);
    std::vector<Waiting> notYet;
    for (auto& entry : waiting)
    {
        if (entry.event->IsCancelled())
        {
            // The application that waited has stopped.
            continue;
        }
        if (IsOwner(entry.owner, entry.qubits))
        {
            entry.event->Invoke();
        }
        else
        {
            notYet.push_back(std::move(entry));
        }
    }
    // Keep the order of registration.
    const bool ran = notYet.size() < waiting.size();
    notYet.insert(notYet.end(),
                  std::make_move_iterator(m_waiting.begin()),
                  std::make_move_iterator(m_waiting.end()));
    m_waiting = std::move(notYet);
    if (ran)
    {
        // An event that ran may have given another one what it waits for.
        NotifyOwned();
    }
}

void
QuantumPhyEntity::ApplyMemoryNoise(const std::string& qubit)
{
    auto it = m_qubits.find(qubit);
    NS_ABORT_MSG_IF(it == m_qubits.end(),
                    "The qubit " << qubit << " does not exist or was traced out");
    QubitRecord& record = it->second;
    const Time elapsed = Simulator::Now() - record.upToDate;
    NS_ABORT_MSG_IF(elapsed.IsStrictlyNegative(),
                    "The qubit " << qubit << " was last used at " << record.upToDate.As(Time::S)
                                 << ", which is after the current time "
                                 << Simulator::Now().As(Time::S)
                                 << ". Read the results of a simulation before "
                                    "Simulator::Destroy()");
    if (elapsed.IsZero())
    {
        return;
    }
    NS_LOG_LOGIC("The qubit " << qubit << " waited " << elapsed.As(Time::S) << " under the "
                              << record.model->GetDescription());
    GetBackend()->ApplyOperation(record.model->GetOperation(elapsed), {qubit});
    record.upToDate = Simulator::Now();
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
        GetBackend()->ApplyOperation(model->GetOperation(Time(0)), {qubit});
    }
}

bool
QuantumPhyEntity::IsValid(const std::vector<std::string>& qubits) const
{
    return GetBackend()->IsValid(qubits);
}

bool
QuantumPhyEntity::IsOwner(const std::string& owner, const std::vector<std::string>& qubits) const
{
    if (owner != SIMULATOR_OWNER)
    {
        // An unknown owner name is a mistake of the caller, not a "no".
        GetQuantumNode(owner);
    }
    return std::all_of(qubits.begin(), qubits.end(), [this, &owner](const std::string& qubit) {
        auto it = m_qubits.find(qubit);
        // A qubit that is crossing a channel has no owner, not even the simulator.
        return it != m_qubits.end() && !it->second.owner.empty() &&
               (owner == SIMULATOR_OWNER || it->second.owner == owner);
    });
}

int64_t
QuantumPhyEntity::AssignStreams(int64_t stream)
{
    NS_LOG_FUNCTION(this << stream);
    m_random->SetStream(stream);
    return 1 + GetBackend()->AssignStreams(stream + 1);
}

} // namespace ns3
