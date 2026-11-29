/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distillation-helper.h"

#include "ns3/distillation-destination-application.h"
#include "ns3/distillation-source-application.h"
#include "ns3/pointer.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-phy-entity.h"

namespace ns3
{

DistillationSourceHelper::DistillationSourceHelper(Ptr<QuantumPhyEntity> qphyent,
                                                   const std::string& srcOwner,
                                                   const std::string& dstOwner)
    : QuantumApplicationHelper(DistillationSourceApplication::GetTypeId(), qphyent)
{
    SetHome(srcOwner);
    SetPeer(dstOwner, MakeServiceName(QuantumService::DISTILLATION, srcOwner, dstOwner));
}

DistillationDestinationHelper::DistillationDestinationHelper(Ptr<QuantumPhyEntity> qphyent,
                                                             const std::string& srcOwner,
                                                             const std::string& dstOwner)
    : QuantumApplicationHelper(DistillationDestinationApplication::GetTypeId(), qphyent)
{
    SetHome(dstOwner);
    SetPeer(srcOwner);
    SetService(MakeServiceName(QuantumService::DISTILLATION, srcOwner, dstOwner));
}

} // namespace ns3
