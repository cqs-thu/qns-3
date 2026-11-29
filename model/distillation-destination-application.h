/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTILLATION_DESTINATION_APPLICATION_H
#define DISTILLATION_DESTINATION_APPLICATION_H

#include "quantum-application.h"

#include <string>
#include <utility>

namespace ns3
{

/**
 * @ingroup quantum
 * Destination side (Bob) of one round of entanglement distillation.
 *
 * See DistillationSourceApplication.
 */
class DistillationDestinationApplication : public QuantumApplication
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    /**
     * Check whether Bob has measured.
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
    void HandleMessage(const QuantumProtocolHeader& message, const Address& from) override;

    /**
     * Do Bob's part of the round and tell Alice the verdict.
     *
     * @param outcomeAlice Alice's measurement outcome.
     * @param from Address to send the verdict to.
     */
    void MeasureAndReply(bool outcomeAlice, const Address& from);

    std::pair<std::string, std::string>
        m_qubits;       //!< Bob's qubits of the goal pair and of the pair to measure
    bool m_done{false}; //!< Whether Bob has measured
    bool m_win{false};  //!< The verdict
};

} // namespace ns3

#endif /* DISTILLATION_DESTINATION_APPLICATION_H */
