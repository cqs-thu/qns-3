/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "entanglement-swap-helper.h"

#include "ns3/entanglement-swap-destination-application.h"
#include "ns3/entanglement-swap-source-application.h"
#include "ns3/pointer.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-node.h"
#include "ns3/quantum-phy-entity.h"
#include "ns3/uinteger.h"

namespace ns3
{

EntanglementSwapSourceHelper::EntanglementSwapSourceHelper(Ptr<QuantumPhyEntity> qphyent,
                                                           const std::string& srcOwner,
                                                           const std::string& dstOwner)
    : QuantumApplicationHelper(EntanglementSwapSourceApplication::GetTypeId(), qphyent)
{
    SetHome(srcOwner);
    SetPeer(dstOwner, QuantumService::ENTANGLEMENT_SWAP);
    // Payload size of the two-bit outcome message of the original implementation.
    SetAttribute("PacketSize", UintegerValue(1024));
}

EntanglementSwapDestinationHelper::EntanglementSwapDestinationHelper(Ptr<QuantumPhyEntity> qphyent,
                                                                     Ptr<QuantumNode> node)
    : QuantumApplicationHelper(EntanglementSwapDestinationApplication::GetTypeId(), qphyent)
{
    SetHome(node->GetOwner());
    SetService(QuantumService::ENTANGLEMENT_SWAP);
}

} // namespace ns3
