/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ENTANGLEMENT_SWAP_DESTINATION_APPLICATION_H
#define ENTANGLEMENT_SWAP_DESTINATION_APPLICATION_H

#include "quantum-application.h"

#include <cstdint>
#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * The last node of a chain of entanglement swappings.
 *
 * The node collects the outcomes of all repeater nodes and then applies the
 * accumulated Pauli corrections to its qubit, which leaves it entangled with
 * the qubit of the first node.
 */
class EntanglementSwapDestinationApplication : public QuantumApplication
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

  private:
    void HandleMessage(const QuantumProtocolHeader& message, const Address& from) override;

    /**
     * Apply the corrections that the outcomes of all repeaters ask for.
     */
    void Correct();

    std::string m_qubit; //!< The qubit of this node
    uint32_t m_count{0}; //!< Number of repeater nodes still to report
    bool m_flagX{false}; //!< Whether an X correction is due
    bool m_flagZ{false}; //!< Whether a Z correction is due
};

} // namespace ns3

#endif /* ENTANGLEMENT_SWAP_DESTINATION_APPLICATION_H */
