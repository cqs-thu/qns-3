/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef TELEPORTATION_ADAPTED_APPLICATION_H
#define TELEPORTATION_ADAPTED_APPLICATION_H

#include "quantum-application.h"
#include "quantum-basis.h"

#include "ns3/nstime.h"

#include <string>
#include <utility>

namespace ns3
{

class Qubit;

/**
 * @ingroup quantum
 * Quantum teleportation with adapted control flow.
 *
 * Instead of measuring Alice's qubits and correcting Bob's qubit according to
 * the outcomes, the application applies the corrections as controlled gates
 * and traces Alice's qubits out. One run then covers all four measurement
 * branches, and the state of Bob's qubit is exact rather than sampled.
 *
 * The application runs on Alice's node and needs no classical message. *
 * The application computes no result itself. When its Finished trace fires,
 * read what you need from QuantumPhyEntity, for example with
 * PeekDensityMatrix() or CalculateFidelity().
 */
class TeleportationAdaptedApplication : public QuantumApplication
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
     * Rotate Alice's two qubits into the Bell basis, then wait until Bob
     * has his half of the pair.
     */
    void Rotate();

    /**
     * Apply Bob's corrections, controlled by Alice's qubits.
     */
    void Correct();

    std::string m_lastOwner; //!< Owner at the end of the teleportation chain
    std::pair<std::string, std::string>
        m_qubits;        //!< Alice's qubit to teleport and her half of the pair
    std::string m_qubit; //!< Bob's half of the pair
    Ptr<Qubit> m_input;  //!< State to prepare Alice's qubit in, if any
    Time m_delay;        //!< Wait between sharing the pair and the local operations
};

} // namespace ns3

#endif /* TELEPORTATION_ADAPTED_APPLICATION_H */
