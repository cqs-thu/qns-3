/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-adapted-helper.h"

#include "ns3/pointer.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-phy-entity.h"
#include "ns3/teleportation-adapted-application.h"

namespace ns3
{

TeleportationAdaptedHelper::TeleportationAdaptedHelper(Ptr<QuantumPhyEntity> qphyent,
                                                       const std::string& srcOwner,
                                                       const std::string& dstOwner)
    : QuantumApplicationHelper(TeleportationAdaptedApplication::GetTypeId(), qphyent)
{
    SetHome(srcOwner);
    SetPeer(dstOwner);
}

} // namespace ns3
