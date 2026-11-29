/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef TENSOR_NETWORK_BACKEND_H
#define TENSOR_NETWORK_BACKEND_H

#include "quantum-backend.h"

#include <memory>
#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup quantum
 * The backend that stores the density matrix of all qubits as a tensor network.
 *
 * Every state preparation, gate, noise operation and partial trace appends
 * tensors to the network; a query contracts a copy of it. The backend takes
 * any state, any gate and any noise, and it is exact: noise is applied to the
 * density matrix, not sampled. Its cost is that of the contractions, which
 * grows quickly with the number of qubits that are entangled at once.
 *
 * The class hides ExaTN, the library that contracts the networks, from the
 * rest of the module.
 */
class TensorNetworkBackend : public QuantumBackend
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    TensorNetworkBackend();
    ~TensorNetworkBackend() override;

    /**
     * Contract the tensor network into a single tensor.
     *
     * Contracting discards the tensors of the traced-out qubits, which keeps
     * the cost of later queries low. Compact() calls this method with the
     * optimizer of the Optimizer attribute.
     *
     * @param optimizer Name of the contraction order optimizer. "auto" builds
     *                  a few orders and keeps the cheapest; use it unless you
     *                  have a reason not to. "ascend" contracts the tensors in
     *                  order of creation. "dummy", "heuro", "greed", "metis"
     *                  and "cutnn" are the searches of ExaTN, which take
     *                  minutes on networks of a thousand tensors.
     * @return The density matrix of all remaining qubits.
     */
    QuantumTensorData Contract(const std::string& optimizer);

    /**
     * Get the size of the tensor network.
     *
     * @return The number of tensors in the network.
     */
    std::size_t GetNTensors() const;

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

    /// Everything that uses ExaTN; defined in the source file, so that no header includes ExaTN.
    class Impl;
    std::unique_ptr<Impl> m_impl; //!< ExaTN-specific state
    std::string m_optimizer;      //!< Contraction order optimizer of Compact()
};

} // namespace ns3

#endif /* TENSOR_NETWORK_BACKEND_H */
