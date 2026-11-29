/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTILLATION_SOURCE_APPLICATION_H
#define DISTILLATION_SOURCE_APPLICATION_H

#include "quantum-application.h"

#include "ns3/nstime.h"

#include <string>
#include <utility>

namespace ns3
{

/**
 * @ingroup quantum
 * Source side (Alice) of one round of entanglement distillation.
 *
 * Alice and Bob share two Bell pairs, the goal pair and the pair to measure.
 * Each applies a CNOT from the goal qubit to the other qubit and measures the
 * latter. The round succeeds if the two outcomes agree, and then leaves the
 * goal pair with a higher fidelity.
 *
 * Alice distributes both pairs, measures first and sends her outcome to Bob,
 * who replies with the verdict.
 */
class DistillationSourceApplication : public QuantumApplication
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    /**
     * Check whether Bob has sent the verdict.
     *
     * @return True once the round is over.
     */
    bool IsDone() const;

    /**
     * Check whether the distillation has succeeded.
     *
     * @return True if the round is over and succeeded.
     */
    bool IsSuccessful() const;

  private:
    void DoStartApplication() override;
    void HandleMessage(const QuantumProtocolHeader& message, const Address& from) override;

    /**
     * Apply Alice's CNOT, measure, and send the outcome to Bob.
     */
    void MeasureAndSend();

    std::pair<std::string, std::string> m_eprGoal; //!< The pair to keep: Alice's and Bob's qubit
    std::pair<std::string, std::string> m_eprMeas; //!< The pair to measure: Alice's and Bob's qubit
    Time m_interval;                               //!< Time between the steps of the protocol
    bool m_done{false};                            //!< Whether the verdict has arrived
    bool m_win{false};                             //!< The verdict
};

} // namespace ns3

#endif /* DISTILLATION_SOURCE_APPLICATION_H */
