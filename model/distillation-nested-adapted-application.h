/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTILLATION_NESTED_ADAPTED_APPLICATION_H
#define DISTILLATION_NESTED_ADAPTED_APPLICATION_H

#include "quantum-application.h"
#include "quantum-basis.h"

#include "ns3/address.h"
#include "ns3/nstime.h"

#include <deque>
#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup quantum
 * Nested entanglement distillation with adapted control flow.
 *
 * The rounds, and the times at which they happen, are those of
 * DistillationNestedSourceApplication and DistillationNestedDestinationApplication, but no
 * round measures. One application runs on each of the two nodes. Alice's, the
 * one with the SrcQubits attribute, distributes the pairs and does her half
 * of each round at fixed intervals, and announces each round to Bob. Bob's
 * does his half of a round when the announcement has arrived and he holds the
 * two qubits, and tells Alice.
 *
 * Instead of comparing two outcomes, Bob's application computes their parity
 * into his qubit with a controlled gate and folds "the parity is even" into a
 * flag qubit, which starts as 1 and stays 1 only if every round succeeds. At
 * the end, the probability that the flag is 1 is the exact success
 * probability of the whole protocol, and the state conditioned on the flag is
 * the exact distilled pair. One run replaces the many sampled runs needed
 * otherwise. The control of that gate is Alice's qubit of the pair that is
 * given up, which is on Alice's node: it stands for the outcome that her
 * message would carry. The flag qubit is on Alice's node too.
 *
 * Two limits. Alice's qubit and the flag wait in her memory, so the result
 * is that of the sampled protocol only for memories that dephase, as
 * QuantumPhyEntity::ApplyControlledOperation() explains. And Bob acts when
 * Alice's message arrives: on a link with a finite data rate that is the same
 * moment as in the sampled protocol only if the messages of both have the
 * same size, which the PacketSize attribute sets.
 *
 * The application computes no result itself. When the Finished trace of
 * Alice's application fires, QuantumPhyEntity::PostSelect() of the flag qubit
 * on outcome 1 returns the success probability and conditions the state on
 * success; after that, QuantumPhyEntity::CalculateFidelity() of the first
 * pair gives the fidelity of the distilled pair.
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
    void HandleMessage(const QuantumProtocolHeader& message, const Address& from) override;

    /**
     * Alice: schedule the distillation of some pairs into the first of them.
     *
     * @param srcQubits Alice's qubits of the pairs.
     * @param dstQubits Bob's qubits of the pairs.
     */
    void Distillate(const std::vector<std::string>& srcQubits,
                    const std::vector<std::string>& dstQubits);

    /**
     * Alice: do her half of one round, which distills the first pair of each
     * half, and announce the round to Bob.
     *
     * @param srcQubits Alice's qubits of the pairs.
     * @param dstQubits Bob's qubits of the pairs.
     */
    void DistillateOnce(const std::vector<std::string>& srcQubits,
                        const std::vector<std::string>& dstQubits);

    /**
     * Bob: wait for his two qubits of the oldest announced round.
     */
    void WaitForQubits();

    /**
     * Bob: do his half of the oldest announced round, fold its success into
     * the flag qubit, and tell Alice.
     */
    void FinishRound();

    /// A round that Alice has announced to Bob.
    struct Round
    {
        std::string srcMeasured; //!< Alice's qubit of the pair that is given up
        std::string dstGoal;     //!< Bob's qubit of the pair to keep
        std::string dstMeasured; //!< Bob's qubit of the pair that is given up
        std::string flag;        //!< The flag qubit
        bool last;               //!< Whether this is the last round of the protocol
        Address from;            //!< Address to send the reply to
    };

    std::vector<std::string> m_srcQubits; //!< Alice's qubits, one per pair; empty at Bob
    std::vector<std::string> m_dstQubits; //!< Bob's qubits, one per pair; not used at Bob
    std::string m_flagQubit;              //!< Name of the flag qubit
    Time m_interval;                      //!< Time between two steps of Alice
    Time m_occupied;                      //!< Time of Alice's first free step, from the start
    uint32_t m_nRoundsDone{0};            //!< Alice: number of rounds that Bob has finished
    std::deque<Round> m_rounds;           //!< Bob: announced rounds, in the order of arrival
};

} // namespace ns3

#endif /* DISTILLATION_NESTED_ADAPTED_APPLICATION_H */
