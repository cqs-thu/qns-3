/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef DISTILLATION_HELPER_H
#define DISTILLATION_HELPER_H

#include "quantum-application-helper.h"

#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * Installs DistillationSourceApplication on the node that starts the protocol.
 */
class DistillationSourceHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param srcOwner Owner name of Alice's node.
     * @param dstOwner Owner name of Bob's node.
     */
    DistillationSourceHelper(Ptr<QuantumPhyEntity> qphyent,
                             const std::string& srcOwner,
                             const std::string& dstOwner);
};

/**
 * @ingroup quantum
 * Installs DistillationDestinationApplication on the node at the other end.
 */
class DistillationDestinationHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param srcOwner Owner name of Alice's node.
     * @param dstOwner Owner name of Bob's node.
     */
    DistillationDestinationHelper(Ptr<QuantumPhyEntity> qphyent,
                                  const std::string& srcOwner,
                                  const std::string& dstOwner);
};

} // namespace ns3

#endif /* DISTILLATION_HELPER_H */
