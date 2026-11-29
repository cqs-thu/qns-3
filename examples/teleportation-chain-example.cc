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
 * Teleport a qubit along a chain of nodes, hop by hop, sampling every measurement.
 *
 * Node i teleports the qubit to node i + 1 with TeleportationSourceApplication and
 * TeleportationDestinationApplication. The hops run one after another. Because all noise in this
 * module is Pauli noise, the final state does not depend on the sampled outcomes; compare with
 * teleportation-chain-adapted-example, which obtains it without sampling.
 */

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("TeleportationChainExample");

/// Set once the protocol has finished and its results have been printed.
static bool g_finished = false;

/**
 * Print the state of the teleported qubit. Sink of the Finished trace source.
 *
 * @param qphyent The quantum physical entity.
 * @param state The state that was to be teleported.
 * @param qubit Name of the qubit that now holds the state.
 * @param app The application that finished.
 */
static void
ReportTeleportedState(Ptr<QuantumPhyEntity> qphyent,
                      const QuantumTensorData& state,
                      const std::string& qubit,
                      Ptr<const QuantumApplication> app)
{
    const QuantumTensorData output =
        qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {qubit});
    // The fidelity of the output with the input state is <state| output |state>.
    std::complex<double> overlap = 0;
    for (std::size_t row = 0; row < 2; ++row)
    {
        for (std::size_t col = 0; col < 2; ++col)
        {
            overlap += std::conj(state[row]) * output[2 * row + col] * state[col];
        }
    }
    std::cout << "Density matrix of the teleported qubit, row by row:";
    for (const auto& entry : output)
    {
        std::cout << " " << entry;
    }
    std::cout << std::endl;
    std::cout << "Fidelity with the input state: " << overlap.real() << std::endl;
    g_finished = true;
    Simulator::Stop();
}

int
main(int argc, char* argv[])
{
    uint32_t nNodes = 4;
    double fidelity = 0.93;
    Time hopInterval = MilliSeconds(500);
    Time linkDelay = MicroSeconds(100);

    CommandLine cmd(__FILE__);
    cmd.AddValue("nNodes", "Number of nodes of the chain", nNodes);
    cmd.AddValue("fidelity", "Fidelity of each distributed Bell pair", fidelity);
    cmd.AddValue("hopInterval",
                 "Time between the starts of two consecutive hops; a hop that would start "
                 "before the previous one has finished waits for its qubit",
                 hopInterval);
    cmd.AddValue("linkDelay", "Time of flight of a qubit over a quantum channel", linkDelay);
    cmd.Parse(argc, argv);
    NS_ABORT_MSG_IF(nNodes < 2, "The chain needs at least 2 nodes");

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

    // The state to teleport: sqrt(5/7) |0> + i sqrt(2/7) |1>.
    const QuantumTensorData state{{std::sqrt(5.0 / 7.0), 0.0}, {0.0, std::sqrt(2.0 / 7.0)}};

    // A node can only teleport the qubit onward once it has it and has
    // corrected it. The destination of a hop holds the qubit until then, and
    // the source of the next hop, on the same node, waits for the qubit. So
    // a hopInterval that is shorter than a hop takes does no harm.
    Ptr<Application> lastDestination;
    for (uint32_t i = 0; i + 1 < nNodes; ++i)
    {
        TeleportationSourceHelper srcHelper(qphyent, owners[i], owners[i + 1]);
        srcHelper.SetAttribute(
            "Qubits",
            PairValue<StringValue, StringValue>({owners[i] + "_Qubit0", owners[i] + "_Qubit1"}));
        srcHelper.SetAttribute("Qubit", StringValue(owners[i + 1] + "_Qubit0"));
        if (i == 0)
        {
            srcHelper.SetAttribute("Input",
                                   PointerValue(CreateObject<Qubit>(state, owners[0] + "_Qubit0")));
        }
        srcHelper.Install().Start(i * hopInterval);

        TeleportationDestinationHelper dstHelper(qphyent, owners[i], owners[i + 1]);
        dstHelper.SetAttribute("Qubit", StringValue(owners[i + 1] + "_Qubit0"));
        ApplicationContainer dstApp = dstHelper.Install();
        dstApp.Start(i * hopInterval);
        lastDestination = dstApp.Get(0);
    }
    // What to report, and when: the state at the last node, once it is corrected.
    lastDestination->TraceConnectWithoutContext(
        "Finished",
        MakeBoundCallback(&ReportTeleportedState, qphyent, state, owners.back() + "_Qubit0"));

    // The report stops the simulation.
    Simulator::Run();
    NS_ABORT_MSG_UNLESS(g_finished, "The protocol did not finish");

    Simulator::Destroy();
    return 0;
}
