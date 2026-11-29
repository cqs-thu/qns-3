/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTILLATION_NESTED_DESTINATION_APPLICATION_H
#define DISTILLATION_NESTED_DESTINATION_APPLICATION_H

#include "quantum-application.h"

#include <cstdint>
#include <deque>
#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * Destination side (Bob) of nested entanglement distillation.
 *
 * See DistillationNestedSourceApplication.
 */
class DistillationNestedDestinationApplication : public QuantumApplication
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    /**
     * Get the number of rounds in which Bob has measured.
     *
     * @return The number of finished rounds.
     */
    uint32_t GetNRoundsDone() const;

    /**
     * Check whether the distillation has succeeded.
     *
     * @return True if at least one round is over and no round has failed.
     */
    bool IsSuccessful() const;

  private:
    void HandleMessage(const QuantumProtocolHeader& message, const Address& from) override;

    /// A round that Alice has announced.
    struct Round
    {
        bool outcomeAlice; //!< Alice's measurement outcome
        bool last;         //!< Whether this is the last round of the protocol
        std::string goal;  //!< Bob's qubit of the pair to keep
        std::string meas;  //!< Bob's qubit of the pair to measure
        Address from;      //!< Address to send the verdict to
    };

    /**
     * Wait until Bob holds the qubits of the oldest announced round.
     */
    void WaitForQubits();

    /**
     * Do Bob's part of the oldest announced round and tell Alice the verdict.
     */
    void MeasureAndReply();

    std::deque<Round> m_rounds; //!< Announced rounds, in the order of arrival
    uint32_t m_nRoundsDone{0};  //!< Number of finished rounds
    bool m_win{true};           //!< Whether no round has failed so far
};

} // namespace ns3

#endif /* DISTILLATION_NESTED_DESTINATION_APPLICATION_H */
