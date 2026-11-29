/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ENTANGLEMENT_SWAP_ADAPTED_HELPER_H
#define ENTANGLEMENT_SWAP_ADAPTED_HELPER_H

#include "quantum-application-helper.h"

namespace ns3
{

/**
 * @ingroup quantum
 * Installs EntanglementSwapAdaptedApplication; pass the last node of the chain to Install().
 */
class EntanglementSwapAdaptedHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     */
    explicit EntanglementSwapAdaptedHelper(Ptr<QuantumPhyEntity> qphyent);
};

} // namespace ns3

#endif /* ENTANGLEMENT_SWAP_ADAPTED_HELPER_H */
