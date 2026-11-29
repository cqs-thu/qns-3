/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef ENTANGLEMENT_SWAP_HELPER_H
#define ENTANGLEMENT_SWAP_HELPER_H

#include "quantum-application-helper.h"

#include <string>

namespace ns3
{

/**
 * @ingroup quantum
 * Installs EntanglementSwapSourceApplication on a repeater node of a swapping chain.
 */
class EntanglementSwapSourceHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param srcOwner Owner name of the repeater node.
     * @param dstOwner Owner name of the last node of the chain, which receives
     *                 the outcomes.
     */
    EntanglementSwapSourceHelper(Ptr<QuantumPhyEntity> qphyent,
                                 const std::string& srcOwner,
                                 const std::string& dstOwner);
};

/**
 * @ingroup quantum
 * Installs EntanglementSwapDestinationApplication on the last node of a swapping chain.
 */
class EntanglementSwapDestinationHelper : public QuantumApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param qphyent The quantum physical entity of the network.
     * @param node The last node of the chain.
     */
    EntanglementSwapDestinationHelper(Ptr<QuantumPhyEntity> qphyent, Ptr<QuantumNode> node);
};

} // namespace ns3

#endif /* ENTANGLEMENT_SWAP_HELPER_H */
