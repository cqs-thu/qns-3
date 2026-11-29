/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/quantum-module.h"

#include <string>
#include <utility>
#include <vector>

/**
 * @file
 * @ingroup quantum
 * Make a mistake that the quantum module refuses, and see what it says.
 *
 * The program makes the mistake named by --mistake, and the module stops the
 * simulation with a message:
 *
 * - discard: a qubit is discarded while it is crossing a quantum channel;
 * - send: a protocol sends a classical message to a node that the sender
 *   cannot reach;
 * - noise: a default noise model of the physical layer is set to null;
 * - busy: a script uses a qubit while a protocol of its node still holds it;
 * - impatient: another protocol of the node does;
 * - absent: a qubit is sent to an application that its node does not have;
 * - twice: two applications of a node receive for the same service;
 * - nopeer: an application asks for a pair with a peer application that the
 *   script has not named.
 *
 * The test suite runs the program once for each mistake and compares the
 * message with the expected one, as ns-3 does for its own fatal errors.
 */

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("QuantumRefusalExample");

/**
 * A protocol that acts on the qubit B0 of its node without waiting for it.
 */
class ImpatientApplication : public QuantumApplication
{
  private:
    void DoStartApplication() override
    {
        Schedule(MilliSeconds(50), &ImpatientApplication::Act, this);
    }

    /**
     * Flip B0, whoever holds it.
     */
    void Act()
    {
        GetQuantumPhyEntity()->ApplyGate(GetOwner(), QuantumGate::PAULI_X, {}, {"B0"});
    }
};

/**
 * A protocol that asks for a Bell pair with its peer application.
 */
class PairingApplication : public QuantumApplication
{
  private:
    void DoStartApplication() override
    {
        DistributeEpr({"A0", "B0"});
    }
};

int
main(int argc, char* argv[])
{
    std::string mistake = "discard";

    CommandLine cmd(__FILE__);
    cmd.AddValue(
        "mistake",
        "The mistake to make: discard, send, noise, busy, impatient, absent, twice or nopeer",
        mistake);
    cmd.Parse(argc, argv);

    // Two nodes with a network stack, but with no classical link between them.
    NodeContainer nodes;
    nodes.Create(2);
    InternetStackHelper internet;
    internet.Install(nodes);

    QuantumNetStackHelper stack;
    stack.SetBackend("ns3::StabilizerBackend");
    if (mistake == "noise")
    {
        stack.SetPhyAttribute("DefaultMemoryErrorModel", PointerValue());
    }
    Ptr<QuantumPhyEntity> qphyent = stack.Install(nodes, {"Alice", "Bob"});

    // A qubit takes 10 ms to cross the quantum channel.
    QuantumChannelHelper link;
    link.SetChannelAttribute("Delay", TimeValue(MilliSeconds(10)));
    link.Install(nodes.Get(0), nodes.Get(1));

    if (mistake == "discard")
    {
        // Bob's half of the pair is on the channel from 0 to 10 ms.
        Simulator::Schedule(Seconds(0),
                            &DistributeEprProtocol::DistributeEpr,
                            nodes.Get(0)->GetObject<DistributeEprProtocol>(),
                            "Bob",
                            std::pair<std::string, std::string>{"A0", "B0"});
        Simulator::Schedule(MilliSeconds(5),
                            &QuantumPhyEntity::PartialTrace,
                            qphyent,
                            std::vector<std::string>{"B0"});
    }
    else if (mistake == "send" || mistake == "busy" || mistake == "impatient" ||
             mistake == "absent" || mistake == "twice")
    {
        // A teleportation from Alice to Bob. Bob gets an address by hand that
        // no route of Alice leads to.
        qphyent->GetQuantumNode("Bob")->SetAddress(Ipv4Address("10.9.9.9"));
        TeleportationSourceHelper srcHelper(qphyent, "Alice", "Bob");
        srcHelper.SetAttribute("Qubits", PairValue<StringValue, StringValue>({"A0", "A1"}));
        srcHelper.SetAttribute("Qubit", StringValue("B0"));
        srcHelper.SetAttribute("Input",
                               PointerValue(CreateObject<Qubit>(QuantumState::KET_0, "A0")));
        srcHelper.Install();
        TeleportationDestinationHelper dstHelper(qphyent, "Alice", "Bob");
        dstHelper.SetAttribute("Qubit", StringValue("B0"));
        if (mistake != "absent")
        {
            // With "send" nothing else is wrong: Alice measures after 100 ms
            // and cannot send her outcomes.
            dstHelper.Install();
        }
        // With "absent" the qubit B0 arrives after 10 ms for an application
        // that Bob does not have.
        if (mistake == "twice")
        {
            // A second application of Bob receives for the same service.
            dstHelper.Install();
        }
        if (mistake == "impatient")
        {
            // B0 arrives after 10 ms. From then on Bob's application holds it,
            // until it has corrected it. Another protocol of Bob acts on it
            // before, instead of waiting for it.
            nodes.Get(1)->AddApplication(CreateObject<ImpatientApplication>());
        }
        if (mistake == "busy")
        {
            // The same mistake, made by the script.
            Simulator::Schedule(MilliSeconds(50),
                                &QuantumPhyEntity::ApplyGate,
                                qphyent,
                                "Bob",
                                QuantumGate::PAULI_X,
                                QuantumTensorData{},
                                std::vector<std::string>{"B0"});
        }
    }
    else if (mistake == "nopeer")
    {
        // An application asks for a pair with its peer application, and the
        // script has not said which application that is: Remote is not set.
        Ptr<PairingApplication> app = CreateObject<PairingApplication>();
        app->SetAttribute("PeerOwner", StringValue("Bob"));
        nodes.Get(0)->AddApplication(app);
    }
    else if (mistake == "noise")
    {
        Simulator::Schedule(Seconds(0),
                            &QuantumPhyEntity::GenerateQubitsPure,
                            qphyent,
                            "Alice",
                            QuantumState::KET_0,
                            std::vector<std::string>{"A0"});
    }
    else
    {
        NS_ABORT_MSG("Unknown mistake "
                     << mistake
                     << "; use discard, send, noise, busy, impatient, absent, twice or nopeer");
    }

    Simulator::Run();
    Simulator::Destroy();
    return 0;
}
