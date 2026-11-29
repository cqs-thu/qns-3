/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_PHY_ENTITY_H
#define QUANTUM_PHY_ENTITY_H

#include "quantum-backend.h"
#include "quantum-basis.h"

#include "ns3/event-id.h"
#include "ns3/nstime.h"
#include "ns3/object.h"
#include "ns3/ptr.h"
#include "ns3/traced-callback.h"
#include "ns3/type-id.h"

#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ns3
{

class EventImpl;
class Node;
class QuantumChannel;
class QuantumErrorModel;
class QuantumMemory;
class QuantumNode;
class QuantumOperation;
class UniformRandomVariable;

/**
 * @ingroup quantum
 * The physical layer shared by all nodes of a quantum network.
 *
 * Entangled qubits have no state of their own, so the state of all qubits of
 * the network lives in this one object rather than in the nodes. A
 * QuantumBackend stores the state; the BackendType attribute chooses which
 * one. On top of it, the entity adds what makes the state physical:
 *
 * - ownership: a node may only act on the qubits in its own memory, and a
 *   qubit that is crossing a quantum channel is in no memory;
 * - memory noise: when a qubit is used or read, it first suffers the noise
 *   of the memory for the time it has waited (the MemoryErrorModel of its
 *   QuantumNode; TimeDephasingErrorModel by default). The model must be one
 *   whose noise adds up over time, see QuantumErrorModel::IsTimeAdditive(),
 *   so that the state does not depend on how often a qubit is looked at;
 * - gate noise: a gate applied by a node is followed by noise on its qubits
 *   (the GateErrorModel of the QuantumNode; GateDephasingErrorModel by
 *   default);
 * - channel noise: a qubit that arrives over a quantum channel has suffered
 *   the noise of that channel for the time of flight (the ErrorModel of the
 *   QuantumChannel; DepolarizingErrorModel by default).
 *
 * The node and the channel hold their noise models; the entity holds the
 * defaults. The owner #SIMULATOR_OWNER is exempt from the ownership check and
 * from gate noise, but it cannot reach a qubit that is crossing a channel.
 *
 * Because the memory noise of a qubit is brought up to date when the qubit is
 * read, the results of a simulation are read while the simulation exists:
 * before Simulator::Destroy().
 */
class QuantumPhyEntity : public Object
{
  public:
    /// Owner name for an operation that the simulation itself performs: it may act on any
    /// qubit and its gates have no noise.
    static inline const std::string SIMULATOR_OWNER{"Simulator"};

    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    QuantumPhyEntity();
    ~QuantumPhyEntity() override;

    /// @name Nodes
    /// @{

    /**
     * Make a node part of the quantum network.
     *
     * @param node The node.
     * @param owner Unique owner name for the node.
     * @return The QuantumNode created and aggregated to @p node.
     */
    Ptr<QuantumNode> AddNode(Ptr<Node> node, const std::string& owner);

    /**
     * Find a node by owner name.
     *
     * @param owner Owner name of the node.
     * @return The quantum node.
     */
    Ptr<QuantumNode> GetQuantumNode(const std::string& owner) const;

    /**
     * Get the owner names of all nodes.
     *
     * @return The owner names, in the order the nodes were added.
     */
    std::vector<std::string> GetOwners() const;

    /// @}

    /// @name Backend
    /// @{

    /**
     * Get the backend that stores the quantum state. The first call creates
     * the backend that the BackendType attribute names, unless SetBackend()
     * was called before.
     *
     * @return The backend.
     */
    Ptr<QuantumBackend> GetBackend() const;

    /**
     * Use this backend instead of the one that the BackendType attribute
     * names, for example one with attributes of its own. This is possible
     * only while no qubit exists.
     *
     * @param backend The backend.
     */
    void SetBackend(Ptr<QuantumBackend> backend);

    /// @}

    /// @name Operations on qubits
    /// @{

    /**
     * Create qubits in a pure state and give them to an owner.
     *
     * @param owner Owner that creates the qubits.
     * @param data State vector with 2^n entries, for n qubits.
     * @param qubits Unique names of the n qubits. A name must not start with
     *               "ancilla#" unless it comes from AllocAncillaQubit().
     */
    void GenerateQubitsPure(const std::string& owner,
                            const QuantumTensorData& data,
                            const std::vector<std::string>& qubits);

    /**
     * Create qubits in a mixed state and give them to an owner.
     *
     * @param owner Owner that creates the qubits.
     * @param data Density matrix with 2^n * 2^n entries, for n qubits.
     * @param qubits Unique names of the n qubits; see GenerateQubitsPure().
     */
    void GenerateQubitsMixed(const std::string& owner,
                             const QuantumTensorData& data,
                             const std::vector<std::string>& qubits);

    /**
     * Apply a gate, with memory noise before it and gate noise after it.
     *
     * @param owner Owner that applies the gate; it must own the qubits.
     * @param gate Name of the gate.
     * @param data Matrix of the gate; ignored for a built-in gate.
     * @param qubits Names of the qubits the gate acts on.
     */
    void ApplyGate(const std::string& owner,
                   const std::string& gate,
                   const QuantumTensorData& data,
                   const std::vector<std::string>& qubits);

    /**
     * Apply a quantum operation as the simulator: there is no ownership check
     * and no gate noise. The qubits first get the memory noise of the time
     * they have waited, as for any use of a qubit.
     *
     * @param operation The operation.
     * @param qubits Names of the qubits the operation acts on; none of them
     *               may be crossing a channel.
     */
    void ApplyOperation(const QuantumOperation& operation, const std::vector<std::string>& qubits);

    /**
     * Apply a controlled gate that stands in for a classically controlled gate.
     *
     * Control flow adaptation replaces "measure the control qubits, send the
     * outcomes, apply the original gate to the target qubits if told so" by a
     * single controlled gate. The noise follows the original protocol: memory
     * noise before the gate, then the noise of the original gate on the
     * target qubits. Two things differ from the original protocol, and both
     * vanish with the default models:
     *
     * - A control qubit stands for a classical bit but stays in a quantum
     *   memory until this call. Its memory noise must not change the bit,
     *   which holds for dephasing (TimeDephasingErrorModel) and not for a
     *   model that flips or depolarizes.
     * - The target qubits get the noise of the original gate whatever the
     *   control qubits are. The original protocol applies the gate, and its
     *   noise, only when the message says so. The two agree when all gates of
     *   the node have the same noise.
     *
     * @param origOwner Owner that would apply the original gate.
     * @param origGate Name of the original gate.
     * @param gate Name of the controlled gate.
     * @param data Matrix of the controlled gate; ignored for a built-in gate.
     * @param controlQubits Names of the control qubits.
     * @param targetQubits Names of the target qubits.
     */
    void ApplyControlledOperation(const std::string& origOwner,
                                  const std::string& origGate,
                                  const std::string& gate,
                                  const QuantumTensorData& data,
                                  const std::vector<std::string>& controlQubits,
                                  const std::vector<std::string>& targetQubits);

    /**
     * Measure one qubit in the computational basis.
     *
     * Only the measured qubit gets its memory noise first. The noise of the
     * other qubits commutes with the measurement, so it is applied when those
     * qubits are next touched or read; a measurement therefore costs the same
     * however many qubits the network has.
     *
     * @param owner Owner that measures; it must own the qubit.
     * @param qubit Name of the qubit.
     * @return The outcome and the probabilities of both outcomes.
     */
    QuantumMeasurement Measure(const std::string& owner, const std::string& qubit);

    /**
     * Condition the state on a measurement outcome of one qubit, without sampling.
     *
     * @param owner Owner that post-selects; it must own the qubit.
     * @param qubit Name of the qubit.
     * @param outcome The outcome to keep, 0 or 1; it must have a positive probability.
     * @return The probability that a measurement would have given @p outcome.
     */
    double PostSelect(const std::string& owner, const std::string& qubit, unsigned outcome);

    /**
     * Compute the reduced density matrix of some qubits, as it is now: the
     * qubits first get the memory noise of the time they have waited.
     *
     * @param owner Owner that asks; unless it is #SIMULATOR_OWNER, it must own the qubits.
     * @param qubits Names of the n qubits.
     * @return The density matrix, with 2^n * 2^n entries.
     */
    QuantumTensorData PeekDensityMatrix(const std::string& owner,
                                        const std::vector<std::string>& qubits);

    /**
     * Discard qubits. They leave the memory of their owner, and their names
     * cannot be used again.
     *
     * @param qubits Names of the qubits to trace out.
     */
    void PartialTrace(const std::vector<std::string>& qubits);

    /**
     * Simplify the stored state; see QuantumBackend::Compact(). This changes
     * no result. A protocol calls it after it has discarded many qubits.
     */
    void Compact();

    /**
     * Compute the fidelity of two qubits with respect to the Bell state
     * #QuantumState::BELL, as it is now; see PeekDensityMatrix().
     *
     * @param epr Names of the two qubits.
     * @return The fidelity.
     */
    double CalculateFidelity(const std::pair<std::string, std::string>& epr);

    /**
     * Allocate a name for an ancilla qubit. The names start with "ancilla#",
     * a prefix that is reserved for them.
     *
     * @return A name that no other qubit of this entity uses.
     */
    std::string AllocAncillaQubit();

    /// @}

    /// @name Noise
    /// @{

    /**
     * Set the memory noise of one qubit, for a memory whose qubits differ.
     *
     * The model that the qubit had accounts for the time until now, and the
     * new one for the time from now on. It holds until the qubit crosses a
     * quantum channel: a qubit that arrives gets the memory noise of its new
     * owner.
     *
     * @param model The noise model; its noise must add up over time, see
     *              QuantumErrorModel::IsTimeAdditive().
     * @param qubit Name of the qubit; it must be in a memory.
     */
    void SetErrorModel(Ptr<QuantumErrorModel> model, const std::string& qubit);

    /// @}

    /// @name Qubits on a quantum channel
    /// @{

    /**
     * Take a qubit out of the memory of its owner, to send it over a quantum
     * channel. Until AcceptQubit() the qubit is in no memory, and nobody can
     * act on it or read it, not even #SIMULATOR_OWNER.
     *
     * @param owner Owner that sends the qubit; it must own it.
     * @param qubit Name of the qubit.
     */
    void ReleaseQubit(const std::string& owner, const std::string& qubit);

    /**
     * Put a qubit that has crossed a quantum channel into the memory of its
     * new owner, after the channel has acted on it for the time of flight.
     *
     * @param owner Owner that receives the qubit.
     * @param qubit Name of the qubit.
     * @param channel The channel that the qubit crossed.
     * @return False if the qubit was discarded on the way, so that nothing
     *         arrives.
     */
    bool AcceptQubit(const std::string& owner,
                     const std::string& qubit,
                     Ptr<QuantumChannel> channel);

    /**
     * Run an event as soon as an owner holds certain qubits: at the current
     * time if it holds them already, else when the last of them arrives.
     *
     * The condition is tested after the event that is running now has
     * finished, and again right before the event runs. A qubit that its owner
     * creates and sends away in one event is therefore never counted as held.
     *
     * @param owner Owner name. With #SIMULATOR_OWNER the event runs as soon as
     *              the qubits exist and none of them is crossing a channel.
     * @param qubits Names of the qubits.
     * @param event The event.
     */
    void WhenOwned(const std::string& owner,
                   const std::vector<std::string>& qubits,
                   const Ptr<EventImpl>& event);

    /// @}

    /// @name Checks
    /// @{

    /**
     * Check whether qubits exist and have not been traced out.
     *
     * @param qubits Names of the qubits.
     * @return True if all of the qubits are valid.
     */
    bool IsValid(const std::vector<std::string>& qubits) const;

    /**
     * Check whether an owner owns qubits.
     *
     * @param owner Owner name.
     * @param qubits Names of the qubits.
     * @return True if @p owner owns all of the qubits. #SIMULATOR_OWNER owns
     *         every qubit that exists and is not crossing a channel.
     */
    bool IsOwner(const std::string& owner, const std::vector<std::string>& qubits) const;

    /// @}

    /**
     * Assign a fixed random variable stream number to the random variable
     * that picks measurement outcomes.
     *
     * @param stream First stream index to use.
     * @return The number of stream indices assigned.
     */
    int64_t AssignStreams(int64_t stream);

    /**
     * TracedCallback signature for a measurement.
     *
     * @param owner Owner that measured.
     * @param qubit Name of the measured qubit.
     * @param outcome The outcome, 0 or 1.
     * @param probability Probability that the outcome had.
     */
    typedef void (*MeasureTracedCallback)(const std::string& owner,
                                          const std::string& qubit,
                                          unsigned outcome,
                                          double probability);

  protected:
    void DoDispose() override;
    void NotifyConstructionCompleted() override;

  private:
    /// Prefix of the names of the ancilla qubits that the entity allocates.
    static inline const std::string ANCILLA_PREFIX{"ancilla#"};

    /**
     * Get the memory of an owner.
     *
     * @param owner Owner name, possibly #SIMULATOR_OWNER.
     * @return The memory holding the qubits of the owner.
     */
    Ptr<QuantumMemory> GetMemory(const std::string& owner) const;

    /**
     * Set the type of the backend; the setter of the BackendType attribute.
     *
     * @param type TypeId of the backend.
     */
    void SetBackendType(TypeId type);

    /**
     * Get the type of the backend; the getter of the BackendType attribute.
     *
     * @return TypeId of the backend that is created at first use.
     */
    TypeId GetBackendType() const;

    /**
     * Check the names of qubits that are about to be created.
     *
     * @param qubits Names of the qubits.
     */
    void ReserveNames(const std::vector<std::string>& qubits);

    /**
     * Abort unless a model can be the noise of a memory.
     *
     * @param model The noise model.
     * @param where What the model is meant for, for the message.
     */
    static void RequireTimeAdditive(Ptr<QuantumErrorModel> model, const std::string& where);

    /**
     * Do the bookkeeping for newly created qubits.
     *
     * @param owner Owner that created the qubits.
     * @param qubits Names of the qubits.
     */
    void RegisterQubits(const std::string& owner, const std::vector<std::string>& qubits);

    /**
     * Get the memory noise model of an owner.
     *
     * @param owner Owner name, possibly #SIMULATOR_OWNER.
     * @return The model of the node of the owner, else the default.
     */
    Ptr<QuantumErrorModel> GetMemoryModel(const std::string& owner) const;

    /**
     * Bring the memory noise of a qubit up to date: apply the noise of the
     * time since this was last done. Memory noise is applied lazily, when a
     * qubit is used or read.
     *
     * @param qubit Name of the qubit.
     */
    void ApplyMemoryNoise(const std::string& qubit);

    /**
     * Apply to qubits the noise of a gate.
     *
     * @param owner Owner that applied the gate.
     * @param gate Name of the gate.
     * @param qubits Names of the qubits the gate acted on.
     */
    void ApplyGateNoise(const std::string& owner,
                        const std::string& gate,
                        const std::vector<std::string>& qubits);

    TypeId m_backendType;                  //!< Type of the backend to create
    mutable Ptr<QuantumBackend> m_backend; //!< Joint state of all qubits; created at first use

    std::vector<std::string> m_owners;               //!< Owner names, in order of addition
    std::map<std::string, Ptr<QuantumNode>> m_nodes; //!< Node of each owner
    Ptr<QuantumMemory> m_simulatorMemory;            //!< Qubits created by the simulator
    uint32_t m_ancillaCount{0};                      //!< Number of ancilla names allocated
    std::unordered_set<std::string> m_ancillaNames;  //!< Ancilla names not yet used for a qubit

    Ptr<QuantumErrorModel> m_defaultMemoryModel;  //!< Memory noise unless set otherwise
    Ptr<QuantumErrorModel> m_defaultGateModel;    //!< Gate noise unless set otherwise
    Ptr<QuantumErrorModel> m_defaultChannelModel; //!< Channel noise unless set otherwise

    /// What the entity records about a qubit.
    struct QubitRecord
    {
        std::string owner;            //!< Owner; empty while the qubit crosses a channel
        Time upToDate;                //!< Time up to which the qubit has its memory noise
        Ptr<QuantumErrorModel> model; //!< Memory noise of the qubit
    };

    /// The record of each qubit that exists; a qubit that is traced out leaves it.
    std::unordered_map<std::string, QubitRecord> m_qubits;

    /// An event that waits for an owner to hold qubits.
    struct Waiting
    {
        std::string owner;               //!< The owner
        std::vector<std::string> qubits; //!< The qubits it must hold
        Ptr<EventImpl> event;            //!< The event to run then
    };

    std::vector<Waiting> m_waiting; //!< Events registered with WhenOwned(), in order
    EventId m_notifyEvent;          //!< The pending call of RunOwned(), if any

    /**
     * Note that the ownership of a qubit changed or that an event started to
     * wait: schedule RunOwned(), unless it is scheduled already.
     */
    void NotifyOwned();

    /**
     * Run the waiting events whose owner holds its qubits.
     */
    void RunOwned();

    Ptr<UniformRandomVariable> m_random; //!< Picks measurement outcomes

    /// Trace fired at each measurement.
    TracedCallback<const std::string&, const std::string&, unsigned, double> m_measureTrace;
};

} // namespace ns3

#endif /* QUANTUM_PHY_ENTITY_H */
