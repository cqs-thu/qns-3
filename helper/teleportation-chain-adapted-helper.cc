/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-chain-adapted-helper.h"

#include "ns3/pointer.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-phy-entity.h"
#include "ns3/teleportation-chain-adapted-application.h"

namespace ns3
{

TeleportationChainAdaptedHelper::TeleportationChainAdaptedHelper(Ptr<QuantumPhyEntity> qphyent,
                                                                 const std::string& owner,
                                                                 const std::string& nextOwner)
    : QuantumApplicationHelper(TeleportationChainAdaptedApplication::GetTypeId(), qphyent)
{
    // Every node of the chain listens on the same service.
    const std::string service = QuantumService::TELEPORTATION + "_lin_adapt";
    SetService(service);
    SetHome(owner);
    if (!nextOwner.empty())
    {
        SetPeer(nextOwner, service);
    }
}

} // namespace ns3
