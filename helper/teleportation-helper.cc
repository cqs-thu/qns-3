/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "teleportation-helper.h"

#include "ns3/pointer.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-channel.h"
#include "ns3/quantum-phy-entity.h"
#include "ns3/teleportation-destination-application.h"
#include "ns3/teleportation-source-application.h"
#include "ns3/uinteger.h"

namespace ns3
{

TeleportationSourceHelper::TeleportationSourceHelper(Ptr<QuantumPhyEntity> qphyent,
                                                     const std::string& srcOwner,
                                                     const std::string& dstOwner)
    : QuantumApplicationHelper(TeleportationSourceApplication::GetTypeId(), qphyent)
{
    SetHome(srcOwner);
    SetPeer(dstOwner, MakeServiceName(QuantumService::TELEPORTATION, srcOwner, dstOwner));
    // Payload size of the two-bit outcome message of the original implementation.
    SetAttribute("PacketSize", UintegerValue(1024));
}

TeleportationDestinationHelper::TeleportationDestinationHelper(Ptr<QuantumPhyEntity> qphyent,
                                                               const std::string& srcOwner,
                                                               const std::string& dstOwner)
    : QuantumApplicationHelper(TeleportationDestinationApplication::GetTypeId(), qphyent)
{
    SetHome(dstOwner);
    SetPeer(srcOwner);
    SetService(MakeServiceName(QuantumService::TELEPORTATION, srcOwner, dstOwner));
}

} // namespace ns3
