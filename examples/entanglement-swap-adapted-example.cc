/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/core-module.h"
#include "ns3/csma-module.h"
#include "ns3/internet-module.h"
#include "ns3/quantum-module.h"

#include <iostream>
#include <string>
#include <vector>

/**
 * @file
 * @ingroup quantum
 * Swap entanglement along a chain of nodes, exactly.
 *
 * Neighboring nodes share Bell pairs. EntanglementSwapAdaptedApplication replaces the
 * measurements of the repeaters by controlled gates onto two flag qubits, so
 * one run yields the exact fidelity of the final pair.
 */

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("EntanglementSwapAdaptedExample");

/// Set once the protocol has finished and its results have been printed.
static bool g_finished = false;

/**
 * Print the fidelity of the final pair. Sink of the Finished trace source.
 *
 * @param qphyent The quantum physical entity.
 * @param pair Names of the qubits of the first and of the last node.
 * @param app The application that finished.
 */
static void
ReportFidelity(Ptr<QuantumPhyEntity> qphyent,
               const std::pair<std::string, std::string>& pair,
               Ptr<const QuantumApplication> app)
{
    std::cout << "Fidelity of the pair shared by the first and the last node: "
              << qphyent->CalculateFidelity(pair) << std::endl;
    g_finished = true;
    Simulator::Stop();
}

int
main(int argc, char* argv[])
{
    uint32_t nNodes = 8;
    double fidelity = 0.95;
    Time linkDelay = MicroSeconds(100);

    CommandLine cmd(__FILE__);
    cmd.AddValue("nNodes", "Number of nodes of the chain", nNodes);
    cmd.AddValue("fidelity", "Fidelity of each distributed Bell pair", fidelity);
    cmd.AddValue("linkDelay", "Time of flight of a qubit over a quantum channel", linkDelay);
    cmd.Parse(argc, argv);
    NS_ABORT_MSG_IF(nNodes < 3, "The chain needs at least 3 nodes");

    // The classical network: all nodes on one CSMA segment, with IPv6.
    NodeContainer nodes;
    nodes.Create(nNodes);
    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", DataRateValue(DataRate("1000kbps")));
    csma.SetChannelAttribute("Delay", TimeValue(MicroSeconds(100)));
    NetDeviceContainer devices = csma.Install(nodes);
    InternetStackHelper internet;
    internet.Install(nodes);
    Ipv6AddressHelper addresses;
    addresses.SetBase("2001:1::", Ipv6Prefix(64));
    addresses.Assign(devices);

    // The quantum network on top of it.
    std::vector<std::string> owners;
    owners.reserve(nNodes);
    for (uint32_t i = 0; i < nNodes; ++i)
    {
        owners.push_back("Owner" + std::to_string(i));
    }
    QuantumNetStackHelper stack;
    Ptr<QuantumPhyEntity> qphyent = stack.Install(nodes, owners);

    // The quantum channels: one between every two neighbors. A qubit takes
    // linkDelay to cross a channel and is depolarized on the way.
    QuantumChannelHelper link;
    link.SetChannelAttribute("Delay", TimeValue(linkDelay));
    link.SetChannelAttribute(
        "ErrorModel",
        PointerValue(
            CreateObjectWithAttributes<DepolarizingErrorModel>("Fidelity", DoubleValue(fidelity))));
    for (uint32_t i = 0; i + 1 < nNodes; ++i)
    {
        link.Install(nodes.Get(i), nodes.Get(i + 1));
    }

    // Name the qubits: node i shares "former" with node i - 1 and "latter" with node i + 1.
    std::vector<std::string> former;
    std::vector<std::string> latter;
    for (uint32_t i = 0; i < nNodes; ++i)
    {
        former.push_back(i == 0 ? "" : owners[i] + "_Former");
        latter.push_back(i + 1 == nNodes ? "" : owners[i] + "_Latter");
    }

    // Every node but the last one shares a Bell pair with the next node.
    for (uint32_t i = 0; i + 1 < nNodes; ++i)
    {
        Ptr<DistributeEprProtocol> distributor = nodes.Get(i)->GetObject<DistributeEprProtocol>();
        Simulator::Schedule(MilliSeconds(100),
                            &DistributeEprProtocol::DistributeEpr,
                            distributor,
                            owners[i + 1],
                            std::pair<std::string, std::string>{latter[i], former[i + 1]});
    }

    // The application swaps as soon as all pairs are in place.
    EntanglementSwapAdaptedHelper helper(qphyent);
    helper.SetAttribute("QubitsFormer", AttributeContainerValue<StringValue>(former));
    helper.SetAttribute("QubitsLatter", AttributeContainerValue<StringValue>(latter));
    ApplicationContainer apps = helper.Install(qphyent->GetQuantumNode(owners.back()));
    // What to report, and when: the fidelity of the final pair, once the chain is done.
    apps.Get(0)->TraceConnectWithoutContext(
        "Finished",
        MakeBoundCallback(&ReportFidelity,
                          qphyent,
                          std::pair<std::string, std::string>{latter.front(), former.back()}));

    // The report stops the simulation; this is only a deadline.
    Simulator::Stop(Hours(1));
    Simulator::Run();
    NS_ABORT_MSG_UNLESS(g_finished, "The protocol did not finish");

    Simulator::Destroy();
    return 0;
}
