/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef STABILIZER_BACKEND_H
#define STABILIZER_BACKEND_H

#include "quantum-backend.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup quantum
 * The backend that stores stabilizer states.
 *
 * A stabilizer state is described by the Pauli operators that leave it
 * unchanged, n of them for n qubits, instead of by 2^n amplitudes. Clifford
 * gates (H, S, CNOT, CZ, SWAP, the Pauli gates and their products) and
 * measurements keep a state in this family, so they cost little however many
 * qubits there are. This covers the protocols that distribute, swap, purify
 * and teleport Bell pairs. A gate outside the family, such as the Toffoli
 * gate, or a state outside it aborts the simulation with a message that
 * names TensorNetworkBackend, which takes anything.
 *
 * The backend is built for networks in three ways:
 *
 * - The state is kept as independent blocks, one per group of entangled
 *   qubits. An operation costs what its block costs, whatever the size of the
 *   network. A measured qubit leaves its block.
 * - A block may be mixed: it has at most as many stabilizer generators as
 *   qubits, not exactly as many. Discarding a qubit therefore is exact and
 *   needs no random number.
 * - Pauli noise is exact while a block is small. Pauli errors only flip the
 *   signs of the generators, so a block keeps the probability of each of its
 *   2^r sign patterns, r being its number of generators. Up to the attribute
 *   MaxExactGenerators the block holds these probabilities, and a run then
 *   gives the same density matrices as TensorNetworkBackend. Beyond it, the
 *   block draws one pattern and continues as a single sample, which is what
 *   stabilizer simulators usually do. With MaxExactGenerators set to 0 all
 *   noise is sampled.
 */
class StabilizerBackend : public QuantumBackend
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    StabilizerBackend();
    ~StabilizerBackend() override;

    /**
     * Get the number of independent blocks of the state.
     *
     * @return The number of blocks.
     */
    std::size_t GetNBlocks() const;

    /**
     * Get the size of the largest block of the state.
     *
     * @return Its number of qubits.
     */
    std::size_t GetLargestBlockSize() const;

  private:
    void DoGenerateQubitsPure(const QuantumTensorData& data,
                              const std::vector<std::string>& qubits) override;
    void DoGenerateQubitsMixed(const QuantumTensorData& data,
                               const std::vector<std::string>& qubits) override;
    void DoApplyGate(const std::string& gate,
                     const QuantumTensorData& data,
                     const std::vector<std::string>& qubits) override;
    void DoApplyOperation(const QuantumOperation& operation,
                          const std::vector<std::string>& qubits) override;
    double DoGetProbabilityOfZero(const std::string& qubit) override;
    void DoProject(const std::string& qubit, unsigned outcome, double probability) override;
    QuantumTensorData DoPeekDensityMatrix(const std::vector<std::string>& qubits) override;
    void DoPartialTrace(const std::vector<std::string>& qubits) override;
    int64_t DoAssignStreams(int64_t stream) override;

    /// The blocks of qubits and the operations on them; defined in the source file.
    class Impl;
    std::unique_ptr<Impl> m_impl; //!< The blocks and the operations on them
    uint32_t m_maxExact{0};       //!< Largest number of generators of an exact block
};

} // namespace ns3

#endif /* STABILIZER_BACKEND_H */
