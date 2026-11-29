/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_BACKEND_H
#define QUANTUM_BACKEND_H

#include "quantum-basis.h"

#include "ns3/object.h"

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ns3
{

class QuantumOperation;

/**
 * @ingroup quantum
 * Result of measuring one qubit in the computational basis.
 */
struct QuantumMeasurement
{
    unsigned outcome{0};              //!< The outcome, 0 or 1
    std::vector<double> distribution; //!< Probabilities of the outcomes 0 and 1
};

/**
 * @ingroup quantum
 * The quantum state of all qubits of a network, and the operations on it.
 *
 * A backend decides how the state is stored and therefore what can be
 * simulated at what cost:
 *
 * - TensorNetworkBackend stores the density matrix as a tensor network. It
 *   takes any state, gate and noise, and its cost grows with the size of the
 *   tensors.
 * - StabilizerBackend stores stabilizer states. It takes Clifford gates and
 *   Pauli noise only, and its cost grows with the size of the groups of
 *   entangled qubits, not with the size of the network.
 *
 * QuantumPhyEntity creates the backend named by its BackendType attribute and
 * is the only user of this class; scripts and applications talk to the entity.
 *
 * Qubits are identified by name, and a name is used only once. Conventions,
 * for n qubits listed as q_0 .. q_{n-1}: the basis state with the bits
 * b_0 .. b_{n-1} has the index b_0 + 2 b_1 + ... (the first qubit is the least
 * significant bit); state vectors are indexed that way; matrices (gates,
 * density matrices) are stored row by row.
 *
 * The public methods check their arguments and log. A backend implements the
 * private Do methods, as PropagationLossModel and ErrorModel do in ns-3.
 */
class QuantumBackend : public Object
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    QuantumBackend();
    ~QuantumBackend() override;

    /**
     * Create qubits in a pure state.
     *
     * @param owner Owner that creates the qubits, for the log.
     * @param data State vector, with 2^n entries.
     * @param qubits Unique names of the n qubits.
     */
    void GenerateQubitsPure(const std::string& owner,
                            const QuantumTensorData& data,
                            const std::vector<std::string>& qubits);

    /**
     * Create qubits in a mixed state.
     *
     * @param owner Owner that creates the qubits, for the log.
     * @param data Density matrix, with 2^n * 2^n entries.
     * @param qubits Unique names of the n qubits.
     */
    void GenerateQubitsMixed(const std::string& owner,
                             const QuantumTensorData& data,
                             const std::vector<std::string>& qubits);

    /**
     * Apply a gate.
     *
     * @param owner Owner that applies the gate, for the log.
     * @param gate Name of the gate.
     * @param data Matrix of the gate, with 2^n * 2^n entries; it may be empty
     *             for a built-in gate, see FindBuiltinGate().
     * @param qubits Names of the n qubits the gate acts on.
     */
    void ApplyGate(const std::string& owner,
                   const std::string& gate,
                   const QuantumTensorData& data,
                   const std::vector<std::string>& qubits);

    /**
     * Apply a quantum operation, for example noise.
     *
     * @param operation The operation.
     * @param qubits Names of the qubits the operation acts on.
     */
    void ApplyOperation(const QuantumOperation& operation, const std::vector<std::string>& qubits);

    /**
     * Measure one qubit in the computational basis and project the state.
     *
     * @param owner Owner that measures, for the log.
     * @param qubit Name of the qubit.
     * @param sample A sample drawn uniformly from [0, 1); the outcome is 0 if
     *               the sample is below the probability of outcome 0.
     * @return The outcome and the probabilities of both outcomes.
     */
    QuantumMeasurement Measure(const std::string& owner, const std::string& qubit, double sample);

    /**
     * Project one qubit onto a chosen measurement outcome and renormalize.
     *
     * This conditions the state on the outcome without sampling, which is how
     * an exact simulation reads a flag qubit.
     *
     * @param owner Owner that post-selects, for the log.
     * @param qubit Name of the qubit.
     * @param outcome The outcome to keep, 0 or 1; it must have a positive probability.
     * @return The probability that a measurement would have given @p outcome.
     */
    double PostSelect(const std::string& owner, const std::string& qubit, unsigned outcome);

    /**
     * Compute the reduced density matrix of some qubits without disturbing them.
     *
     * @param owner Owner that asks, for the log.
     * @param qubits Names of the n qubits.
     * @return The density matrix, with 2^n * 2^n entries.
     */
    QuantumTensorData PeekDensityMatrix(const std::string& owner,
                                        const std::vector<std::string>& qubits);

    /**
     * Compute the fidelity of two qubits with respect to the Bell state #QuantumState::BELL.
     *
     * @param epr Names of the two qubits.
     * @return The fidelity.
     */
    double CalculateFidelity(const std::pair<std::string, std::string>& epr);

    /**
     * Discard qubits.
     *
     * @param qubits Names of the qubits to trace out.
     */
    void PartialTrace(const std::vector<std::string>& qubits);

    /**
     * Simplify the stored state. This changes no result; a backend uses it
     * to drop what the discarded qubits left behind.
     */
    void Compact();

    /**
     * Check whether qubits exist and have not been traced out.
     *
     * @param qubits Names of the qubits.
     * @return True if all of the qubits are valid.
     */
    bool IsValid(const std::vector<std::string>& qubits) const;

    /**
     * Get the qubits that exist and have not been traced out.
     *
     * @return The names of the valid qubits, in order of creation.
     */
    std::vector<std::string> GetValidQubits() const;

    /**
     * Get the number of qubits that exist and have not been traced out.
     *
     * @return The number of valid qubits.
     */
    std::size_t GetNQubits() const;

    /**
     * Assign fixed random variable stream numbers to the random variables
     * of the backend.
     *
     * @param stream First stream index to use.
     * @return The number of stream indices assigned.
     */
    int64_t AssignStreams(int64_t stream);

  private:
    /**
     * Create qubits in a pure state.
     *
     * @param data State vector.
     * @param qubits Names of the qubits; they are new.
     */
    virtual void DoGenerateQubitsPure(const QuantumTensorData& data,
                                      const std::vector<std::string>& qubits) = 0;

    /**
     * Create qubits in a mixed state.
     *
     * @param data Density matrix.
     * @param qubits Names of the qubits; they are new.
     */
    virtual void DoGenerateQubitsMixed(const QuantumTensorData& data,
                                       const std::vector<std::string>& qubits) = 0;

    /**
     * Apply a gate.
     *
     * @param gate Name of the gate.
     * @param data Matrix of the gate; it may be empty for a built-in gate.
     * @param qubits Names of the qubits; they are valid and distinct.
     */
    virtual void DoApplyGate(const std::string& gate,
                             const QuantumTensorData& data,
                             const std::vector<std::string>& qubits) = 0;

    /**
     * Apply a quantum operation.
     *
     * @param operation The operation.
     * @param qubits Names of the qubits; they are valid and distinct, and as
     *               many as the operation acts on.
     */
    virtual void DoApplyOperation(const QuantumOperation& operation,
                                  const std::vector<std::string>& qubits) = 0;

    /**
     * Compute the probability that measuring a qubit yields 0.
     *
     * @param qubit Name of the qubit; it is valid.
     * @return The probability, in [0, 1].
     */
    virtual double DoGetProbabilityOfZero(const std::string& qubit) = 0;

    /**
     * Project a qubit onto a measurement outcome and renormalize the state.
     *
     * @param qubit Name of the qubit; it is valid.
     * @param outcome The outcome, 0 or 1.
     * @param probability Probability of the outcome; it is positive.
     */
    virtual void DoProject(const std::string& qubit, unsigned outcome, double probability) = 0;

    /**
     * Compute the reduced density matrix of some qubits.
     *
     * @param qubits Names of the qubits; they are valid and distinct.
     * @return The density matrix.
     */
    virtual QuantumTensorData DoPeekDensityMatrix(const std::vector<std::string>& qubits) = 0;

    /**
     * Discard qubits.
     *
     * @param qubits Names of the qubits; they are valid and distinct.
     */
    virtual void DoPartialTrace(const std::vector<std::string>& qubits) = 0;

    /**
     * Simplify the stored state. The default does nothing.
     */
    virtual void DoCompact();

    /**
     * Assign stream numbers to the random variables of the backend. The
     * default is for a backend without random variables.
     *
     * @param stream First stream index to use.
     * @return The number of stream indices assigned.
     */
    virtual int64_t DoAssignStreams(int64_t stream);

    /**
     * Abort unless qubits are valid and distinct.
     *
     * @param qubits Names of the qubits.
     */
    void RequireValid(const std::vector<std::string>& qubits) const;

    /**
     * Record new qubits.
     *
     * @param qubits Names of the qubits; a name that was used before aborts.
     */
    void Register(const std::vector<std::string>& qubits);

    /// Creation index of every qubit ever created.
    std::unordered_map<std::string, uint64_t> m_index;
    /// The valid qubits, by creation index.
    std::map<uint64_t, std::string> m_valid;
};

} // namespace ns3

#endif /* QUANTUM_BACKEND_H */
