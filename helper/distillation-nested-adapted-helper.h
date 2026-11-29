/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTILLATION_NESTED_ADAPTED_HELPER_H
#define DISTILLATION_NESTED_ADAPTED_HELPER_H

#include "quantum-application-helper.h"

#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * Installs DistillationNestedAdaptedApplication: with two owner names on Alice's node,
 * which starts the protocol, and with one on Bob's node, which answers.
 */
class DistillationNestedAdaptedHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param srcOwner Owner name of Alice's node.
     * @param dstOwner Owner name of Bob's node.
     */
    DistillationNestedAdaptedHelper(Ptr<QuantumPhyEntity> qphyent,
                                    const std::string& srcOwner,
                                    const std::string& dstOwner);

    /**
     * Constructor for Bob's node, which answers whoever distills with it.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param dstOwner Owner name of Bob's node.
     */
    DistillationNestedAdaptedHelper(Ptr<QuantumPhyEntity> qphyent, const std::string& dstOwner);
};

} // namespace ns3

#endif /* DISTILLATION_NESTED_ADAPTED_HELPER_H */
