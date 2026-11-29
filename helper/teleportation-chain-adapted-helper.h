/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef TELEPORTATION_CHAIN_ADAPTED_HELPER_H
#define TELEPORTATION_CHAIN_ADAPTED_HELPER_H

#include "quantum-application-helper.h"

#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * Installs TeleportationChainAdaptedApplication on one node of a teleportation chain.
 */
class TeleportationChainAdaptedHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param owner Owner name of the node the application is for.
     * @param nextOwner Owner name of the next node of the chain; empty for the
     *                  last node.
     */
    TeleportationChainAdaptedHelper(Ptr<QuantumPhyEntity> qphyent,
                                    const std::string& owner,
                                    const std::string& nextOwner = "");
};

} // namespace ns3

#endif /* TELEPORTATION_CHAIN_ADAPTED_HELPER_H */
