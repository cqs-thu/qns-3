/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef TELEPORTATION_HELPER_H
#define TELEPORTATION_HELPER_H

#include "quantum-application-helper.h"

#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * Installs TeleportationSourceApplication on the node that starts the protocol.
 */
class TeleportationSourceHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param srcOwner Owner name of Alice's node.
     * @param dstOwner Owner name of Bob's node.
     */
    TeleportationSourceHelper(Ptr<QuantumPhyEntity> qphyent,
                              const std::string& srcOwner,
                              const std::string& dstOwner);
};

/**
 * @ingroup quantum
 * Installs TeleportationDestinationApplication on the node at the other end.
 */
class TeleportationDestinationHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param srcOwner Owner name of Alice's node.
     * @param dstOwner Owner name of Bob's node.
     */
    TeleportationDestinationHelper(Ptr<QuantumPhyEntity> qphyent,
                                   const std::string& srcOwner,
                                   const std::string& dstOwner);
};

} // namespace ns3

#endif /* TELEPORTATION_HELPER_H */
