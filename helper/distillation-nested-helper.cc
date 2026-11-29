/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distillation-nested-helper.h"

#include "ns3/distillation-nested-destination-application.h"
#include "ns3/distillation-nested-source-application.h"
#include "ns3/pointer.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-phy-entity.h"

namespace ns3
{

DistillationNestedSourceHelper::DistillationNestedSourceHelper(Ptr<QuantumPhyEntity> qphyent,
                                                               const std::string& srcOwner,
                                                               const std::string& dstOwner)
    : QuantumApplicationHelper(DistillationNestedSourceApplication::GetTypeId(), qphyent)
{
    SetHome(srcOwner);
    SetPeer(dstOwner, MakeServiceName(QuantumService::DISTILLATION_NESTED, srcOwner, dstOwner));
}

DistillationNestedDestinationHelper::DistillationNestedDestinationHelper(
    Ptr<QuantumPhyEntity> qphyent,
    const std::string& srcOwner,
    const std::string& dstOwner)
    : QuantumApplicationHelper(DistillationNestedDestinationApplication::GetTypeId(), qphyent)
{
    SetHome(dstOwner);
    SetPeer(srcOwner);
    SetService(MakeServiceName(QuantumService::DISTILLATION_NESTED, srcOwner, dstOwner));
}

} // namespace ns3
