/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTILLATION_NESTED_ADAPTED_APPLICATION_H
#define DISTILLATION_NESTED_ADAPTED_APPLICATION_H

#include "quantum-application.h"
#include "quantum-basis.h"

#include "ns3/nstime.h"

#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup quantum
 * Nested entanglement distillation with adapted control flow.
 *
 * The rounds are those of DistillationNestedSourceApplication, but no round measures. Each
 * round computes the parity of its two outcomes into Bob's qubit with a
 * controlled gate and folds "the parity is even" into a flag qubit, which
 * starts as 1 and stays 1 only if every round succeeds. At the end, the
 * probability that the flag is 1 is the exact success probability of the
 * whole protocol, and the state conditioned on the flag is the exact
 * distilled pair. One run replaces the many sampled runs needed otherwise.
 *
 * The application runs on Alice's node and applies Bob's gates on his behalf,
 * with his noise. *
 * The application computes no result itself. When its Finished trace fires,
 * QuantumPhyEntity::PostSelect() of the flag qubit on outcome 1 returns the
 * success probability and conditions the state on success; after that,
 * QuantumPhyEntity::CalculateFidelity() of the first pair gives the fidelity
 * of the distilled pair.
 */
class DistillationNestedAdaptedApplication : public QuantumApplication
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

  private:
    void DoStartApplication() override;

    /// One step of the protocol.
    struct Step
    {
        bool isRound;                       //!< A round; otherwise the distribution of a pair
        std::vector<std::string> srcQubits; //!< Alice's qubits of the pairs involved
        std::vector<std::string> dstQubits; //!< Bob's qubits of the pairs involved
    };

    /**
     * Plan the distillation of some pairs into the first of them: append its
     * steps to the list, the rounds in post-order of the distillation tree.
     *
     * @param srcQubits Alice's qubits of the pairs.
     * @param dstQubits Bob's qubits of the pairs.
     */
    void Plan(const std::vector<std::string>& srcQubits, const std::vector<std::string>& dstQubits);

    /**
     * Run the next step. A pair is distributed, and the protocol goes on when
     * Bob holds its qubit: the quantum channel sets the pace.
     */
    void RunNextStep();

    /**
     * Do one round: distill the first pair of each half.
     *
     * @param srcQubits Alice's qubits of the pairs.
     * @param dstQubits Bob's qubits of the pairs.
     */
    void DistillateOnce(const std::vector<std::string>& srcQubits,
                        const std::vector<std::string>& dstQubits);

    std::vector<std::string> m_srcQubits; //!< Alice's qubits, one per pair
    std::vector<std::string> m_dstQubits; //!< Bob's qubits, one per pair
    std::string m_flagQubit;              //!< Name of the flag qubit
    std::vector<Step> m_steps;            //!< The steps of the protocol, in order
    std::size_t m_nextStep{0};            //!< Index of the step to run next
};

} // namespace ns3

#endif /* DISTILLATION_NESTED_ADAPTED_APPLICATION_H */
