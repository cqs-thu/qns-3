/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_BASIS_H
#define QUANTUM_BASIS_H

#include <cmath>
#include <complex>
#include <string>
#include <vector>

/**
 * @file
 * @ingroup quantum
 * Vocabulary shared by the whole quantum module: tensor data, the built-in
 * gates, the standard states, and the service names.
 */

namespace ns3
{

/**
 * @defgroup quantum Quantum Network Simulation
 * Exact, noise-aware simulation of quantum network protocols.
 */

/**
 * @ingroup quantum
 * Flat storage of the complex entries of a state vector, a density matrix, or a
 * gate matrix.
 *
 * Basis states are numbered with the first qubit as the least significant bit.
 * Matrices are stored row by row: entry (row, column) of a matrix on n qubits
 * is at position row * 2^n + column.
 */
using QuantumTensorData = std::vector<std::complex<double>>;

/**
 * @ingroup quantum
 * Tolerance below which a real number is treated as zero.
 */
constexpr double QUANTUM_EPSILON = 1e-6;

/**
 * @ingroup quantum
 * Names of the built-in gates, for QuantumPhyEntity::ApplyGate().
 *
 * A two-qubit gate that distinguishes its qubits (CNOT) takes them in the order
 * {target, control}. The Toffoli and OR gates take {target, control, control}.
 */
struct QuantumGate
{
    static inline const std::string IDENTITY{"IDENTITY"}; //!< Identity
    static inline const std::string PAULI_X{"PAULI_X"};   //!< Pauli X
    static inline const std::string PAULI_Y{"PAULI_Y"};   //!< Pauli Y
    static inline const std::string PAULI_Z{"PAULI_Z"};   //!< Pauli Z
    static inline const std::string HADAMARD{"HADAMARD"}; //!< Hadamard
    static inline const std::string CNOT{"CNOT"};         //!< Controlled NOT
    static inline const std::string CZ{"CZ"};             //!< Controlled Z
    static inline const std::string SWAP{"SWAP"};         //!< Swap
    static inline const std::string TOFFOLI{"TOFFOLI"};   //!< Toffoli
    static inline const std::string OR{"OR"};             //!< Quantum OR
};

/**
 * @ingroup quantum
 * Matrices of the built-in gates and of the projectors, row by row.
 * QuantumMatrix::N is the matrix of the gate QuantumGate::N.
 */
struct QuantumMatrix
{
    /// Identity.
    static inline const QuantumTensorData IDENTITY{{1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}};
    /// Pauli X.
    static inline const QuantumTensorData PAULI_X{{0.0, 0.0}, {1.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}};
    /// Pauli Y.
    static inline const QuantumTensorData PAULI_Y{{0.0, 0.0}, {0.0, -1.0}, {0.0, 1.0}, {0.0, 0.0}};
    /// Pauli Z.
    static inline const QuantumTensorData PAULI_Z{{1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {-1.0, 0.0}};
    /// Projector |0><0|.
    static inline const QuantumTensorData PROJECTOR_0{{1.0, 0.0},
                                                      {0.0, 0.0},
                                                      {0.0, 0.0},
                                                      {0.0, 0.0}};
    /// Projector |1><1|.
    static inline const QuantumTensorData PROJECTOR_1{{0.0, 0.0},
                                                      {0.0, 0.0},
                                                      {0.0, 0.0},
                                                      {1.0, 0.0}};
    /// Hadamard.
    static inline const QuantumTensorData HADAMARD{
        {M_SQRT1_2, 0.0},
        {M_SQRT1_2, 0.0},
        {M_SQRT1_2, 0.0},
        {-M_SQRT1_2, 0.0},
    };

    // clang-format off

    /// Controlled NOT.
    static inline const QuantumTensorData CNOT{
        {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0},
    };

    /// Controlled Z.
    static inline const QuantumTensorData CZ{
        {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {-1.0, 0.0},
    };

    /// Swap.
    static inline const QuantumTensorData SWAP{
        {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0},
    };

    /// Toffoli: flips the target when both controls are 1.
    static inline const QuantumTensorData TOFFOLI{
        {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0},
    };

    /// Quantum OR: flips the target when at least one control is 1.
    static inline const QuantumTensorData OR{
        {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0},
        {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0},
    };

    // clang-format on
};

/**
 * @ingroup quantum
 * State vectors of standard states.
 */
struct QuantumState
{
    /// State vector of |0>.
    static inline const QuantumTensorData KET_0{{1.0, 0.0}, {0.0, 0.0}};
    /// State vector of |1>.
    static inline const QuantumTensorData KET_1{{0.0, 0.0}, {1.0, 0.0}};
    /// State vector of the Bell state (|00> + |11>) / sqrt(2).
    static inline const QuantumTensorData BELL{
        {M_SQRT1_2, 0.0},
        {0.0, 0.0},
        {0.0, 0.0},
        {M_SQRT1_2, 0.0},
    };
};

/**
 * @ingroup quantum
 * Names of the services on which the applications of a protocol exchange messages.
 */
struct QuantumService
{
    static inline const std::string TELEPORTATION{"teleportation"}; //!< Teleportation
    static inline const std::string ENTANGLEMENT_SWAP{
        "entanglement-swap"};                                     //!< Entanglement swapping
    static inline const std::string DISTILLATION{"distillation"}; //!< Distillation
    static inline const std::string DISTILLATION_NESTED{
        "distillation-nested"}; //!< Nested distillation
};

/**
 * @ingroup quantum
 * Look up the matrix of a built-in gate.
 *
 * @param name Name of the gate.
 * @return The matrix of the gate, or nullptr if @p name is not a built-in gate.
 */
const QuantumTensorData* FindBuiltinGate(const std::string& name);

/**
 * @ingroup quantum
 * Build the density matrix of a Werner state.
 *
 * @param fidelity Fidelity of the state with respect to the Bell state QuantumState::BELL.
 * @return The 4 x 4 density matrix
 *         fidelity |Bell><Bell| + (1 - fidelity) / 3 (I - |Bell><Bell|).
 */
QuantumTensorData MakeWernerState(double fidelity);

/**
 * @ingroup quantum
 * Count the qubits that a state vector or a square matrix acts on.
 *
 * @param size Number of entries, which must be a power of two.
 * @return The base-2 logarithm of @p size.
 */
unsigned CountQubits(std::size_t size);

/**
 * @ingroup quantum
 * Split a list of qubits into halves.
 *
 * @param qubits Names of the qubits.
 * @return The first half of @p qubits; the shorter half if the size is odd.
 */
std::vector<std::string> GetFirstHalf(const std::vector<std::string>& qubits);

/**
 * @ingroup quantum
 * Split a list of qubits into halves.
 *
 * @param qubits Names of the qubits.
 * @return The second half of @p qubits; the longer half if the size is odd.
 */
std::vector<std::string> GetSecondHalf(const std::vector<std::string>& qubits);

} // namespace ns3

#endif /* QUANTUM_BASIS_H */
