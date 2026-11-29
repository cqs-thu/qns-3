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

namespace
{

/// The service on which Bob's application receives the announcements.
const std::string SERVICE = QuantumService::DISTILLATION_NESTED + "_adapt";

} // namespace

DistillationNestedAdaptedHelper::DistillationNestedAdaptedHelper(Ptr<QuantumPhyEntity> qphyent,
                                                                 const std::string& srcOwner,
                                                                 const std::string& dstOwner)
    : QuantumApplicationHelper(DistillationNestedAdaptedApplication::GetTypeId(), qphyent)
{
    SetHome(srcOwner);
    SetPeer(dstOwner, SERVICE);
}

DistillationNestedAdaptedHelper::DistillationNestedAdaptedHelper(Ptr<QuantumPhyEntity> qphyent,
                                                                 const std::string& dstOwner)
    : QuantumApplicationHelper(DistillationNestedAdaptedApplication::GetTypeId(), qphyent)
{
    SetHome(dstOwner);
    SetService(SERVICE);
}

} // namespace ns3
