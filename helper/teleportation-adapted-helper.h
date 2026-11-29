/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef TELEPORTATION_ADAPTED_HELPER_H
#define TELEPORTATION_ADAPTED_HELPER_H

#include "quantum-application-helper.h"

#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * Installs TeleportationAdaptedApplication on the node that starts the protocol.
 */
class TeleportationAdaptedHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param srcOwner Owner name of Alice's node.
     * @param dstOwner Owner name of Bob's node.
     */
    TeleportationAdaptedHelper(Ptr<QuantumPhyEntity> qphyent,
                               const std::string& srcOwner,
                               const std::string& dstOwner);
};

} // namespace ns3

#endif /* TELEPORTATION_ADAPTED_HELPER_H */
