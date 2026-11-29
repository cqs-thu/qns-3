/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef TELEPORTATION_SOURCE_APPLICATION_H
#define TELEPORTATION_SOURCE_APPLICATION_H

#include "quantum-application.h"

#include "ns3/nstime.h"

#include <string>
#include <utility>

namespace ns3
{

class Qubit;

/**
 * @ingroup quantum
 * Source side (Alice) of quantum teleportation.
 *
 * Alice shares a Bell pair with Bob, measures her qubit together with her half
 * of the pair, and sends the two outcomes to Bob.
 */
class TeleportationSourceApplication : public QuantumApplication
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

  protected:
    void DoDispose() override;

  private:
    void DoStartApplication() override;

    /**
     * Wait until Alice's node has her two qubits and no other protocol holds
     * them.
     */
    void WaitForQubits();

    /**
     * Measure the two qubits of Alice and send the outcomes to Bob.
     */
    void MeasureAndSend();

    std::pair<std::string, std::string>
        m_qubits;        //!< Alice's qubit to teleport and her half of the pair
    std::string m_qubit; //!< Bob's half of the pair
    Ptr<Qubit> m_input;  //!< State to prepare Alice's qubit in, if any
    Time m_delay;        //!< Wait between sharing the pair and measuring
};

} // namespace ns3

#endif /* TELEPORTATION_SOURCE_APPLICATION_H */
