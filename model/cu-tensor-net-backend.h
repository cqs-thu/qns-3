/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef CU_TENSOR_NET_BACKEND_H
#define CU_TENSOR_NET_BACKEND_H

#include "quantum-backend.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup quantum
 * A tensor network backend that contracts on a GPU with cuTensorNet.
 *
 * Like TensorNetworkBackend, this backend stores the density matrix of the
 * qubits as a tensor network and takes any state, gate and noise. It differs
 * in the library that contracts, cuTensorNet of NVIDIA cuQuantum instead of
 * ExaTN, and in what it contracts:
 *
 * - The network is kept in blocks, one per group of qubits that may be
 *   entangled. A query contracts the block of the qubits it asks about, not
 *   the network of all qubits.
 * - After a query, a block of at most MaxDenseQubits qubits is kept as the one
 *   tensor that the contraction gave, so the operations of the past are not
 *   contracted again.
 * - The module chooses the order of a contraction itself, with a greedy
 *   search, and gives it to cuTensorNet, which then only computes.
 *
 * The backend is part of every build of the module. It works when the module
 * was configured with the location of cuTensorNet (see the README) and the
 * process sees a GPU; IsAvailable() tells. Choose it like any backend:
 *
 * @code
 *   --ns3::QuantumPhyEntity::BackendType=ns3::CuTensorNetBackend
 * @endcode
 *
 * The backend uses the first GPU that the process sees. Set the environment
 * variable CUDA_VISIBLE_DEVICES to choose one.
 */
class CuTensorNetBackend : public QuantumBackend
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    CuTensorNetBackend();
    ~CuTensorNetBackend() override;

    /**
     * Check whether the backend can be used in this process.
     *
     * @return True if the module was built with cuTensorNet and a GPU is visible.
     */
    static bool IsAvailable();

    /**
     * Get the number of tensors of the network.
     *
     * @return The number of tensors.
     */
    std::size_t GetNTensors() const;

    /**
     * Get the number of contractions that this backend has sent to the GPU.
     *
     * @return The number of contractions.
     */
    uint64_t GetNContractions() const;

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
    void DoCompact() override;

    /// The tensor network and its contraction; defined in the source file, so
    /// that no header includes cuTensorNet.
    class Impl;
    std::unique_ptr<Impl> m_impl; //!< The tensor network
    uint32_t m_maxDenseQubits{0}; //!< Largest block that is kept as one tensor
};

} // namespace ns3

#endif /* CU_TENSOR_NET_BACKEND_H */
