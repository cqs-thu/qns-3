/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ENTANGLEMENT_SWAP_SOURCE_APPLICATION_H
#define ENTANGLEMENT_SWAP_SOURCE_APPLICATION_H

#include "quantum-application.h"

#include <string>
#include <utility>

namespace ns3
{

/**
 * @ingroup quantum
 * A repeater node of a chain of entanglement swappings.
 *
 * The node holds one qubit entangled with the previous node and one entangled
 * with the next node. It measures both in the Bell basis and sends the two
 * outcomes to the last node of the chain.
 */
class EntanglementSwapSourceApplication : public QuantumApplication
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

  private:
    void DoStartApplication() override;

    /**
     * Measure the two qubits in the Bell basis and send the outcomes.
     */
    void MeasureAndSend();

    std::pair<std::string, std::string>
        m_qubits; //!< Qubits entangled with the previous and next node
};

} // namespace ns3

#endif /* ENTANGLEMENT_SWAP_SOURCE_APPLICATION_H */
