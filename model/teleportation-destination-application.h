/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef TELEPORTATION_DESTINATION_APPLICATION_H
#define TELEPORTATION_DESTINATION_APPLICATION_H

#include "quantum-application.h"

#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * Destination side (Bob) of quantum teleportation.
 *
 * Bob applies the Pauli corrections selected by the outcomes Alice sends.
 */
class TeleportationDestinationApplication : public QuantumApplication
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
     * Apply the corrections that Alice's outcomes ask for.
     *
     * @param zFlag Whether a Z correction is due.
     * @param xFlag Whether an X correction is due.
     */
    void Correct(bool zFlag, bool xFlag);

    std::string m_qubit; //!< Bob's half of the pair
};

} // namespace ns3

#endif /* TELEPORTATION_DESTINATION_APPLICATION_H */
