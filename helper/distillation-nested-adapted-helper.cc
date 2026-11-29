/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "distillation-nested-adapted-helper.h"

#include "ns3/distillation-nested-adapted-application.h"
#include "ns3/pointer.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-phy-entity.h"

namespace ns3
{

DistillationNestedAdaptedHelper::DistillationNestedAdaptedHelper(Ptr<QuantumPhyEntity> qphyent,
                                                                 const std::string& srcOwner,
                                                                 const std::string& dstOwner)
    : QuantumApplicationHelper(DistillationNestedAdaptedApplication::GetTypeId(), qphyent)
{
    SetHome(srcOwner);
    SetPeer(dstOwner);
}

} // namespace ns3
