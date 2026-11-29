/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "entanglement-swap-adapted-local-helper.h"

#include "ns3/entanglement-swap-adapted-local-application.h"
#include "ns3/pointer.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-phy-entity.h"

namespace ns3
{

EntanglementSwapAdaptedLocalHelper::EntanglementSwapAdaptedLocalHelper(
    Ptr<QuantumPhyEntity> qphyent)
    : QuantumApplicationHelper(EntanglementSwapAdaptedLocalApplication::GetTypeId(), qphyent)
{
}

} // namespace ns3
