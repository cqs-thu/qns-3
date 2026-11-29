/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/address.h"
#include "ns3/application-container.h"
#include "ns3/attribute-container.h"
#include "ns3/config.h"
#include "ns3/cu-tensor-net-backend.h"
#include "ns3/distillation-destination-application.h"
#include "ns3/distillation-helper.h"
#include "ns3/distillation-nested-adapted-application.h"
#include "ns3/distillation-nested-adapted-helper.h"
#include "ns3/distillation-nested-destination-application.h"
#include "ns3/distillation-nested-helper.h"
#include "ns3/distillation-nested-source-application.h"
#include "ns3/distillation-source-application.h"
#include "ns3/distribute-epr-protocol.h"
#include "ns3/double.h"
#include "ns3/entanglement-swap-adapted-application.h"
#include "ns3/entanglement-swap-adapted-helper.h"
#include "ns3/entanglement-swap-adapted-local-application.h"
#include "ns3/entanglement-swap-adapted-local-helper.h"
#include "ns3/entanglement-swap-destination-application.h"
#include "ns3/entanglement-swap-helper.h"
#include "ns3/entanglement-swap-source-application.h"
#include "ns3/event-impl.h"
#include "ns3/inet-socket-address.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-address-helper.h"
#include "ns3/ipv4-address.h"
#include "ns3/make-event.h"
#include "ns3/node-container.h"
#include "ns3/packet.h"
#include "ns3/pair.h"
#include "ns3/pointer.h"
#include "ns3/quantum-application.h"
#include "ns3/quantum-backend.h"
#include "ns3/quantum-basis.h"
#include "ns3/quantum-channel-helper.h"
#include "ns3/quantum-channel.h"
#include "ns3/quantum-error-model.h"
#include "ns3/quantum-memory.h"
#include "ns3/quantum-net-device.h"
#include "ns3/quantum-net-stack-helper.h"
#include "ns3/quantum-node.h"
#include "ns3/quantum-operation.h"
#include "ns3/quantum-phy-entity.h"
#include "ns3/quantum-protocol-header.h"
#include "ns3/qubit.h"
#include "ns3/random-variable-stream.h"
#include "ns3/simple-net-device-helper.h"
#include "ns3/simulator.h"
#include "ns3/stabilizer-backend.h"
#include "ns3/string.h"
#include "ns3/teleportation-adapted-application.h"
#include "ns3/teleportation-adapted-helper.h"
#include "ns3/teleportation-chain-adapted-application.h"
#include "ns3/teleportation-chain-adapted-helper.h"
#include "ns3/teleportation-destination-application.h"
#include "ns3/teleportation-helper.h"
#include "ns3/teleportation-source-application.h"
#include "ns3/tensor-network-backend.h"
#include "ns3/test.h"
#include "ns3/type-id.h"
#include "ns3/uinteger.h"

#include <cmath>
#include <complex>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

/**
 * @file
 * @ingroup quantum-tests
 * Tests of the quantum module.
 */

/**
 * @defgroup quantum-tests Tests for the quantum module
 * @ingroup quantum
 * @ingroup tests
 */

namespace ns3
{

namespace tests
{

namespace
{

/// Tolerance for quantities that the simulation computes exactly.
constexpr double TOLERANCE = 1e-9;

/// TypeId name of the backend that takes any state and gate.
const std::string TENSOR_NETWORK = "ns3::TensorNetworkBackend";

/// TypeId name of the backend for stabilizer states.
const std::string STABILIZER = "ns3::StabilizerBackend";

/// TypeId name of the tensor network backend that contracts with cuTensorNet.
const std::string CU_TENSOR_NET = "ns3::CuTensorNetBackend";

/// The state to teleport in the tests; its amplitudes are not real on purpose.
const QuantumTensorData TEST_STATE{{std::sqrt(5.0 / 7.0), 0.0}, {0.0, std::sqrt(2.0 / 7.0)}};

/**
 * Build the density matrix of a pure state.
 *
 * @param state The state vector.
 * @return The projector onto the state.
 */
QuantumTensorData
DensityMatrix(const QuantumTensorData& state)
{
    QuantumTensorData rho;
    for (const auto& ket : state)
    {
        for (const auto& bra : state)
        {
            rho.push_back(ket * std::conj(bra));
        }
    }
    return rho;
}

/**
 * Measure how far two tensors are apart.
 *
 * @param a The first tensor.
 * @param b The second tensor.
 * @return The largest absolute difference of two entries; infinity if the
 *         sizes differ.
 */
double
Distance(const QuantumTensorData& a, const QuantumTensorData& b)
{
    if (a.size() != b.size())
    {
        return std::numeric_limits<double>::infinity();
    }
    double distance = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        distance = std::max(distance, std::abs(a[i] - b[i]));
    }
    return distance;
}

/**
 * A small quantum network for the tests: the nodes share one classical
 * channel and are named Owner0, Owner1, and so on.
 */
struct TestNetwork
{
    /// Which noise the network has.
    enum class Noise
    {
        DEFAULT,      //!< The default models
        CHANNEL_ONLY, //!< Only the noise of the quantum channels
        NONE          //!< No noise
    };

    /**
     * Constructor.
     *
     * @param nNodes Number of nodes.
     * @param noise Which noise the network has.
     * @param backend TypeId name of the backend.
     * @param stream First random stream of the quantum stack. Networks with
     *               the same value draw the same measurement outcomes.
     */
    TestNetwork(uint32_t nNodes,
                Noise noise,
                const std::string& backend = TENSOR_NETWORK,
                int64_t stream = 1)
    {
        nodes.Create(nNodes);
        SimpleNetDeviceHelper deviceHelper;
        deviceHelper.SetChannelAttribute("Delay", TimeValue(MilliSeconds(1)));
        NetDeviceContainer devices = deviceHelper.Install(nodes);
        InternetStackHelper internet;
        internet.Install(nodes);
        // ARP delays its requests by a random jitter. Fixing the streams gives
        // every network of the tests the same message timing.
        internet.AssignStreams(nodes, 100);
        Ipv4AddressHelper addresses;
        addresses.SetBase("10.1.1.0", "255.255.255.0");
        addresses.Assign(devices);

        QuantumNetStackHelper stack;
        stack.SetBackend(backend);
        if (noise != Noise::DEFAULT)
        {
            // The longest representable coherence time and a gate of zero
            // duration leave no memory noise and no gate noise.
            stack.SetPhyAttribute("DefaultMemoryErrorModel",
                                  PointerValue(CreateObjectWithAttributes<TimeDephasingErrorModel>(
                                      "CoherenceTime",
                                      TimeValue(Time::Max()))));
            stack.SetPhyAttribute("DefaultGateErrorModel",
                                  PointerValue(CreateObjectWithAttributes<GateDephasingErrorModel>(
                                      "GateDuration",
                                      TimeValue(Time(0)))));
        }
        if (noise == Noise::NONE)
        {
            stack.SetPhyAttribute(
                "DefaultChannelErrorModel",
                PointerValue(CreateObjectWithAttributes<DepolarizingErrorModel>("Fidelity",
                                                                                DoubleValue(1.0))));
        }
        for (uint32_t i = 0; i < nNodes; ++i)
        {
            owners.push_back("Owner" + std::to_string(i));
        }
        qphyent = stack.Install(nodes, owners);
        stack.AssignStreams(nodes, stream);
    }

    /**
     * Link two nodes by a quantum channel, unless they are linked already.
     *
     * @param a Index of one node.
     * @param b Index of the other node.
     * @return The channel.
     */
    Ptr<QuantumChannel> Link(uint32_t a, uint32_t b) const
    {
        if (!QuantumChannelHelper::GetChannel(nodes.Get(a), nodes.Get(b)))
        {
            QuantumChannelHelper().Install(nodes.Get(a), nodes.Get(b));
        }
        return QuantumChannelHelper::GetChannel(nodes.Get(a), nodes.Get(b));
    }

    /**
     * Link two nodes by a quantum channel that depolarizes.
     *
     * @param a Index of one node.
     * @param b Index of the other node.
     * @param fidelity Fidelity of a Bell pair distributed over the channel.
     */
    void Link(uint32_t a, uint32_t b, double fidelity) const
    {
        Link(a, b)->SetErrorModel(
            CreateObjectWithAttributes<DepolarizingErrorModel>("Fidelity", DoubleValue(fidelity)));
    }

    NodeContainer nodes;             //!< The nodes
    std::vector<std::string> owners; //!< Their owner names
    Ptr<QuantumPhyEntity> qphyent;   //!< The quantum physical entity
};

/**
 * Compute the fidelity of a Bell pair swapped along a chain of Werner pairs.
 *
 * @param fidelity Fidelity of each pair of the chain.
 * @param nPairs Number of pairs in the chain.
 * @return The fidelity of the final pair.
 */
double
SwappedFidelity(double fidelity, unsigned nPairs)
{
    return 0.25 + 0.75 * std::pow((4 * fidelity - 1) / 3, nPairs);
}

/**
 * A two-qubit state that is diagonal in the Bell basis.
 */
struct BellDiagonal
{
    double phiPlus{0};  //!< Weight of (|00> + |11>) / sqrt(2), the fidelity
    double phiMinus{0}; //!< Weight of (|00> - |11>) / sqrt(2)
    double psiPlus{0};  //!< Weight of (|01> + |10>) / sqrt(2)
    double psiMinus{0}; //!< Weight of (|01> - |10>) / sqrt(2)
};

/**
 * Apply one round of distillation to two copies of a Bell-diagonal state.
 *
 * The round detects bit flips but doubles phase flips, see [Bennett1996].
 *
 * @param in The state of each of the two pairs.
 * @param [out] probability The probability that the round succeeds.
 * @return The state of the kept pair after a successful round.
 */
BellDiagonal
DistillRound(const BellDiagonal& in, double& probability)
{
    const double phi = in.phiPlus + in.phiMinus;
    const double psi = in.psiPlus + in.psiMinus;
    probability = phi * phi + psi * psi;
    BellDiagonal out;
    out.phiPlus = (in.phiPlus * in.phiPlus + in.phiMinus * in.phiMinus) / probability;
    out.phiMinus = 2 * in.phiPlus * in.phiMinus / probability;
    out.psiPlus = (in.psiPlus * in.psiPlus + in.psiMinus * in.psiMinus) / probability;
    out.psiMinus = 2 * in.psiPlus * in.psiMinus / probability;
    return out;
}

/**
 * A memory that flips its qubits: over a duration t a qubit suffers a Pauli X
 * error with probability (1 - exp(-t / T)) / 2.
 *
 * The module has no such model. The tests use it because, unlike dephasing,
 * the noise shows in the outcome of a measurement. It is also an example of a
 * noise model that a simulation adds.
 */
class TimeBitFlipErrorModel : public QuantumErrorModel
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId()
    {
        static TypeId tid = TypeId("ns3::tests::TimeBitFlipErrorModel")
                                .SetParent<QuantumErrorModel>()
                                .SetGroupName("Quantum")
                                .HideFromDocumentation();
        return tid;
    }

    /**
     * Constructor.
     * @param flipTime The time T.
     */
    explicit TimeBitFlipErrorModel(Time flipTime)
        : m_flipTime(flipTime)
    {
    }

    QuantumOperation GetOperation(Time elapsed) const override
    {
        const double probability =
            (1 - std::exp(-elapsed.GetSeconds() / m_flipTime.GetSeconds())) / 2;
        return {{QuantumGate::IDENTITY, QuantumGate::PAULI_X},
                {QuantumMatrix::IDENTITY, QuantumMatrix::PAULI_X},
                {1 - probability, probability}};
    }

    bool IsTimeAdditive() const override
    {
        // Two waits compose into one, as for dephasing.
        return true;
    }

    std::string GetDescription() const override
    {
        return "TimeBitFlipErrorModel of the tests";
    }

  private:
    Time m_flipTime; //!< The time T
};

/**
 * Sets the default value of an attribute for as long as the object lives, and
 * puts the old default back afterwards, so that a test leaves the defaults as
 * it found them however it ends.
 */
class ScopedDefault
{
  public:
    /**
     * Constructor.
     *
     * @param tidName Name of the TypeId.
     * @param attribute Name of the attribute.
     * @param value The default value to set.
     */
    ScopedDefault(const std::string& tidName,
                  const std::string& attribute,
                  const AttributeValue& value)
        : m_name(tidName + "::" + attribute)
    {
        TypeId::AttributeInformation info;
        TypeId::LookupByName(tidName).LookupAttributeByName(attribute, &info);
        m_old = info.initialValue;
        Config::SetDefault(m_name, value);
    }

    ~ScopedDefault()
    {
        Config::SetDefault(m_name, *m_old);
    }

    ScopedDefault(const ScopedDefault&) = delete;
    ScopedDefault& operator=(const ScopedDefault&) = delete;

  private:
    std::string m_name;              //!< Full name of the attribute
    Ptr<const AttributeValue> m_old; //!< The default before
};

} // namespace

/**
 * @ingroup quantum-tests
 * An application whose steps are functions of a test: each one runs when an
 * owner holds given qubits.
 */
class WaitingApplication : public QuantumApplication
{
  public:
    /**
     * Add a step; call this before the simulation starts.
     *
     * @param owner Owner name of the node that must hold the qubits.
     * @param qubits Names of the qubits.
     * @param step The function to run then.
     */
    void Wait(const std::string& owner,
              const std::vector<std::string>& qubits,
              std::function<void()> step)
    {
        m_steps.push_back({owner, qubits, std::move(step)});
    }

  private:
    void DoStartApplication() override
    {
        for (const auto& step : m_steps)
        {
            ScheduleWhenOwned(step.owner,
                              step.qubits,
                              &WaitingApplication::Run,
                              this,
                              step.function);
        }
    }

    /**
     * Run a step.
     *
     * @param function The function of the step.
     */
    void Run(std::function<void()> function)
    {
        function();
        if (++m_nRun == m_steps.size())
        {
            // The protocol of this application is over: it frees what it holds.
            NotifyFinished();
        }
    }

    /// A step of the application.
    struct Step
    {
        std::string owner;               //!< The owner that must hold the qubits
        std::vector<std::string> qubits; //!< The qubits
        std::function<void()> function;  //!< What to run then
    };

    std::vector<Step> m_steps; //!< The steps, in the order in which they were added
    std::size_t m_nRun{0};     //!< Number of steps that have run
};

/**
 * @ingroup quantum-tests
 * Test the functions of quantum-basis.h and the message encoding.
 */
class QuantumBasisTestCase : public TestCase
{
  public:
    QuantumBasisTestCase()
        : TestCase("Basic vocabulary")
    {
    }

  private:
    void DoRun() override
    {
        NS_TEST_EXPECT_MSG_EQ(CountQubits(1), 0, "a scalar holds no qubit");
        NS_TEST_EXPECT_MSG_EQ(CountQubits(8), 3, "eight amplitudes hold three qubits");
        NS_TEST_EXPECT_MSG_EQ((FindBuiltinGate(QuantumGate::CNOT) == &QuantumMatrix::CNOT),
                              true,
                              "CNOT is built in");
        NS_TEST_EXPECT_MSG_EQ((FindBuiltinGate("NoSuchGate") == nullptr), true, "unknown gate");

        const QuantumTensorData werner = MakeWernerState(0.8);
        NS_TEST_EXPECT_MSG_EQ_TOL((werner[0] + werner[5] + werner[10] + werner[15]).real(),
                                  1.0,
                                  TOLERANCE,
                                  "a density matrix has trace one");
        NS_TEST_EXPECT_MSG_EQ_TOL(((werner[0] + werner[3] + werner[12] + werner[15]) / 2.0).real(),
                                  0.8,
                                  TOLERANCE,
                                  "the Werner state has the requested fidelity");

        const std::vector<std::string> half{"a", "b"};
        const std::vector<std::string> all{"a", "b", "c", "d"};
        NS_TEST_EXPECT_MSG_EQ((GetFirstHalf(all) == half), true, "first half");
        NS_TEST_EXPECT_MSG_EQ(GetSecondHalf(all).front(), "c", "second half");

        // A message survives the trip through a packet. A name may hold any
        // character, and it may be empty.
        const QuantumProtocolHeader sent({true, false, true}, {"Owner0.Qubit0", ""});
        Ptr<Packet> packet = Create<Packet>(10);
        packet->AddHeader(sent);
        NS_TEST_EXPECT_MSG_EQ(packet->GetSize(),
                              10 + sent.GetSerializedSize(),
                              "the header has the size it announces");
        QuantumProtocolHeader received;
        packet->RemoveHeader(received);
        NS_TEST_EXPECT_MSG_EQ((received.GetBits() == sent.GetBits()), true, "bits are preserved");
        NS_TEST_EXPECT_MSG_EQ((received.GetNames() == sent.GetNames()),
                              true,
                              "names are preserved");
        NS_TEST_EXPECT_MSG_EQ(packet->GetSize(), 10, "the payload is left");
        std::ostringstream printed;
        received.Print(printed);
        NS_TEST_EXPECT_MSG_EQ(printed.str(),
                              "bits=101 names=Owner0.Qubit0,",
                              "a message prints its bits and names");
    }
};

/**
 * @ingroup quantum-tests
 * Test the state operations of QuantumPhyEntity, without a network.
 */
class QuantumStateTestCase : public TestCase
{
  public:
    QuantumStateTestCase()
        : TestCase("State preparation, gates, measurement and partial trace")
    {
    }

  private:
    void DoRun() override
    {
        // The backend is created when it is first used, so its type can be
        // chosen until then.
        Ptr<QuantumPhyEntity> other = CreateObject<QuantumPhyEntity>();
        other->SetAttribute("BackendType", TypeIdValue(StabilizerBackend::GetTypeId()));
        NS_TEST_EXPECT_MSG_EQ(other->GetBackend()->GetInstanceTypeId(),
                              StabilizerBackend::GetTypeId(),
                              "the BackendType attribute chooses the backend");

        Ptr<QuantumPhyEntity> qphyent = CreateObject<QuantumPhyEntity>();
        const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;

        // Density matrices are stored row by row.
        qphyent->GenerateQubitsPure(simulator, TEST_STATE, {"psi"});
        NS_TEST_EXPECT_MSG_LT(
            Distance(qphyent->PeekDensityMatrix(simulator, {"psi"}), DensityMatrix(TEST_STATE)),
            TOLERANCE,
            "a peek returns the prepared state");

        // H then CNOT make a Bell pair; CNOT takes {target, control}.
        qphyent->GenerateQubitsPure(simulator, QuantumState::KET_0, {"a"});
        qphyent->GenerateQubitsPure(simulator, QuantumState::KET_0, {"b"});
        qphyent->ApplyGate(simulator, QuantumGate::HADAMARD, {}, {"a"});
        qphyent->ApplyGate(simulator, QuantumGate::CNOT, {}, {"b", "a"});
        NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->CalculateFidelity({"a", "b"}),
                                  1.0,
                                  TOLERANCE,
                                  "H and CNOT make a Bell pair");
        NS_TEST_EXPECT_MSG_LT(Distance(qphyent->PeekDensityMatrix(simulator, {"a"}),
                                       {{0.5, 0}, {0, 0}, {0, 0}, {0.5, 0}}),
                              TOLERANCE,
                              "half of a Bell pair is maximally mixed");

        // Contracting the network must not change the state, whatever the
        // contraction order: the order of this module, the order of creation
        // and an order of ExaTN. Each contraction leaves one tensor, so a gate
        // that cancels itself is applied in between to grow the network again.
        for (const std::string optimizer : {"auto", "ascend", "greed"})
        {
            qphyent->ApplyGate(simulator, QuantumGate::HADAMARD, {}, {"psi"});
            qphyent->ApplyGate(simulator, QuantumGate::HADAMARD, {}, {"psi"});
            Ptr<TensorNetworkBackend> backend =
                DynamicCast<TensorNetworkBackend>(qphyent->GetBackend());
            backend->Contract(optimizer);
            NS_TEST_EXPECT_MSG_EQ(backend->GetNTensors(), 1, "a contraction leaves one tensor");
            NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->CalculateFidelity({"a", "b"}),
                                      1.0,
                                      TOLERANCE,
                                      "contraction with " << optimizer << " preserves the state");
            NS_TEST_EXPECT_MSG_LT(
                Distance(qphyent->PeekDensityMatrix(simulator, {"psi"}), DensityMatrix(TEST_STATE)),
                TOLERANCE,
                "contraction with " << optimizer << " preserves the other qubits");
        }

        // Measuring one half of a Bell pair fixes the other half.
        const QuantumMeasurement first = qphyent->Measure(simulator, "a");
        NS_TEST_EXPECT_MSG_EQ_TOL(first.distribution[0], 0.5, TOLERANCE, "a fair outcome");
        const QuantumMeasurement second = qphyent->Measure(simulator, "b");
        NS_TEST_EXPECT_MSG_EQ(second.outcome, first.outcome, "the outcomes are correlated");
        NS_TEST_EXPECT_MSG_EQ_TOL(second.distribution[first.outcome],
                                  1.0,
                                  TOLERANCE,
                                  "the second outcome is certain");

        // Post-selection conditions without sampling.
        qphyent->GenerateQubitsPure(simulator, QuantumState::BELL, {"c", "d"});
        NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->PostSelect(simulator, "c", 1),
                                  0.5,
                                  TOLERANCE,
                                  "probability of the selected outcome");
        NS_TEST_EXPECT_MSG_LT(Distance(qphyent->PeekDensityMatrix(simulator, {"d"}),
                                       DensityMatrix(QuantumState::KET_1)),
                              TOLERANCE,
                              "post-selection projects the partner");

        // Tracing a qubit out removes it.
        const std::size_t nQubits = qphyent->GetBackend()->GetNQubits();
        qphyent->PartialTrace({"c"});
        NS_TEST_EXPECT_MSG_EQ(qphyent->GetBackend()->GetNQubits(),
                              nQubits - 1,
                              "the backend counts one qubit less");
        NS_TEST_EXPECT_MSG_EQ(qphyent->IsValid({"c"}), false, "a traced qubit is gone");
        NS_TEST_EXPECT_MSG_EQ(qphyent->IsOwner(simulator, {"c"}),
                              false,
                              "nobody owns a traced qubit");
        NS_TEST_EXPECT_MSG_EQ(qphyent->IsValid({"d"}), true, "the other qubits stay");

        // An ancilla gets a name of its own.
        const std::string ancilla = qphyent->AllocAncillaQubit();
        NS_TEST_EXPECT_MSG_NE(ancilla, qphyent->AllocAncillaQubit(), "ancilla names differ");
        qphyent->GenerateQubitsPure(simulator, QuantumState::KET_0, {ancilla});
        NS_TEST_EXPECT_MSG_EQ(qphyent->IsValid({ancilla}), true, "an ancilla is a qubit");

        // Mixed states and quantum operations.
        qphyent->GenerateQubitsMixed(simulator, MakeWernerState(0.8), {"e", "f"});
        NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->CalculateFidelity({"e", "f"}),
                                  0.8,
                                  TOLERANCE,
                                  "a Werner state keeps its fidelity");
        qphyent->GenerateQubitsPure(simulator, QuantumState::BELL, {"g", "h"});
        Ptr<DepolarizingErrorModel> depolar =
            CreateObjectWithAttributes<DepolarizingErrorModel>("Fidelity", DoubleValue(0.9));
        NS_TEST_EXPECT_MSG_EQ(depolar->GetFidelity(),
                              0.9,
                              "the model has the fidelity it was given");
        NS_TEST_EXPECT_MSG_EQ(depolar->GetOperation(Time(0)).GetName(1),
                              QuantumGate::PAULI_X,
                              "the operation names its Kraus operators");
        qphyent->ApplyOperation(depolar->GetOperation(Time(0)), {"h"});
        NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->CalculateFidelity({"g", "h"}),
                                  0.9,
                                  TOLERANCE,
                                  "depolarizing half of a Bell pair gives that fidelity");

        Simulator::Destroy();
    }
};

/**
 * @ingroup quantum-tests
 * Test that memory noise and gate noise are applied when and where they should.
 */
class QuantumNoiseTestCase : public TestCase
{
  public:
    QuantumNoiseTestCase()
        : TestCase("Memory noise and gate noise")
    {
    }

  private:
    /**
     * Read the coherence left in a qubit prepared in (|0> + |1>) / sqrt(2).
     *
     * @param qphyent The quantum physical entity.
     * @param qubit Name of the qubit.
     * @return Twice the off-diagonal entry of the density matrix: 1 without noise.
     */
    static double Coherence(Ptr<QuantumPhyEntity> qphyent, const std::string& qubit)
    {
        return 2 * qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {qubit})[1].real();
    }

    /**
     * Check the memory noise around a measurement. The measured qubit has
     * waited, so it gets its noise before it is measured. The other qubits
     * get theirs when they are next used or read.
     */
    void CheckMeasurement()
    {
        TestNetwork network(2, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const QuantumTensorData plus{{M_SQRT1_2, 0}, {M_SQRT1_2, 0}};
        // A memory that flips a waiting qubit shows in the outcome of a measurement.
        qphyent->GetQuantumNode("Owner0")->SetAttribute(
            "MemoryErrorModel",
            PointerValue(CreateObject<TimeBitFlipErrorModel>(Seconds(1))));
        qphyent->GetQuantumNode("Owner1")->SetMemoryDephasing(Seconds(2));

        std::vector<double> distribution;
        Simulator::Schedule(Seconds(0), [=]() {
            qphyent->GenerateQubitsPure("Owner0", QuantumState::KET_0, {"measured"});
            qphyent->GenerateQubitsPure("Owner1", plus, {"waiting"});
        });
        Simulator::Schedule(Seconds(0.5), [&]() {
            distribution = qphyent->Measure("Owner0", "measured").distribution;
        });
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ_TOL(
            distribution[1],
            (1 - std::exp(-0.5 / 1.0)) / 2,
            TOLERANCE,
            "the measured qubit gets its memory noise before the measurement");
        NS_TEST_EXPECT_MSG_EQ_TOL(Coherence(qphyent, "waiting"),
                                  std::exp(-1.0 / 2.0),
                                  TOLERANCE,
                                  "a qubit that only waited has its memory noise when it is read");
        Simulator::Destroy();
    }

    /**
     * Check that looking at a qubit does not change it. The memory noise of a
     * qubit is brought up to date whenever the qubit is used or read, so the
     * state at a given time must not depend on how often that happened
     * before, nor on an operation or a change of model in between.
     */
    void CheckReading()
    {
        TestNetwork network(2, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;
        const QuantumTensorData plus{{M_SQRT1_2, 0}, {M_SQRT1_2, 0}};
        // Owner0 flips the qubits in its memory, Owner1 dephases them.
        qphyent->GetQuantumNode("Owner0")->SetAttribute(
            "MemoryErrorModel",
            PointerValue(CreateObject<TimeBitFlipErrorModel>(Seconds(1))));
        qphyent->GetQuantumNode("Owner1")->SetMemoryDephasing(Seconds(2));

        Simulator::Schedule(Seconds(0), [=]() {
            for (const std::string qubit : {"flipWatched", "flipAlone"})
            {
                qphyent->GenerateQubitsPure("Owner0", QuantumState::KET_0, {qubit});
            }
            for (const std::string qubit : {"phaseWatched", "phaseAlone", "operated", "moved"})
            {
                qphyent->GenerateQubitsPure("Owner1", plus, {qubit});
            }
        });
        for (const double time : {0.1, 0.2, 0.3})
        {
            Simulator::Schedule(Seconds(time), [=]() {
                qphyent->PeekDensityMatrix(simulator, {"flipWatched"});
                qphyent->PeekDensityMatrix(simulator, {"phaseWatched"});
            });
        }
        Simulator::Schedule(Seconds(0.25), [=]() {
            // An operation that changes nothing, on a qubit that has waited.
            Ptr<DepolarizingErrorModel> none =
                CreateObjectWithAttributes<DepolarizingErrorModel>("Fidelity", DoubleValue(1.0));
            qphyent->ApplyOperation(none->GetOperation(Time(0)), {"operated"});
            // From now on this qubit is in a better place of the memory.
            qphyent->SetErrorModel(
                CreateObjectWithAttributes<TimeDephasingErrorModel>("CoherenceTime",
                                                                    TimeValue(Seconds(8))),
                "moved");
        });
        Simulator::Stop(Seconds(0.5));
        Simulator::Run();

        const double flipped = (1 - std::exp(-0.5 / 1.0)) / 2;
        NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->PeekDensityMatrix(simulator, {"flipAlone"})[3].real(),
                                  flipped,
                                  TOLERANCE,
                                  "a flipping memory acts for the time waited");
        NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->PeekDensityMatrix(simulator, {"flipWatched"})[3].real(),
                                  flipped,
                                  TOLERANCE,
                                  "reading a qubit three times on the way changes nothing");
        NS_TEST_EXPECT_MSG_EQ_TOL(Coherence(qphyent, "phaseAlone"),
                                  std::exp(-0.5 / 2.0),
                                  TOLERANCE,
                                  "a dephasing memory acts for the time waited");
        NS_TEST_EXPECT_MSG_EQ_TOL(Coherence(qphyent, "phaseWatched"),
                                  std::exp(-0.5 / 2.0),
                                  TOLERANCE,
                                  "reading a qubit three times on the way changes nothing");
        NS_TEST_EXPECT_MSG_EQ_TOL(Coherence(qphyent, "operated"),
                                  std::exp(-0.5 / 2.0),
                                  TOLERANCE,
                                  "an operation keeps the memory noise of the time before it");
        NS_TEST_EXPECT_MSG_EQ_TOL(Coherence(qphyent, "moved"),
                                  std::exp(-0.25 / 2.0) * std::exp(-0.25 / 8.0),
                                  TOLERANCE,
                                  "a new model counts from the moment it is set");
        Simulator::Destroy();
    }

    void DoRun() override
    {
        CheckMeasurement();
        CheckReading();

        TestNetwork network(2, TestNetwork::Noise::DEFAULT);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;
        const QuantumTensorData plus{{M_SQRT1_2, 0}, {M_SQRT1_2, 0}};
        // Owner1 has a memory of its own; Owner0 uses the default one.
        qphyent->GetQuantumNode("Owner1")->SetMemoryDephasing(Seconds(4));
        qphyent->GetQuantumNode("Owner1")->SetGateDephasing(QuantumGate::IDENTITY, MilliSeconds(1));

        Simulator::Schedule(Seconds(0), [=]() {
            qphyent->GenerateQubitsPure("Owner0", plus, {"q0"});
            qphyent->GenerateQubitsPure("Owner1", plus, {"q1"});
            qphyent->GenerateQubitsPure("Owner1", plus, {"q2"});
        });
        Simulator::Schedule(Seconds(0.5), [=]() {
            // A noiseless gate brings the memory noise up to date.
            qphyent->ApplyGate(simulator, QuantumGate::IDENTITY, {}, {"q0"});
            qphyent->ApplyGate(simulator, QuantumGate::IDENTITY, {}, {"q1"});
            // A gate of a node adds gate noise on top.
            qphyent->ApplyGate("Owner1", QuantumGate::IDENTITY, {}, {"q2"});
        });
        Simulator::Run();

        // Default TimeDephasingErrorModel: coherence time 1 s. Default gate duration: 200 us.
        NS_TEST_EXPECT_MSG_EQ_TOL(Coherence(qphyent, "q0"),
                                  std::exp(-0.5 / 1.0),
                                  TOLERANCE,
                                  "default memory noise");
        NS_TEST_EXPECT_MSG_EQ_TOL(Coherence(qphyent, "q1"),
                                  std::exp(-0.5 / 4.0),
                                  TOLERANCE,
                                  "memory noise of the owner");
        NS_TEST_EXPECT_MSG_EQ_TOL(Coherence(qphyent, "q2"),
                                  std::exp(-0.5 / 4.0) * std::exp(-200e-6 / 1e-3),
                                  TOLERANCE,
                                  "gate noise follows memory noise");
        Simulator::Destroy();
    }
};

/**
 * @ingroup quantum-tests
 * Test that nodes without a classical network can still hold and operate on
 * qubits.
 */
class QuantumOnlyNetworkTestCase : public TestCase
{
  public:
    QuantumOnlyNetworkTestCase()
        : TestCase("Quantum stack without a classical network")
    {
    }

  private:
    void DoRun() override
    {
        NodeContainer nodes;
        nodes.Create(2);
        // The quantum channel is installed before the quantum stack: the Bell
        // pair service must find the devices that the nodes have already.
        QuantumChannelHelper().Install(nodes.Get(0), nodes.Get(1));
        QuantumNetStackHelper stack;
        Ptr<QuantumPhyEntity> qphyent = stack.Install(nodes, {"Alice", "Bob"});
        uint32_t nPairs = 0;
        nodes.Get(1)->GetObject<DistributeEprProtocol>()->TraceConnectWithoutContext(
            "EprReceived",
            Callback<void, const std::string&, const std::string&, const std::string&>(
                [&](const std::string&, const std::string&, const std::string&) { ++nPairs; }));
        Simulator::Schedule(Seconds(0),
                            &DistributeEprProtocol::DistributeEpr,
                            nodes.Get(0)->GetObject<DistributeEprProtocol>(),
                            "Bob",
                            std::pair<std::string, std::string>{"x", "y"});
        NS_TEST_EXPECT_MSG_EQ(qphyent->GetQuantumNode("Alice")->HasAddress(),
                              false,
                              "a node without a network stack has no address");
        NS_TEST_EXPECT_MSG_EQ((qphyent->GetOwners() == std::vector<std::string>{"Alice", "Bob"}),
                              true,
                              "the entity lists its owners in order");
        // An address can be given by hand.
        qphyent->GetQuantumNode("Bob")->SetAddress(Ipv4Address("10.9.9.9"));
        NS_TEST_EXPECT_MSG_EQ(qphyent->GetQuantumNode("Bob")->GetAddress(),
                              Address(Ipv4Address("10.9.9.9").ConvertTo()),
                              "a node uses the address it was given");

        // The constructor values can be read back as attributes.
        StringValue owner;
        qphyent->GetQuantumNode("Alice")->GetAttribute("Owner", owner);
        NS_TEST_EXPECT_MSG_EQ(owner.Get(), "Alice", "the Owner attribute is the constructor value");

        Simulator::Schedule(Seconds(0), [=]() {
            qphyent->GenerateQubitsPure("Alice", QuantumState::BELL, {"a", "b"});
        });
        Simulator::Schedule(Seconds(0.5), [=]() {
            qphyent->ApplyGate("Alice", QuantumGate::IDENTITY, {}, {"a"});
        });
        // An application that sends no message needs no classical network.
        bool ran = false;
        Ptr<WaitingApplication> waiter = CreateObject<WaitingApplication>();
        nodes.Get(0)->AddApplication(waiter);
        waiter->Wait("Alice", {"a", "b"}, [&]() { ran = true; });
        Simulator::Run();
        NS_TEST_EXPECT_MSG_EQ(ran, true, "an application runs without a classical network");
        NS_TEST_EXPECT_MSG_EQ(nPairs,
                              1,
                              "the Bell pair service hears a device that was there before it");
        // Both qubits have dephased for 0.5 s with the default coherence time
        // of 1 s when the pair is read, and one had the default gate noise of
        // 200 us.
        const double coherence = std::exp(-0.5) * std::exp(-0.5) * std::exp(-200e-6);
        NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->CalculateFidelity({"a", "b"}),
                                  (1 + coherence) / 2,
                                  TOLERANCE,
                                  "local operations work without a classical network");
        Simulator::Destroy();
    }
};

/**
 * @ingroup quantum-tests
 * Test teleportation: the sampled protocol, and the two exact variants
 * against it.
 */
class TeleportationTestCase : public TestCase
{
  public:
    /// The implementation of teleportation to run.
    enum class Variant
    {
        SAMPLED,     //!< TeleportationSourceApplication and TeleportationDestinationApplication
        ADAPT,       //!< TeleportationAdaptedApplication
        ADAPT_CHAIN, //!< TeleportationChainAdaptedApplication on both nodes
    };

    TeleportationTestCase()
        : TestCase("Teleportation, sampled and exact")
    {
    }

  private:
    /// The scenarios are run on the cuTensorNet backend as well.
    friend class CuTensorNetBackendTestCase;

    /**
     * Teleport the test state from Owner0 to Owner1.
     *
     * @param variant The implementation to use.
     * @param noise The noise of the network.
     * @param backend TypeId name of the backend.
     * @param state The state to teleport.
     * @return The density matrix of the teleported qubit.
     */
    static QuantumTensorData Teleport(Variant variant,
                                      TestNetwork::Noise noise,
                                      const std::string& backend = TENSOR_NETWORK,
                                      const QuantumTensorData& state = TEST_STATE)
    {
        TestNetwork network(2, noise, backend);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        network.Link(0, 1);
        const std::string alice = network.owners[0];
        const std::string bob = network.owners[1];
        Ptr<Qubit> input = CreateObject<Qubit>(state, "A0");
        const PairValue<StringValue, StringValue> aliceQubits({"A0", "A1"});

        switch (variant)
        {
        case Variant::SAMPLED: {
            TeleportationSourceHelper srcHelper(qphyent, alice, bob);
            srcHelper.SetAttribute("Qubits", aliceQubits);
            srcHelper.SetAttribute("Qubit", StringValue("B0"));
            srcHelper.SetAttribute("Input", PointerValue(input));
            srcHelper.Install();
            TeleportationDestinationHelper dstHelper(qphyent, alice, bob);
            dstHelper.SetAttribute("Qubit", StringValue("B0"));
            dstHelper.Install();
            break;
        }
        case Variant::ADAPT: {
            TeleportationAdaptedHelper helper(qphyent, alice, bob);
            helper.SetAttribute("Qubits", aliceQubits);
            helper.SetAttribute("Qubit", StringValue("B0"));
            helper.SetAttribute("Input", PointerValue(input));
            helper.SetAttribute("LastOwner", StringValue("Owner1"));
            helper.Install();
            break;
        }
        case Variant::ADAPT_CHAIN: {
            TeleportationChainAdaptedHelper firstHelper(qphyent, alice, bob);
            firstHelper.SetAttribute("Epr", PairValue<StringValue, StringValue>({"A1", "B0"}));
            firstHelper.SetAttribute("Input", PointerValue(input));
            // Same message size as the sampled protocol, hence the same timing.
            firstHelper.SetAttribute("PacketSize", UintegerValue(1024));
            firstHelper.Install();
            TeleportationChainAdaptedHelper lastHelper(qphyent, bob);
            lastHelper.Install();
            break;
        }
        }

        Simulator::Stop(Seconds(1));
        Simulator::Run();
        QuantumTensorData output =
            qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"B0"});
        Simulator::Destroy();
        return output;
    }

    /**
     * Check that the helpers turn owner names into socket addresses: the
     * source must send to the address on which the destination receives.
     */
    void CheckAddresses()
    {
        TestNetwork network(2, TestNetwork::Noise::NONE);
        ApplicationContainer srcApp =
            TeleportationSourceHelper(network.qphyent, "Owner0", "Owner1").Install();
        ApplicationContainer dstApp =
            TeleportationDestinationHelper(network.qphyent, "Owner0", "Owner1").Install();

        AddressValue remote;
        AddressValue local;
        srcApp.Get(0)->GetAttribute("Remote", remote);
        dstApp.Get(0)->GetAttribute("Local", local);
        NS_TEST_EXPECT_MSG_EQ(InetSocketAddress::IsMatchingType(remote.Get()),
                              true,
                              "Remote is an IP address with a port");
        NS_TEST_EXPECT_MSG_EQ(remote.Get(),
                              local.Get(),
                              "the source sends to the address of the destination");
        Simulator::Destroy();
    }

    /**
     * Count a packet; sink of the Tx and Rx trace sources.
     *
     * @param count The counter.
     * @param packet The packet.
     */
    static void CountPacket(uint32_t* count, Ptr<const Packet> packet)
    {
        ++*count;
    }

    /**
     * Count the end of a protocol; sink of the Finished trace source.
     *
     * @param count The counter.
     * @param app The application.
     */
    static void CountFinished(uint32_t* count, Ptr<const QuantumApplication> app)
    {
        ++*count;
    }

    /**
     * Run the sampled teleportation and count the classical messages and the
     * ends of the protocol.
     *
     * @param stop When to stop the source application; zero for never.
     * @param [out] nSent Number of messages the source sent.
     * @param [out] nReceived Number of messages the destination received.
     * @param [out] nFinished Number of times the destination finished.
     */
    static void CountMessages(Time stop, uint32_t& nSent, uint32_t& nReceived, uint32_t& nFinished)
    {
        TestNetwork network(2, TestNetwork::Noise::NONE);
        network.Link(0, 1);
        TeleportationSourceHelper srcHelper(network.qphyent, "Owner0", "Owner1");
        srcHelper.SetAttribute("Qubits", PairValue<StringValue, StringValue>({"A0", "A1"}));
        srcHelper.SetAttribute("Qubit", StringValue("B0"));
        srcHelper.SetAttribute("Input", PointerValue(CreateObject<Qubit>(TEST_STATE, "A0")));
        ApplicationContainer srcApp = srcHelper.Install();
        TeleportationDestinationHelper dstHelper(network.qphyent, "Owner0", "Owner1");
        dstHelper.SetAttribute("Qubit", StringValue("B0"));
        ApplicationContainer dstApp = dstHelper.Install();
        if (stop.IsStrictlyPositive())
        {
            srcApp.Stop(stop);
        }
        nSent = 0;
        nReceived = 0;
        nFinished = 0;
        srcApp.Get(0)->TraceConnectWithoutContext("Tx", MakeBoundCallback(&CountPacket, &nSent));
        dstApp.Get(0)->TraceConnectWithoutContext("Rx",
                                                  MakeBoundCallback(&CountPacket, &nReceived));
        dstApp.Get(0)->TraceConnectWithoutContext("Finished",
                                                  MakeBoundCallback(&CountFinished, &nFinished));
        Simulator::Stop(Seconds(1));
        Simulator::Run();
        Simulator::Destroy();
    }

    /**
     * Check a chain of sampled teleportations in which each hop waits for the
     * hop before it. A node can only teleport the qubit onward once it has
     * it and has corrected it. The destination of a hop holds the qubit until
     * then, and the source of the next hop, on the same node, waits for it.
     * The first two hops start at time zero and Alice measures as soon as
     * she can: without the hold, a node would measure a qubit that is not
     * corrected yet. The last hop starts long after the hop before it has
     * finished, and must then measure at its own start time.
     */
    void CheckChain()
    {
        const uint32_t nNodes = 4;
        TestNetwork network(nNodes, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const Time lastStart = MilliSeconds(500);
        uint32_t nFinished = 0;
        // When the source of each hop sent its outcomes, that is, measured,
        // and when the destination of each hop had corrected.
        std::vector<Time> measured(nNodes - 1, Time::Max());
        std::vector<Time> corrected(nNodes - 1, Time::Max());
        Ptr<Application> previous;
        Ptr<QuantumApplication> firstSource;
        for (uint32_t hop = 0; hop + 1 < nNodes; ++hop)
        {
            network.Link(hop, hop + 1);
            const std::string src = network.owners[hop];
            const std::string dst = network.owners[hop + 1];
            const std::string qubit = "Q" + std::to_string(hop);
            const std::string next = "Q" + std::to_string(hop + 1);
            TeleportationSourceHelper srcHelper(qphyent, src, dst);
            srcHelper.SetAttribute(
                "Qubits",
                PairValue<StringValue, StringValue>({qubit, "A" + std::to_string(hop)}));
            srcHelper.SetAttribute("Qubit", StringValue(next));
            srcHelper.SetAttribute("LocalOperationDelay", TimeValue(Time(0)));
            if (hop == 0)
            {
                srcHelper.SetAttribute("Input",
                                       PointerValue(CreateObject<Qubit>(TEST_STATE, qubit)));
            }
            ApplicationContainer srcApp = srcHelper.Install();
            if (hop == 0)
            {
                firstSource = DynamicCast<QuantumApplication>(srcApp.Get(0));
            }
            if (hop + 2 == nNodes)
            {
                srcApp.Start(lastStart);
            }
            srcApp.Get(0)->TraceConnectWithoutContext(
                "Tx",
                Callback<void, Ptr<const Packet>>(
                    [&measured, hop](Ptr<const Packet>) { measured[hop] = Simulator::Now(); }));
            TeleportationDestinationHelper dstHelper(qphyent, src, dst);
            dstHelper.SetAttribute("Qubit", StringValue(next));
            previous = dstHelper.Install().Get(0);
            previous->TraceConnectWithoutContext("Finished",
                                                 MakeBoundCallback(&CountFinished, &nFinished));
            previous->TraceConnectWithoutContext(
                "Finished",
                Callback<void, Ptr<const QuantumApplication>>(
                    [&corrected, hop](Ptr<const QuantumApplication>) {
                        corrected[hop] = Simulator::Now();
                    }));
        }
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ(nFinished, nNodes - 1, "every hop of the chain finishes");
        // The final state alone does not show a hop that measured too early:
        // by chance the corrections that were skipped can cancel.
        for (uint32_t hop = 1; hop + 1 < nNodes; ++hop)
        {
            NS_TEST_EXPECT_MSG_GT_OR_EQ(measured[hop],
                                        corrected[hop - 1],
                                        "hop " << hop << " measures the qubit only after hop "
                                               << hop - 1 << " has corrected it");
        }
        NS_TEST_EXPECT_MSG_EQ(measured[nNodes - 2],
                              lastStart,
                              "a hop that starts after the hop before it has finished does "
                              "not wait");
        NS_TEST_EXPECT_MSG_EQ(DynamicCast<QuantumApplication>(previous)->IsFinished(),
                              true,
                              "an application says that it has finished");
        NS_TEST_EXPECT_MSG_EQ(firstSource->IsFinished(),
                              true,
                              "the sending side of a hop finishes when it has sent its outcomes");
        NS_TEST_EXPECT_MSG_LT(
            Distance(qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"Q3"}),
                     DensityMatrix(TEST_STATE)),
            TOLERANCE,
            "a chain whose hops wait for one another delivers the state");
        Simulator::Destroy();
    }

    /**
     * Check the exact chain of teleportations over four nodes. The two nodes
     * in the middle must fold the flags of the node before them into their
     * own flags, or the last node corrects with the flags of one hop only.
     */
    void CheckAdaptedChain()
    {
        const uint32_t nNodes = 4;
        TestNetwork network(nNodes, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        Ptr<QuantumApplication> firstNode;
        for (uint32_t i = 0; i + 1 < nNodes; ++i)
        {
            network.Link(i, i + 1);
            TeleportationChainAdaptedHelper helper(qphyent,
                                                   network.owners[i],
                                                   network.owners[i + 1]);
            helper.SetAttribute("Epr",
                                PairValue<StringValue, StringValue>(
                                    {"A" + std::to_string(i), "Q" + std::to_string(i + 1)}));
            if (i == 0)
            {
                helper.SetAttribute("Input", PointerValue(CreateObject<Qubit>(TEST_STATE, "Q0")));
            }
            ApplicationContainer app = helper.Install();
            if (i == 0)
            {
                firstNode = DynamicCast<QuantumApplication>(app.Get(0));
            }
        }
        uint32_t nFinished = 0;
        TeleportationChainAdaptedHelper lastHelper(qphyent, network.owners.back());
        lastHelper.Install().Get(0)->TraceConnectWithoutContext(
            "Finished",
            MakeBoundCallback(&CountFinished, &nFinished));
        // A node in the middle learns the name of its qubit from the message of
        // the node before it, after 100 ms. The qubit arrives at the start.
        bool heldBeforeNamed = false;
        Simulator::Schedule(MilliSeconds(50), [&]() {
            heldBeforeNamed =
                qphyent->IsOwner("Owner1", {"Q1"}) && !qphyent->IsFree({"Q1"}, nullptr);
        });
        Simulator::Stop(Seconds(2));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ(heldBeforeNamed,
                              true,
                              "an application holds a qubit that was sent to it before it "
                              "knows the name of the qubit");
        NS_TEST_EXPECT_MSG_EQ(nFinished, 1, "the last node of the exact chain finishes");
        NS_TEST_EXPECT_MSG_EQ(firstNode->IsFinished(),
                              true,
                              "a node of the exact chain finishes when it has sent its message");
        NS_TEST_EXPECT_MSG_LT(
            Distance(qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"Q3"}),
                     DensityMatrix(TEST_STATE)),
            TOLERANCE,
            "the exact chain delivers the state over two nodes in the middle");
        Simulator::Destroy();
    }

    /**
     * Check that a qubit is in use from its first moment at a node, by the
     * application that it was sent to. The destination of the first of two
     * hops starts late: its qubit arrives long before, and the second hop is
     * ready to measure that qubit at once. The second hop must wait until
     * the qubit is corrected, as if the destination had started in time.
     */
    void CheckLateStart()
    {
        TestNetwork network(3, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const Time firstMeasures = MilliSeconds(400);
        Time corrected = Time::Max(); // When the first hop had corrected
        Time measured = Time::Max();  // When the second hop measured
        for (uint32_t hop = 0; hop < 2; ++hop)
        {
            network.Link(hop, hop + 1);
            const std::string index = std::to_string(hop);
            const std::string next = "Q" + std::to_string(hop + 1);
            TeleportationSourceHelper srcHelper(qphyent,
                                                network.owners[hop],
                                                network.owners[hop + 1]);
            srcHelper.SetAttribute("Qubits",
                                   PairValue<StringValue, StringValue>({"Q" + index, "A" + index}));
            srcHelper.SetAttribute("Qubit", StringValue(next));
            // The first hop measures late; the second one is ready at once.
            srcHelper.SetAttribute("LocalOperationDelay",
                                   TimeValue(hop == 0 ? firstMeasures : Time(0)));
            TeleportationDestinationHelper dstHelper(qphyent,
                                                     network.owners[hop],
                                                     network.owners[hop + 1]);
            dstHelper.SetAttribute("Qubit", StringValue(next));
            if (hop == 0)
            {
                srcHelper.SetAttribute("Input",
                                       PointerValue(CreateObject<Qubit>(TEST_STATE, "Q0")));
                srcHelper.Install();
                ApplicationContainer dstApp = dstHelper.Install();
                // Q1 arrives at the start; the outcomes arrive after 400 ms.
                dstApp.Start(MilliSeconds(300));
                dstApp.Get(0)->TraceConnectWithoutContext(
                    "Finished",
                    Callback<void, Ptr<const QuantumApplication>>(
                        [&corrected](Ptr<const QuantumApplication>) {
                            corrected = Simulator::Now();
                        }));
            }
            else
            {
                srcHelper.Install().Get(0)->TraceConnectWithoutContext(
                    "Tx",
                    Callback<void, Ptr<const Packet>>(
                        [&measured](Ptr<const Packet>) { measured = Simulator::Now(); }));
                dstHelper.Install();
            }
        }
        bool arrived = false;
        bool heldForLate = false;
        bool heldByMaker = false;
        Simulator::Schedule(MilliSeconds(100), [&]() {
            arrived = qphyent->IsOwner("Owner1", {"Q1"});
            heldForLate = !qphyent->IsFree({"Q1"}, nullptr);
            heldByMaker = !qphyent->IsFree({"Q0"}, nullptr) && !qphyent->IsFree({"A0"}, nullptr);
        });
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ(arrived, true, "the qubit arrives before its application starts");
        NS_TEST_EXPECT_MSG_EQ(heldForLate,
                              true,
                              "a qubit is in use by the application it was sent to, even "
                              "before that application has started");
        NS_TEST_EXPECT_MSG_EQ(heldByMaker,
                              true,
                              "a qubit is in use by the application that created it");
        NS_TEST_EXPECT_MSG_GT_OR_EQ(corrected,
                                    firstMeasures,
                                    "the first hop corrects when its outcomes have arrived");
        NS_TEST_EXPECT_MSG_GT_OR_EQ(measured,
                                    corrected,
                                    "the second hop measures the qubit only after the late "
                                    "application has corrected it");
        NS_TEST_EXPECT_MSG_LT(
            Distance(qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"Q2"}),
                     DensityMatrix(TEST_STATE)),
            TOLERANCE,
            "a chain whose first destination starts late delivers the state");
        Simulator::Destroy();
    }

    /**
     * Check that the first node of an exact chain takes the qubit that it is
     * to teleport when that qubit is the result of another protocol: a
     * sampled teleportation delivers the qubit to the node, and the exact
     * chain, which starts at the same time, must wait until it is corrected.
     */
    void CheckExactAfterSampled()
    {
        TestNetwork network(4, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const std::vector<std::string>& owners = network.owners;
        for (uint32_t i = 0; i + 1 < owners.size(); ++i)
        {
            network.Link(i, i + 1);
        }
        // The sampled teleportation from the first node to the second one.
        TeleportationSourceHelper srcHelper(qphyent, owners[0], owners[1]);
        srcHelper.SetAttribute("Qubits", PairValue<StringValue, StringValue>({"Q0", "A0"}));
        srcHelper.SetAttribute("Qubit", StringValue("Q1"));
        srcHelper.SetAttribute("Input", PointerValue(CreateObject<Qubit>(TEST_STATE, "Q0")));
        srcHelper.Install();
        TeleportationDestinationHelper dstHelper(qphyent, owners[0], owners[1]);
        dstHelper.SetAttribute("Qubit", StringValue("Q1"));
        dstHelper.Install();
        // The exact chain from the second node to the last one. Its input has
        // a name and no state: it is a qubit that the node gets.
        for (uint32_t i = 1; i + 1 < owners.size(); ++i)
        {
            TeleportationChainAdaptedHelper helper(qphyent, owners[i], owners[i + 1]);
            helper.SetAttribute("Epr",
                                PairValue<StringValue, StringValue>(
                                    {"A" + std::to_string(i), "Q" + std::to_string(i + 1)}));
            if (i == 1)
            {
                helper.SetAttribute("Input",
                                    PointerValue(CreateObject<Qubit>(QuantumTensorData{}, "Q1")));
            }
            helper.Install();
        }
        uint32_t nFinished = 0;
        TeleportationChainAdaptedHelper lastHelper(qphyent, owners.back());
        lastHelper.Install().Get(0)->TraceConnectWithoutContext(
            "Finished",
            MakeBoundCallback(&CountFinished, &nFinished));
        Simulator::Stop(Seconds(2));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ(nFinished, 1, "the exact chain behind a sampled hop finishes");
        NS_TEST_EXPECT_MSG_LT(
            Distance(qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"Q3"}),
                     DensityMatrix(TEST_STATE)),
            TOLERANCE,
            "an exact chain teleports the result of a sampled teleportation onward");
        Simulator::Destroy();
    }

    /**
     * Check two more cases of a qubit that a protocol holds. Two exact
     * teleportations in a row: the first one corrects the qubit of the node
     * in the middle on that node's behalf and holds it until then, so the
     * second one, which is ready long before, must wait. And a sampled chain
     * in which the destination of the first hop is stopped before its
     * outcomes arrive, once before its qubit has arrived and once while it
     * holds the qubit: the qubit will never be corrected, so the second hop
     * must never measure it.
     */
    void CheckHolds()
    {
        {
            TestNetwork network(3, TestNetwork::Noise::NONE);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            for (uint32_t hop = 0; hop < 2; ++hop)
            {
                // The qubit of the node in the middle arrives after 10 ms. The
                // first teleportation acts after 100 ms and corrects it then;
                // the second one is ready at once.
                network.Link(hop, hop + 1)
                    ->SetAttribute("Delay", TimeValue(MilliSeconds(hop == 0 ? 10 : 0)));
                const std::string index = std::to_string(hop);
                TeleportationAdaptedHelper helper(qphyent,
                                                  network.owners[hop],
                                                  network.owners[hop + 1]);
                helper.SetAttribute(
                    "Qubits",
                    PairValue<StringValue, StringValue>({"Q" + index, "A" + index}));
                helper.SetAttribute("Qubit", StringValue("Q" + std::to_string(hop + 1)));
                helper.SetAttribute("LocalOperationDelay",
                                    TimeValue(hop == 0 ? MilliSeconds(100) : Time(0)));
                helper.SetAttribute("LastOwner", StringValue(network.owners.back()));
                if (hop == 0)
                {
                    helper.SetAttribute("Input",
                                        PointerValue(CreateObject<Qubit>(TEST_STATE, "Q0")));
                }
                helper.Install();
            }
            Simulator::Stop(Seconds(1));
            Simulator::Run();
            NS_TEST_EXPECT_MSG_LT(
                Distance(qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"Q2"}),
                         DensityMatrix(TEST_STATE)),
                TOLERANCE,
                "the second exact teleportation waits for the qubit that the first one "
                "corrects");
            Simulator::Destroy();
        }
        for (const bool holdsWhenStopped : {false, true})
        {
            TestNetwork network(3, TestNetwork::Noise::NONE);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            network.Link(0, 1)->SetAttribute(
                "Delay",
                TimeValue(holdsWhenStopped ? Time(0) : MilliSeconds(200)));
            network.Link(1, 2);
            uint32_t nSent = 0;
            for (uint32_t hop = 0; hop < 2; ++hop)
            {
                const std::string index = std::to_string(hop);
                const std::string next = "Q" + std::to_string(hop + 1);
                TeleportationSourceHelper srcHelper(qphyent,
                                                    network.owners[hop],
                                                    network.owners[hop + 1]);
                srcHelper.SetAttribute(
                    "Qubits",
                    PairValue<StringValue, StringValue>({"Q" + index, "A" + index}));
                srcHelper.SetAttribute("Qubit", StringValue(next));
                TeleportationDestinationHelper dstHelper(qphyent,
                                                         network.owners[hop],
                                                         network.owners[hop + 1]);
                dstHelper.SetAttribute("Qubit", StringValue(next));
                if (hop == 0)
                {
                    srcHelper.SetAttribute("Input",
                                           PointerValue(CreateObject<Qubit>(TEST_STATE, "Q0")));
                    srcHelper.Install();
                    // The outcomes arrive after 100 ms; the qubit arrives at
                    // once or after 200 ms.
                    dstHelper.Install().Stop(MilliSeconds(holdsWhenStopped ? 50 : 150));
                }
                else
                {
                    srcHelper.Install().Get(0)->TraceConnectWithoutContext(
                        "Tx",
                        MakeBoundCallback(&CountPacket, &nSent));
                    dstHelper.Install();
                }
            }
            Simulator::Stop(Seconds(1));
            Simulator::Run();
            NS_TEST_EXPECT_MSG_EQ(qphyent->IsOwner("Owner1", {"Q1"}),
                                  true,
                                  "the qubit of the stopped hop arrives");
            NS_TEST_EXPECT_MSG_EQ(nSent,
                                  0,
                                  "the next hop does not measure a qubit that was never "
                                  "corrected");
            NS_TEST_EXPECT_MSG_EQ(qphyent->IsFree({"Q1"}, nullptr),
                                  false,
                                  "the qubit of a stopped protocol stays in use");
            Simulator::Destroy();
        }
    }

    void DoRun() override
    {
        CheckAddresses();
        CheckChain();
        CheckAdaptedChain();
        CheckHolds();
        CheckLateStart();
        CheckExactAfterSampled();

        // The source sends one message with its two outcomes. An application
        // that is stopped before that cancels the rest of its protocol.
        uint32_t nSent = 0;
        uint32_t nReceived = 0;
        uint32_t nFinished = 0;
        CountMessages(Time(0), nSent, nReceived, nFinished);
        NS_TEST_EXPECT_MSG_EQ(nSent, 1, "the source sends one message");
        NS_TEST_EXPECT_MSG_EQ(nReceived, 1, "the destination receives it");
        NS_TEST_EXPECT_MSG_EQ(nFinished, 1, "the destination finishes");
        CountMessages(MilliSeconds(1), nSent, nReceived, nFinished);
        NS_TEST_EXPECT_MSG_EQ(nSent, 0, "a stopped source sends nothing");
        NS_TEST_EXPECT_MSG_EQ(nFinished, 0, "and its protocol does not finish");

        const QuantumTensorData ideal = DensityMatrix(TEST_STATE);
        for (auto variant : {Variant::SAMPLED, Variant::ADAPT, Variant::ADAPT_CHAIN})
        {
            NS_TEST_EXPECT_MSG_LT(Distance(Teleport(variant, TestNetwork::Noise::NONE), ideal),
                                  TOLERANCE,
                                  "without noise, teleportation is perfect");
        }

        // All noise is Pauli noise, so the sampled protocol ends in the same
        // state whatever the outcomes, and the exact variants must find it.
        const QuantumTensorData sampled =
            Teleport(Variant::SAMPLED, TestNetwork::Noise::CHANNEL_ONLY);
        NS_TEST_EXPECT_MSG_GT(Distance(sampled, ideal), 1e-3, "channel noise degrades the state");
        NS_TEST_EXPECT_MSG_LT(
            Distance(Teleport(Variant::ADAPT, TestNetwork::Noise::CHANNEL_ONLY), sampled),
            TOLERANCE,
            "TeleportationAdaptedApplication agrees with sampling under channel noise");

        // With memory noise the timing matters. TeleportationChainAdaptedApplication keeps the
        // classical message, so it agrees under all noise.
        NS_TEST_EXPECT_MSG_LT(
            Distance(Teleport(Variant::ADAPT_CHAIN, TestNetwork::Noise::DEFAULT),
                     Teleport(Variant::SAMPLED, TestNetwork::Noise::DEFAULT)),
            TOLERANCE,
            "TeleportationChainAdaptedApplication agrees with sampling under all noise");

        // A stabilizer state, here (|0> + i |1>) / sqrt(2), can be teleported
        // on the stabilizer backend. All noise is Pauli noise, which that
        // backend applies exactly, so the two backends must agree.
        const double amplitude = std::sqrt(0.5);
        const QuantumTensorData plusI{{amplitude, 0.0}, {0.0, amplitude}};
        for (auto variant : {Variant::SAMPLED, Variant::ADAPT, Variant::ADAPT_CHAIN})
        {
            NS_TEST_EXPECT_MSG_LT(
                Distance(Teleport(variant, TestNetwork::Noise::DEFAULT, STABILIZER, plusI),
                         Teleport(variant, TestNetwork::Noise::DEFAULT, TENSOR_NETWORK, plusI)),
                TOLERANCE,
                "the stabilizer backend agrees with the tensor network backend");
        }
    }
};

/**
 * @ingroup quantum-tests
 * Test entanglement swapping along a chain against the closed formula, for
 * the sampled protocol and the two exact variants. Every gate of the three is
 * a Clifford gate, so the test runs on both backends.
 */
class EntanglementSwappingTestCase : public TestCase
{
  public:
    /**
     * Constructor.
     * @param backend TypeId name of the backend to test.
     */
    explicit EntanglementSwappingTestCase(const std::string& backend)
        : TestCase("Entanglement swapping, sampled and exact, on " + backend),
          m_backend(backend)
    {
    }

  private:
    std::string m_backend; //!< TypeId name of the backend

    /// Number of nodes of the chain.
    static constexpr uint32_t N_NODES{4};
    /// Fidelity of each Bell pair of the chain.
    static constexpr double EPR_FIDELITY{0.9};

    /**
     * Name the qubits of the chain.
     *
     * @param former Filled with the qubit that each node shares with the previous node.
     * @param latter Filled with the qubit that each node shares with the next node.
     */
    static void NameQubits(std::vector<std::string>& former, std::vector<std::string>& latter)
    {
        for (uint32_t i = 0; i < N_NODES; ++i)
        {
            former.push_back(i == 0 ? "" : "Former" + std::to_string(i));
            latter.push_back(i + 1 == N_NODES ? "" : "Latter" + std::to_string(i));
        }
    }

    /**
     * Schedule the distribution of the Bell pairs of the chain.
     *
     * @param network The network.
     * @param former The qubit that each node shares with the previous node.
     * @param latter The qubit that each node shares with the next node.
     * @param step Time between the distribution of one pair and the next.
     * @param to Socket address of the application of the last node that the
     *           qubit of that node is for; invalid if it is for no application.
     */
    static void DistributePairs(const TestNetwork& network,
                                const std::vector<std::string>& former,
                                const std::vector<std::string>& latter,
                                Time step = Time(0),
                                const Address& to = Address())
    {
        for (uint32_t i = 0; i + 1 < N_NODES; ++i)
        {
            network.Link(i, i + 1, EPR_FIDELITY);
            Ptr<DistributeEprProtocol> distributor =
                network.nodes.Get(i)->GetObject<DistributeEprProtocol>();
            const std::pair<std::string, std::string> pair{latter[i], former[i + 1]};
            if (i + 2 == N_NODES && !to.IsInvalid())
            {
                Simulator::Schedule(MilliSeconds(100) + i * step,
                                    &DistributeEprProtocol::DistributeEprTo,
                                    distributor,
                                    network.owners[i + 1],
                                    pair,
                                    to);
            }
            else
            {
                Simulator::Schedule(MilliSeconds(100) + i * step,
                                    &DistributeEprProtocol::DistributeEpr,
                                    distributor,
                                    network.owners[i + 1],
                                    pair);
            }
        }
    }

    void DoRun() override
    {
        const double expected = SwappedFidelity(EPR_FIDELITY, N_NODES - 1);
        std::vector<std::string> former;
        std::vector<std::string> latter;
        NameQubits(former, latter);
        const std::pair<std::string, std::string> finalPair{latter.front(), former.back()};

        {
            // Sampled: every repeater measures and reports to the last node.
            TestNetwork network(N_NODES, TestNetwork::Noise::CHANNEL_ONLY, m_backend);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            Ptr<QuantumNode> lastNode = qphyent->GetQuantumNode(network.owners.back());
            // The qubit of the last node is sent to the application there,
            // which corrects it at the end.
            DistributePairs(network,
                            former,
                            latter,
                            Time(0),
                            lastNode->GetServiceAddress(QuantumService::ENTANGLEMENT_SWAP));
            // The pairs are sent at 100 ms, and the first repeater reports at 200 ms.
            bool heldFromArrival = false;
            Simulator::Schedule(MilliSeconds(150), [&]() {
                heldFromArrival = qphyent->IsOwner(network.owners.back(), {former.back()}) &&
                                  !qphyent->IsFree({former.back()}, nullptr);
            });
            ApplicationContainer repeaters;
            for (uint32_t i = 1; i + 1 < N_NODES; ++i)
            {
                EntanglementSwapSourceHelper srcHelper(qphyent,
                                                       network.owners[i],
                                                       network.owners.back());
                srcHelper.SetAttribute("Qubits",
                                       PairValue<StringValue, StringValue>({former[i], latter[i]}));
                ApplicationContainer repeater = srcHelper.Install();
                repeater.Start(MilliSeconds(uint64_t{200} * i));
                repeaters.Add(repeater);
            }
            EntanglementSwapDestinationHelper dstHelper(qphyent, lastNode);
            dstHelper.SetAttribute("Qubit", StringValue(former.back()));
            dstHelper.SetAttribute("Count", UintegerValue(N_NODES - 2));
            dstHelper.Install();
            Simulator::Stop(Seconds(2));
            Simulator::Run();
            NS_TEST_EXPECT_MSG_EQ(heldFromArrival,
                                  true,
                                  "the application of the last node holds the qubit that a "
                                  "script sent to it, from its arrival on");
            NS_TEST_EXPECT_MSG_EQ(qphyent->IsFree({former.back()}, nullptr),
                                  true,
                                  "and frees it once it is corrected");
            NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->CalculateFidelity(finalPair),
                                      expected,
                                      TOLERANCE,
                                      "sampled swapping matches the closed formula");
            NS_TEST_EXPECT_MSG_EQ(DynamicCast<QuantumApplication>(repeaters.Get(0))->IsFinished(),
                                  true,
                                  "a repeater finishes when it has sent its outcomes");
            for (uint32_t i = 1; i + 1 < N_NODES; ++i)
            {
                NS_TEST_EXPECT_MSG_EQ(
                    qphyent->GetQuantumNode(network.owners[i])->GetQuantumMemory()->GetSize(),
                    0,
                    "a repeater discards the qubits it has measured");
            }
            Simulator::Destroy();
        }
        {
            // Exact, with the flags accumulated in two ancilla qubits.
            TestNetwork network(N_NODES, TestNetwork::Noise::CHANNEL_ONLY, m_backend);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            DistributePairs(network, former, latter);
            EntanglementSwapAdaptedHelper helper(qphyent);
            helper.SetAttribute("QubitsFormer", AttributeContainerValue<StringValue>(former));
            helper.SetAttribute("QubitsLatter", AttributeContainerValue<StringValue>(latter));
            ApplicationContainer apps =
                helper.Install(qphyent->GetQuantumNode(network.owners.back()));
            apps.Start(MilliSeconds(200));
            Simulator::Stop(Seconds(2));
            Simulator::Run();
            NS_TEST_EXPECT_MSG_EQ_TOL(
                qphyent->CalculateFidelity(finalPair),
                expected,
                TOLERANCE,
                "EntanglementSwapAdaptedApplication matches the closed formula");
            Simulator::Destroy();
        }
        {
            // The same when the pairs are distributed one after the other and
            // the application waits from the start. It must act when the last
            // qubit has arrived, not when the last pair is created: one half
            // of that pair is then about to leave.
            TestNetwork network(N_NODES, TestNetwork::Noise::CHANNEL_ONLY, m_backend);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            DistributePairs(network, former, latter, MilliSeconds(50));
            EntanglementSwapAdaptedHelper helper(qphyent);
            helper.SetAttribute("QubitsFormer", AttributeContainerValue<StringValue>(former));
            helper.SetAttribute("QubitsLatter", AttributeContainerValue<StringValue>(latter));
            helper.Install(qphyent->GetQuantumNode(network.owners.back()));
            Simulator::Stop(Seconds(2));
            Simulator::Run();
            NS_TEST_EXPECT_MSG_EQ_TOL(
                qphyent->CalculateFidelity(finalPair),
                expected,
                TOLERANCE,
                "EntanglementSwapAdaptedApplication waits for pairs that come one by one");
            Simulator::Destroy();
        }
        {
            // Exact, with the flags handed from node to node.
            TestNetwork network(N_NODES, TestNetwork::Noise::CHANNEL_ONLY, m_backend);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            EntanglementSwapAdaptedLocalHelper helper(qphyent);
            helper.SetAttribute("QubitsFormer", AttributeContainerValue<StringValue>(former));
            helper.SetAttribute("QubitsLatter", AttributeContainerValue<StringValue>(latter));
            helper.SetAttribute("EprFidelity", DoubleValue(EPR_FIDELITY));
            ApplicationContainer apps =
                helper.Install(qphyent->GetQuantumNode(network.owners.back()));
            Simulator::Stop(Seconds(2));
            Simulator::Run();
            NS_TEST_EXPECT_MSG_EQ_TOL(
                qphyent->CalculateFidelity(finalPair),
                expected,
                TOLERANCE,
                "EntanglementSwapAdaptedLocalApplication matches the closed formula");
            Simulator::Destroy();
        }
    }
};

/**
 * @ingroup quantum-tests
 * Test distillation against the closed formulas of one round: the sampled
 * protocol for one round, the sampled nested protocol and the exact variant,
 * and the exact variant on two levels.
 */
class DistillationTestCase : public TestCase
{
  public:
    DistillationTestCase()
        : TestCase("Distillation, sampled and exact")
    {
    }

  private:
    /// The scenarios are run on the cuTensorNet backend as well.
    friend class CuTensorNetBackendTestCase;

    /// Fidelity of each Bell pair before distillation.
    static constexpr double EPR_FIDELITY{0.9};

    /**
     * Name the qubits of the pairs.
     *
     * @param nPairs Number of pairs.
     * @param prefix Prefix of the names.
     * @return The names.
     */
    static std::vector<std::string> NameQubits(uint32_t nPairs, const std::string& prefix)
    {
        std::vector<std::string> names;
        names.reserve(nPairs);
        for (uint32_t i = 0; i < nPairs; ++i)
        {
            names.push_back(prefix + std::to_string(i));
        }
        return names;
    }

    /// The results that a simulation script reads from an exact distillation.
    struct ExactResult
    {
        uint32_t nFinished{0};         //!< How often the Finished trace fired
        double successProbability{-1}; //!< Probability that every round succeeds
        double fidelity{-1};           //!< Fidelity of the distilled pair, given success
    };

    /**
     * Read the results of an exact distillation; sink of the Finished trace.
     *
     * @param qphyent The quantum physical entity.
     * @param result Where to store the results.
     * @param app The application that finished.
     */
    static void ReadExactResult(Ptr<QuantumPhyEntity> qphyent,
                                ExactResult* result,
                                Ptr<const QuantumApplication> app)
    {
        ++result->nFinished;
        // The flag qubit is 1 if every round succeeded.
        result->successProbability = qphyent->PostSelect("Owner0", "Flag", 1);
        result->fidelity = qphyent->CalculateFidelity({"A0", "B0"});
    }

    /**
     * Run one round of the sampled protocol several times, each time with
     * random streams of its own, and check every run: both ends reach the
     * same verdict, and a pair that passed has the exact fidelity. Nothing
     * here depends on which verdict a random stream gives.
     *
     * @param nested Whether to run the nested applications on two pairs, or
     *               the applications for one round.
     * @param backend TypeId name of the backend.
     * @param nRuns Number of runs.
     * @param distilledFidelity Exact fidelity of the pair after a successful round.
     * @return The number of runs in which the round succeeded.
     */
    uint32_t CountSuccesses(bool nested,
                            const std::string& backend,
                            uint32_t nRuns,
                            double distilledFidelity)
    {
        uint32_t nSuccess = 0;
        for (uint32_t run = 0; run < nRuns; ++run)
        {
            TestNetwork network(2, TestNetwork::Noise::CHANNEL_ONLY, backend, 1 + 16 * run);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            network.Link(0, 1, EPR_FIDELITY);
            bool aliceDone = false;
            bool aliceWon = false;
            bool bobWon = false;
            if (nested)
            {
                DistillationNestedSourceHelper srcHelper(qphyent, "Owner0", "Owner1");
                srcHelper.SetAttribute("SrcQubits",
                                       AttributeContainerValue<StringValue>(NameQubits(2, "A")));
                srcHelper.SetAttribute("DstQubits",
                                       AttributeContainerValue<StringValue>(NameQubits(2, "B")));
                Ptr<DistillationNestedSourceApplication> alice =
                    DynamicCast<DistillationNestedSourceApplication>(srcHelper.Install().Get(0));
                DistillationNestedDestinationHelper dstHelper(qphyent, "Owner0", "Owner1");
                Ptr<DistillationNestedDestinationApplication> bob =
                    DynamicCast<DistillationNestedDestinationApplication>(
                        dstHelper.Install().Get(0));
                Simulator::Stop(Seconds(10));
                Simulator::Run();
                aliceDone = alice->GetNRoundsDone() == 1 && bob->GetNRoundsDone() == 1;
                aliceWon = alice->IsSuccessful();
                bobWon = bob->IsSuccessful();
            }
            else
            {
                DistillationSourceHelper srcHelper(qphyent, "Owner0", "Owner1");
                srcHelper.SetAttribute("EprGoal",
                                       PairValue<StringValue, StringValue>({"A0", "B0"}));
                srcHelper.SetAttribute("EprMeasured",
                                       PairValue<StringValue, StringValue>({"A1", "B1"}));
                Ptr<DistillationSourceApplication> alice =
                    DynamicCast<DistillationSourceApplication>(srcHelper.Install().Get(0));
                DistillationDestinationHelper dstHelper(qphyent, "Owner0", "Owner1");
                dstHelper.SetAttribute("Qubits", PairValue<StringValue, StringValue>({"B0", "B1"}));
                Ptr<DistillationDestinationApplication> bob =
                    DynamicCast<DistillationDestinationApplication>(dstHelper.Install().Get(0));
                Simulator::Stop(Seconds(10));
                Simulator::Run();
                aliceDone = alice->IsFinished() && bob->IsFinished();
                aliceWon = alice->IsSuccessful();
                bobWon = bob->IsSuccessful();
            }
            NS_TEST_EXPECT_MSG_EQ(aliceDone, true, "both ends finish the round, run " << run);
            NS_TEST_EXPECT_MSG_EQ(aliceWon, bobWon, "Alice and Bob agree, run " << run);
            if (aliceWon)
            {
                ++nSuccess;
                NS_TEST_EXPECT_MSG_EQ_TOL(qphyent->CalculateFidelity({"A0", "B0"}),
                                          distilledFidelity,
                                          TOLERANCE,
                                          "sampled fidelity after a successful round, run " << run);
            }
            Simulator::Destroy();
        }
        return nSuccess;
    }

    /**
     * Run the exact nested distillation.
     *
     * @param nPairs Number of pairs to start from.
     * @param backend TypeId name of the backend.
     * @return The results read when the application finished.
     */
    static ExactResult RunExact(uint32_t nPairs, const std::string& backend = TENSOR_NETWORK)
    {
        TestNetwork network(2, TestNetwork::Noise::CHANNEL_ONLY, backend);
        network.Link(0, 1, EPR_FIDELITY);
        DistillationNestedAdaptedHelper helper(network.qphyent, "Owner0", "Owner1");
        helper.SetAttribute("SrcQubits",
                            AttributeContainerValue<StringValue>(NameQubits(nPairs, "A")));
        helper.SetAttribute("DstQubits",
                            AttributeContainerValue<StringValue>(NameQubits(nPairs, "B")));
        helper.SetAttribute("FlagQubit", StringValue("Flag"));
        ApplicationContainer apps = helper.Install();
        DistillationNestedAdaptedHelper(network.qphyent, "Owner1").Install();
        ExactResult result;
        apps.Get(0)->TraceConnectWithoutContext(
            "Finished",
            MakeBoundCallback(&DistillationTestCase::ReadExactResult, network.qphyent, &result));
        Simulator::Stop(Seconds(10));
        Simulator::Run();
        Simulator::Destroy();
        return result;
    }

    /**
     * Check that the exact nested distillation follows the timetable of the
     * sampled one. With memory noise the result depends on when each step
     * happens, so the two protocols must finish at the same time, and every
     * sampled run in which all rounds succeed must end with the exact
     * fidelity. The messages of the two have the same size, hence the same
     * delay.
     */
    void CheckTimetable()
    {
        const uint32_t nPairs = 4;
        const TimeValue interval(MilliSeconds(50));
        const UintegerValue packetSize(256);
        const AttributeContainerValue<StringValue> srcQubits(NameQubits(nPairs, "A"));
        const AttributeContainerValue<StringValue> dstQubits(NameQubits(nPairs, "B"));
        using FinishedSink = Callback<void, Ptr<const QuantumApplication>>;

        Time exactFinished;
        double exactFidelity = -1;
        {
            TestNetwork network(2, TestNetwork::Noise::DEFAULT);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            network.Link(0, 1, EPR_FIDELITY);
            DistillationNestedAdaptedHelper helper(qphyent, "Owner0", "Owner1");
            helper.SetAttribute("SrcQubits", srcQubits);
            helper.SetAttribute("DstQubits", dstQubits);
            helper.SetAttribute("StepInterval", interval);
            helper.SetAttribute("PacketSize", packetSize);
            ApplicationContainer alice = helper.Install();
            DistillationNestedAdaptedHelper bobHelper(qphyent, "Owner1");
            bobHelper.SetAttribute("PacketSize", packetSize);
            Ptr<QuantumApplication> bob =
                DynamicCast<QuantumApplication>(bobHelper.Install().Get(0));
            // Bob learns the names of his qubits from Alice's announcement of
            // the first round, after 100 ms. The first qubit arrives at the start.
            bool heldBeforeNamed = false;
            Simulator::Schedule(MilliSeconds(25), [&]() {
                heldBeforeNamed =
                    qphyent->IsOwner("Owner1", {"B0"}) && !qphyent->IsFree({"B0"}, nullptr);
            });
            // The first of the three rounds is announced after 100 ms and the
            // second one after 250 ms.
            bool heldBetweenRounds = false;
            Simulator::Schedule(MilliSeconds(125),
                                [&]() { heldBetweenRounds = !qphyent->IsFree({"B0"}, nullptr); });
            alice.Get(0)->TraceConnectWithoutContext(
                "Finished",
                FinishedSink([&](Ptr<const QuantumApplication>) {
                    exactFinished = Simulator::Now();
                    qphyent->PostSelect("Owner0", "Flag", 1);
                    exactFidelity = qphyent->CalculateFidelity({"A0", "B0"});
                }));
            Simulator::Stop(Seconds(10));
            Simulator::Run();
            NS_TEST_EXPECT_MSG_EQ(heldBeforeNamed,
                                  true,
                                  "Bob's application holds a qubit that was sent to it before "
                                  "it knows the name of the qubit");
            NS_TEST_EXPECT_MSG_EQ(heldBetweenRounds,
                                  true,
                                  "Bob's side of the exact protocol is not over between two "
                                  "rounds");
            NS_TEST_EXPECT_MSG_EQ(bob->IsFinished(),
                                  true,
                                  "Bob's side of the exact protocol finishes with the last round");
            NS_TEST_EXPECT_MSG_EQ(qphyent->IsFree({"B0"}, nullptr),
                                  true,
                                  "and frees his qubit of the distilled pair");
            Simulator::Destroy();
        }
        NS_TEST_EXPECT_MSG_EQ(exactFinished.IsStrictlyPositive(),
                              true,
                              "the exact protocol finishes");

        uint32_t nSuccess = 0;
        for (uint32_t run = 0; run < 24; ++run)
        {
            TestNetwork network(2, TestNetwork::Noise::DEFAULT, TENSOR_NETWORK, 1 + 16 * run);
            Ptr<QuantumPhyEntity> qphyent = network.qphyent;
            network.Link(0, 1, EPR_FIDELITY);
            DistillationNestedSourceHelper srcHelper(qphyent, "Owner0", "Owner1");
            srcHelper.SetAttribute("SrcQubits", srcQubits);
            srcHelper.SetAttribute("DstQubits", dstQubits);
            srcHelper.SetAttribute("StepInterval", interval);
            srcHelper.SetAttribute("PacketSize", packetSize);
            Ptr<DistillationNestedSourceApplication> alice =
                DynamicCast<DistillationNestedSourceApplication>(srcHelper.Install().Get(0));
            DistillationNestedDestinationHelper dstHelper(qphyent, "Owner0", "Owner1");
            dstHelper.SetAttribute("PacketSize", packetSize);
            Ptr<QuantumApplication> bob =
                DynamicCast<QuantumApplication>(dstHelper.Install().Get(0));
            bool heldBetweenRounds = false;
            Simulator::Schedule(MilliSeconds(125),
                                [&]() { heldBetweenRounds = !qphyent->IsFree({"B0"}, nullptr); });
            Time finished;
            double fidelity = -1;
            alice->TraceConnectWithoutContext("Finished",
                                              FinishedSink([&](Ptr<const QuantumApplication>) {
                                                  finished = Simulator::Now();
                                                  fidelity =
                                                      qphyent->CalculateFidelity({"A0", "B0"});
                                              }));
            Simulator::Stop(Seconds(10));
            Simulator::Run();
            NS_TEST_EXPECT_MSG_EQ(heldBetweenRounds,
                                  true,
                                  "Bob's side of the sampled protocol is not over between two "
                                  "rounds, run "
                                      << run);
            NS_TEST_EXPECT_MSG_EQ(bob->IsFinished(),
                                  true,
                                  "Bob's side of the sampled protocol finishes with the last "
                                  "round, run "
                                      << run);
            NS_TEST_EXPECT_MSG_EQ(qphyent->IsFree({"B0"}, nullptr),
                                  true,
                                  "and frees his qubit of the pair that is left, run " << run);
            NS_TEST_EXPECT_MSG_EQ(finished,
                                  exactFinished,
                                  "the sampled and the exact protocol finish at the same time, "
                                  "run "
                                      << run);
            if (alice->IsSuccessful())
            {
                ++nSuccess;
                NS_TEST_EXPECT_MSG_EQ_TOL(fidelity,
                                          exactFidelity,
                                          TOLERANCE,
                                          "a successful sampled run ends with the exact "
                                          "fidelity, run "
                                              << run);
            }
            Simulator::Destroy();
        }
        // All three rounds succeed in more than half of the runs on average,
        // so 24 runs without one success do not happen.
        NS_TEST_EXPECT_MSG_GT(nSuccess, 0, "some sampled run succeeds");
    }

    void DoRun() override
    {
        CheckTimetable();

        // One round on two Werner pairs, then a second level on two such results.
        const double error = (1 - EPR_FIDELITY) / 3;
        const BellDiagonal werner{EPR_FIDELITY, error, error, error};
        double successProbability = 0;
        const BellDiagonal firstLevel = DistillRound(werner, successProbability);
        const double distilledFidelity = firstLevel.phiPlus;
        double secondProbability = 0;
        const BellDiagonal secondLevel = DistillRound(firstLevel, secondProbability);

        const ExactResult oneRound = RunExact(2);
        NS_TEST_EXPECT_MSG_EQ(oneRound.nFinished, 1, "the application finishes once");
        NS_TEST_EXPECT_MSG_EQ_TOL(oneRound.successProbability,
                                  successProbability,
                                  TOLERANCE,
                                  "exact success probability of one round");
        NS_TEST_EXPECT_MSG_EQ_TOL(oneRound.fidelity,
                                  distilledFidelity,
                                  TOLERANCE,
                                  "exact fidelity after one round");

        // Two levels are three rounds.
        // The rounds do not twirl, so the second level amplifies the phase
        // flips that the first level left; the simulation must reproduce that.
        const ExactResult twoLevels = RunExact(4);
        NS_TEST_EXPECT_MSG_EQ_TOL(twoLevels.successProbability,
                                  successProbability * successProbability * secondProbability,
                                  TOLERANCE,
                                  "exact success probability of two levels");
        NS_TEST_EXPECT_MSG_EQ_TOL(twoLevels.fidelity,
                                  secondLevel.phiPlus,
                                  TOLERANCE,
                                  "exact fidelity after two levels");

        // Sampled, with the applications for one round and with the nested
        // ones. The verdict of a run is random, so the round is repeated, and
        // every run is checked whatever its verdict. The sampled protocol
        // needs Clifford gates only, so it runs on both backends.
        for (const bool nested : {false, true})
        {
            CountSuccesses(nested, TENSOR_NETWORK, 16, distilledFidelity);
            // A round must succeed as often as its probability says. The
            // number of successes is binomial; five standard deviations are
            // allowed. The backend for stabilizer states is the fast one.
            const uint32_t nRuns = 128;
            const double sigma = std::sqrt(nRuns * successProbability * (1 - successProbability));
            NS_TEST_EXPECT_MSG_EQ_TOL(CountSuccesses(nested, STABILIZER, nRuns, distilledFidelity),
                                      nRuns * successProbability,
                                      5 * sigma,
                                      "a sampled round succeeds as often as its probability says"
                                          << (nested ? ", nested" : ", one round"));
        }
    }
};

/**
 * @ingroup quantum-tests
 * Test that the two backends simulate the same network. Each scenario is a
 * small network protocol with all noise switched on: memory noise, gate noise
 * and channel noise. It runs once on each backend, with the same random
 * streams, and the resulting density matrices must agree. The tensor network
 * backend is exact, and so is the stabilizer backend for groups of entangled
 * qubits as small as these.
 */
class BackendAgreementTestCase : public TestCase
{
  public:
    BackendAgreementTestCase()
        : TestCase("Network scenarios on both backends")
    {
    }

  private:
    /// The scenarios are run on the cuTensorNet backend as well.
    friend class CuTensorNetBackendTestCase;

    /// What the star network scenario yields.
    struct StarResult
    {
        QuantumTensorData threeUsers; //!< State that the three users share
        QuantumTensorData twoUsers;   //!< State of two users after the third left
    };

    /**
     * A star network: a central node shares a Bell pair with each of three
     * users, over channels of different quality and at different times, and
     * then merges its three halves so that the users share a GHZ state. The
     * users apply their corrections when the outcomes reach them. At the end
     * one user leaves, that is, discards its qubit.
     *
     * @param backend TypeId name of the backend.
     * @param noise The noise of the network.
     * @return The states of the users.
     */
    static StarResult ShareGhzState(const std::string& backend, TestNetwork::Noise noise)
    {
        TestNetwork network(4, noise, backend);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const std::vector<std::string> owners = network.owners;
        const std::string& hub = owners[0];
        Ptr<DistributeEprProtocol> distributor =
            network.nodes.Get(0)->GetObject<DistributeEprProtocol>();
        const std::vector<double> fidelities{0.95, 0.9, 0.85};
        for (uint32_t user = 1; user <= 3; ++user)
        {
            network.Link(0, user, noise == TestNetwork::Noise::NONE ? 1.0 : fidelities[user - 1]);
            Simulator::Schedule(MilliSeconds(uint64_t{50} * user),
                                &DistributeEprProtocol::DistributeEpr,
                                distributor,
                                owners[user],
                                std::pair<std::string, std::string>{"H" + std::to_string(user),
                                                                    "U" + std::to_string(user)});
        }
        Simulator::Schedule(MilliSeconds(300), [qphyent, hub, owners]() {
            // CNOT takes {target, control}.
            qphyent->ApplyGate(hub, QuantumGate::CNOT, {}, {"H2", "H1"});
            qphyent->ApplyGate(hub, QuantumGate::CNOT, {}, {"H3", "H1"});
            const unsigned flip2 = qphyent->Measure(hub, "H2").outcome;
            const unsigned flip3 = qphyent->Measure(hub, "H3").outcome;
            qphyent->ApplyGate(hub, QuantumGate::HADAMARD, {}, {"H1"});
            const unsigned phase = qphyent->Measure(hub, "H1").outcome;
            // The outcomes take 20 ms to reach the users.
            Simulator::Schedule(MilliSeconds(20), [qphyent, owners, flip2, flip3, phase]() {
                if (phase)
                {
                    qphyent->ApplyGate(owners[1], QuantumGate::PAULI_Z, {}, {"U1"});
                }
                if (flip2)
                {
                    qphyent->ApplyGate(owners[2], QuantumGate::PAULI_X, {}, {"U2"});
                }
                if (flip3)
                {
                    qphyent->ApplyGate(owners[3], QuantumGate::PAULI_X, {}, {"U3"});
                }
            });
        });
        Simulator::Stop(MilliSeconds(400));
        Simulator::Run();
        StarResult result;
        result.threeUsers =
            qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"U1", "U2", "U3"});
        qphyent->PartialTrace({"U3"});
        result.twoUsers =
            qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"U1", "U2"});
        Simulator::Destroy();
        return result;
    }

    /// What the repeater scenario yields.
    struct RepeaterResult
    {
        QuantumTensorData pair;    //!< State of the end-to-end pair
        bool firstLinkKept{false}; //!< Whether purification succeeded on the first link
        bool lastLinkKept{false};  //!< Whether purification succeeded on the second link
    };

    /**
     * A repeater that purifies before it swaps: the nodes A, R and B form a
     * chain. Each link gets two Bell pairs and purifies them into one; then R
     * swaps the two purified pairs and B corrects.
     *
     * @param backend TypeId name of the backend.
     * @return The end-to-end pair and the verdicts of the purifications.
     */
    static RepeaterResult PurifyThenSwap(const std::string& backend)
    {
        TestNetwork network(3, TestNetwork::Noise::DEFAULT, backend);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const std::string a = network.owners[0];
        const std::string r = network.owners[1];
        const std::string b = network.owners[2];
        network.Link(0, 1, 0.9);
        network.Link(1, 2, 0.92);
        const std::vector<std::pair<std::string, std::string>> firstLink{{"A1", "Ra1"},
                                                                         {"A2", "Ra2"}};
        const std::vector<std::pair<std::string, std::string>> lastLink{{"Rb1", "B1"},
                                                                        {"Rb2", "B2"}};
        for (uint32_t k = 0; k < 2; ++k)
        {
            Simulator::Schedule(MilliSeconds(50 + 10 * k),
                                &DistributeEprProtocol::DistributeEpr,
                                network.nodes.Get(0)->GetObject<DistributeEprProtocol>(),
                                r,
                                firstLink[k]);
            Simulator::Schedule(MilliSeconds(70 + 10 * k),
                                &DistributeEprProtocol::DistributeEpr,
                                network.nodes.Get(1)->GetObject<DistributeEprProtocol>(),
                                b,
                                lastLink[k]);
        }

        RepeaterResult result;
        // One round of purification: both ends apply a CNOT from the pair to
        // keep onto the pair to sacrifice, measure the latter and compare.
        auto purify = [qphyent](const std::string& left,
                                const std::string& right,
                                const std::vector<std::pair<std::string, std::string>>& link,
                                bool* kept) {
            qphyent->ApplyGate(left, QuantumGate::CNOT, {}, {link[1].first, link[0].first});
            qphyent->ApplyGate(right, QuantumGate::CNOT, {}, {link[1].second, link[0].second});
            *kept = qphyent->Measure(left, link[1].first).outcome ==
                    qphyent->Measure(right, link[1].second).outcome;
        };
        Simulator::Schedule(MilliSeconds(200),
                            [=, &result]() { purify(a, r, firstLink, &result.firstLinkKept); });
        Simulator::Schedule(MilliSeconds(220),
                            [=, &result]() { purify(r, b, lastLink, &result.lastLinkKept); });
        Simulator::Schedule(MilliSeconds(300), [qphyent, r, b]() {
            // Bell measurement at the repeater, correction at B 20 ms later.
            qphyent->ApplyGate(r, QuantumGate::CNOT, {}, {"Rb1", "Ra1"});
            qphyent->ApplyGate(r, QuantumGate::HADAMARD, {}, {"Ra1"});
            const unsigned phase = qphyent->Measure(r, "Ra1").outcome;
            const unsigned flip = qphyent->Measure(r, "Rb1").outcome;
            Simulator::Schedule(MilliSeconds(20), [qphyent, b, phase, flip]() {
                if (flip)
                {
                    qphyent->ApplyGate(b, QuantumGate::PAULI_X, {}, {"B1"});
                }
                if (phase)
                {
                    qphyent->ApplyGate(b, QuantumGate::PAULI_Z, {}, {"B1"});
                }
            });
        });
        Simulator::Stop(MilliSeconds(400));
        Simulator::Run();
        result.pair = qphyent->PeekDensityMatrix(QuantumPhyEntity::SIMULATOR_OWNER, {"A1", "B1"});
        Simulator::Destroy();
        return result;
    }

    void DoRun() override
    {
        // Without noise the three users share the GHZ state
        // (|000> + |111>) / sqrt(2), and two of them are left with a
        // classical correlation when the third leaves.
        for (const std::string& backend : {TENSOR_NETWORK, STABILIZER})
        {
            const StarResult ideal = ShareGhzState(backend, TestNetwork::Noise::NONE);
            const std::complex<double> overlap = (ideal.threeUsers[0] + ideal.threeUsers[7] +
                                                  ideal.threeUsers[56] + ideal.threeUsers[63]) /
                                                 2.0;
            NS_TEST_EXPECT_MSG_EQ_TOL(overlap.real(),
                                      1.0,
                                      TOLERANCE,
                                      "the users share a GHZ state on " << backend);
            QuantumTensorData correlated(16);
            correlated[0] = 0.5;
            correlated[15] = 0.5;
            NS_TEST_EXPECT_MSG_LT(Distance(ideal.twoUsers, correlated),
                                  TOLERANCE,
                                  "a user that leaves takes the coherence along on " << backend);
        }

        const StarResult exactStar = ShareGhzState(TENSOR_NETWORK, TestNetwork::Noise::DEFAULT);
        const StarResult star = ShareGhzState(STABILIZER, TestNetwork::Noise::DEFAULT);
        NS_TEST_EXPECT_MSG_GT(
            Distance(exactStar.threeUsers,
                     ShareGhzState(TENSOR_NETWORK, TestNetwork::Noise::NONE).threeUsers),
            1e-3,
            "the noise of the star network matters");
        NS_TEST_EXPECT_MSG_LT(Distance(star.threeUsers, exactStar.threeUsers),
                              TOLERANCE,
                              "star network: the backends agree on the state of three users");
        NS_TEST_EXPECT_MSG_LT(Distance(star.twoUsers, exactStar.twoUsers),
                              TOLERANCE,
                              "star network: the backends agree after a user left");

        const RepeaterResult exactRepeater = PurifyThenSwap(TENSOR_NETWORK);
        const RepeaterResult repeater = PurifyThenSwap(STABILIZER);
        NS_TEST_EXPECT_MSG_EQ(repeater.firstLinkKept,
                              exactRepeater.firstLinkKept,
                              "repeater: the same verdict on the first link");
        NS_TEST_EXPECT_MSG_EQ(repeater.lastLinkKept,
                              exactRepeater.lastLinkKept,
                              "repeater: the same verdict on the second link");
        NS_TEST_EXPECT_MSG_LT(Distance(repeater.pair, exactRepeater.pair),
                              TOLERANCE,
                              "repeater: the backends agree on the end-to-end pair");
    }
};

/**
 * @ingroup quantum-tests
 * Test what is specific to the stabilizer backend, on a repeater chain: the
 * state stays in small blocks, which makes a long chain cheap, and with
 * sampling switched on the runs average to the exact result.
 */
class StabilizerBackendTestCase : public TestCase
{
  public:
    StabilizerBackendTestCase()
        : TestCase("Stabilizer backend on long repeater chains")
    {
    }

  private:
    /// The scenarios are run on the cuTensorNet backend as well.
    friend class CuTensorNetBackendTestCase;

    /**
     * Swap entanglement along a chain of Werner pairs: every repeater makes a
     * Bell measurement and the far end of the next pair is corrected.
     *
     * @param backend The backend.
     * @param random Draws the measurement outcomes.
     * @param chain Name of the chain; a prefix of the names of its qubits.
     * @param nPairs Number of pairs of the chain.
     * @param fidelity Fidelity of each pair.
     * @return The names of the two qubits of the end-to-end pair.
     */
    static std::pair<std::string, std::string> SwapAlongChain(Ptr<QuantumBackend> backend,
                                                              Ptr<UniformRandomVariable> random,
                                                              const std::string& chain,
                                                              uint32_t nPairs,
                                                              double fidelity)
    {
        const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;
        auto left = [&chain](uint32_t pair) { return chain + "L" + std::to_string(pair); };
        auto right = [&chain](uint32_t pair) { return chain + "R" + std::to_string(pair); };
        // All pairs exist before the first swap, as the memories of a chain do.
        for (uint32_t pair = 0; pair < nPairs; ++pair)
        {
            backend->GenerateQubitsMixed(simulator,
                                         MakeWernerState(fidelity),
                                         {left(pair), right(pair)});
        }
        for (uint32_t pair = 0; pair + 1 < nPairs; ++pair)
        {
            const std::string a = right(pair);
            const std::string b = left(pair + 1);
            backend->ApplyGate(simulator, QuantumGate::CNOT, {}, {b, a});
            backend->ApplyGate(simulator, QuantumGate::HADAMARD, {}, {a});
            const unsigned phase = backend->Measure(simulator, a, random->GetValue()).outcome;
            const unsigned flip = backend->Measure(simulator, b, random->GetValue()).outcome;
            if (flip)
            {
                backend->ApplyGate(simulator, QuantumGate::PAULI_X, {}, {right(pair + 1)});
            }
            if (phase)
            {
                backend->ApplyGate(simulator, QuantumGate::PAULI_Z, {}, {right(pair + 1)});
            }
            backend->PartialTrace({a, b});
        }
        return {left(0), right(nPairs - 1)};
    }

    void DoRun() override
    {
        Ptr<UniformRandomVariable> random = CreateObject<UniformRandomVariable>();
        random->SetStream(12);

        // A chain of 5000 pairs, exactly.
        {
            const uint32_t nPairs = 5000;
            const double fidelity = 0.9999;
            Ptr<StabilizerBackend> backend = CreateObject<StabilizerBackend>();
            const auto ends = SwapAlongChain(backend, random, "", nPairs, fidelity);
            NS_TEST_EXPECT_MSG_EQ(backend->GetNBlocks(), 1, "the chain ends as one block");
            NS_TEST_EXPECT_MSG_EQ(backend->GetLargestBlockSize(), 2, "of two qubits");
            NS_TEST_EXPECT_MSG_EQ_TOL(backend->CalculateFidelity(ends),
                                      SwappedFidelity(fidelity, nPairs),
                                      TOLERANCE,
                                      "swapping along 5000 pairs matches the closed formula");
        }

        // Before the swaps a chain is one block per pair.
        {
            Ptr<StabilizerBackend> backend = CreateObject<StabilizerBackend>();
            for (uint32_t pair = 0; pair < 100; ++pair)
            {
                backend->GenerateQubitsMixed(
                    QuantumPhyEntity::SIMULATOR_OWNER,
                    MakeWernerState(0.9),
                    {"L" + std::to_string(pair), "R" + std::to_string(pair)});
            }
            NS_TEST_EXPECT_MSG_EQ(backend->GetNBlocks(), 100, "one block per pair");
            NS_TEST_EXPECT_MSG_EQ(backend->GetLargestBlockSize(), 2, "a block is one pair");
        }

        // With all noise sampled, a run of a short chain ends in one of the
        // four Bell states, and the runs average to the exact fidelity.
        {
            const uint32_t nRuns = 4000;
            const uint32_t nPairs = 3;
            const double fidelity = 0.9;
            Ptr<StabilizerBackend> backend =
                CreateObjectWithAttributes<StabilizerBackend>("MaxExactGenerators",
                                                              UintegerValue(0));
            backend->AssignStreams(11);
            double sum = 0;
            uint32_t nNotBell = 0;
            for (uint32_t run = 0; run < nRuns; ++run)
            {
                const auto ends =
                    SwapAlongChain(backend, random, "run" + std::to_string(run), nPairs, fidelity);
                const double sample = backend->CalculateFidelity(ends);
                nNotBell += std::min(std::abs(sample), std::abs(sample - 1)) > TOLERANCE;
                sum += sample;
                backend->PartialTrace({ends.first, ends.second});
            }
            NS_TEST_EXPECT_MSG_EQ(nNotBell, 0, "every sampled run ends in a Bell state");
            // Five standard deviations of the mean of 4000 runs.
            NS_TEST_EXPECT_MSG_EQ_TOL(sum / nRuns,
                                      SwappedFidelity(fidelity, nPairs),
                                      0.035,
                                      "sampled runs average to the closed formula");
            NS_TEST_EXPECT_MSG_EQ(backend->GetNBlocks(),
                                  0,
                                  "discarded qubits leave nothing behind");
        }
    }
};

/**
 * @ingroup quantum-tests
 * Test the quantum physical layer: a qubit that a QuantumNetDevice sends
 * crosses a QuantumChannel, arrives after the delay of the channel, and has
 * undergone the noise of the channel. On the way it is in no memory, and an
 * event that waits for qubits runs when its owner really holds them.
 */
class QuantumChannelTestCase : public TestCase
{
  public:
    QuantumChannelTestCase()
        : TestCase("Quantum channel and quantum net device")
    {
    }

  private:
    /// Signature of the Tx and Rx trace sources of a quantum device.
    using QubitSink = Callback<void, const std::string&, Ptr<const Packet>>;

    /**
     * Send one half of a Bell pair over a dephasing channel, and check when
     * it arrives, who holds it on the way, and what the channel did to it.
     */
    void CheckDelayAndNoise()
    {
        const Time delay = MilliSeconds(10);
        const Time coherenceTime = MilliSeconds(40);
        TestNetwork network(2, TestNetwork::Noise::DEFAULT);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;

        QuantumChannelHelper link;
        link.SetChannelAttribute("Delay", TimeValue(delay));
        link.SetChannelAttribute("ErrorModel",
                                 PointerValue(CreateObjectWithAttributes<TimeDephasingErrorModel>(
                                     "CoherenceTime",
                                     TimeValue(coherenceTime))));
        NetDeviceContainer devices = link.Install(network.nodes);
        Ptr<QuantumNetDevice> alice = DynamicCast<QuantumNetDevice>(devices.Get(0));
        Ptr<QuantumNetDevice> bob = DynamicCast<QuantumNetDevice>(devices.Get(1));
        NS_TEST_EXPECT_MSG_EQ(alice->GetPeer(), bob, "the channel links the two devices");
        NS_TEST_EXPECT_MSG_EQ(alice->GetChannel()->GetNDevices(),
                              2,
                              "a quantum channel has two ends");
        NS_TEST_EXPECT_MSG_EQ(alice->GetChannel()->GetDevice(1), bob, "and knows both of them");
        NS_TEST_EXPECT_MSG_EQ(qphyent->GetQuantumNode("Owner1")->GetDeviceTo("Owner0"),
                              bob,
                              "a node finds its device to a neighbor");
        NS_TEST_EXPECT_MSG_EQ(
            QuantumChannelHelper::GetChannel(network.nodes.Get(1), network.nodes.Get(0)),
            alice->GetQuantumChannel(),
            "the helper finds the channel from either end");

        Time sent = Time::Max();
        Time received = Time::Max();
        Time owned = Time::Max();
        bool heldOnTheWay = true;
        alice->TraceConnectWithoutContext(
            "Tx",
            QubitSink([&](const std::string&, Ptr<const Packet>) { sent = Simulator::Now(); }));
        bob->TraceConnectWithoutContext("Rx", QubitSink([&](const std::string&, Ptr<const Packet>) {
                                            received = Simulator::Now();
                                        }));
        Ptr<WaitingApplication> waiter = CreateObject<WaitingApplication>();
        network.nodes.Get(1)->AddApplication(waiter);
        waiter->Wait("Owner1", {"b"}, [&]() { owned = Simulator::Now(); });
        Simulator::Schedule(MilliSeconds(1), [&]() {
            qphyent->GenerateQubitsPure("Owner0", QuantumState::BELL, {"a", "b"});
            alice->SendQubit("b");
        });
        Simulator::Schedule(MilliSeconds(6), [&]() {
            heldOnTheWay = qphyent->IsOwner("Owner0", {"b"}) || qphyent->IsOwner("Owner1", {"b"}) ||
                           qphyent->IsOwner(simulator, {"b"});
        });
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ(sent, MilliSeconds(1), "the Tx trace fires when the qubit leaves");
        NS_TEST_EXPECT_MSG_EQ(received,
                              MilliSeconds(1) + delay,
                              "the qubit arrives after the delay of the channel");
        NS_TEST_EXPECT_MSG_EQ(owned, received, "a step that waits for the qubit runs on arrival");
        NS_TEST_EXPECT_MSG_EQ(heldOnTheWay, false, "nobody holds a qubit that is on its way");
        NS_TEST_EXPECT_MSG_EQ(qphyent->IsOwner("Owner1", {"b"}),
                              true,
                              "the receiver holds the qubit");
        // The pair dephases in the channel for the time of flight, and in the
        // default memories, which have a coherence time of 1 s, for the time
        // that each qubit has waited when the pair is read. The memory of the
        // sender does not act on a qubit that has left.
        const Time now = Simulator::Now();
        const double coherence = std::exp(-delay.GetSeconds() / coherenceTime.GetSeconds()) *
                                 std::exp(-(now - sent).GetSeconds()) *
                                 std::exp(-(now - received).GetSeconds());
        NS_TEST_EXPECT_MSG_EQ_TOL(
            qphyent->CalculateFidelity({"a", "b"}),
            (1 + coherence) / 2,
            TOLERANCE,
            "the channel acts for the time of flight, the memories before and after");
        Simulator::Destroy();
    }

    /**
     * Check the classical limit: for qubits in the computational basis, a
     * quantum channel with a bit-flip model is a binary symmetric channel.
     *
     * @param backend TypeId name of the backend.
     */
    void CheckClassicalLimit(const std::string& backend)
    {
        const double errorRate = 0.2;
        TestNetwork network(2, TestNetwork::Noise::NONE, backend);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        network.Link(0, 1)->SetErrorModel(
            CreateObjectWithAttributes<BitFlipErrorModel>("ErrorRate", DoubleValue(errorRate)));
        Ptr<QuantumNetDevice> device = qphyent->GetQuantumNode("Owner0")->GetDeviceTo("Owner1");
        Simulator::Schedule(Seconds(0), [=]() {
            qphyent->GenerateQubitsPure("Owner0", QuantumState::KET_0, {"zero"});
            qphyent->GenerateQubitsPure("Owner0", QuantumState::KET_1, {"one"});
            device->SendQubit("zero");
            device->SendQubit("one");
        });
        Simulator::Run();

        const QuantumTensorData zero = qphyent->PeekDensityMatrix("Owner1", {"zero"});
        const QuantumTensorData one = qphyent->PeekDensityMatrix("Owner1", {"one"});
        NS_TEST_EXPECT_MSG_EQ_TOL(zero[3].real(),
                                  errorRate,
                                  TOLERANCE,
                                  "the bit 0 arrives as 1 with the error rate on " << backend);
        NS_TEST_EXPECT_MSG_EQ_TOL(one[0].real(),
                                  errorRate,
                                  TOLERANCE,
                                  "the bit 1 arrives as 0 with the error rate on " << backend);
        NS_TEST_EXPECT_MSG_EQ_TOL(std::abs(zero[1]) + std::abs(one[1]),
                                  0,
                                  TOLERANCE,
                                  "a bit stays a bit on " << backend);
        Simulator::Destroy();
    }

    /**
     * Check that a protocol waits for its qubits: teleportation over a
     * quantum channel that is much slower than the classical network. Bob
     * corrects when the qubit arrives, unless his application was stopped
     * while it waited.
     *
     * @param stopBob Whether to stop the application of Bob after the
     *                outcomes have arrived and before the qubit has.
     */
    void CheckSlowChannel(bool stopBob)
    {
        const Time delay = MilliSeconds(200);
        TestNetwork network(2, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        QuantumChannelHelper link;
        link.SetChannelAttribute("Delay", TimeValue(delay));
        link.Install(network.nodes);

        TeleportationSourceHelper srcHelper(qphyent, "Owner0", "Owner1");
        srcHelper.SetAttribute("Qubits", PairValue<StringValue, StringValue>({"A0", "A1"}));
        srcHelper.SetAttribute("Qubit", StringValue("B0"));
        srcHelper.SetAttribute("Input", PointerValue(CreateObject<Qubit>(TEST_STATE, "A0")));
        srcHelper.Install();
        TeleportationDestinationHelper dstHelper(qphyent, "Owner0", "Owner1");
        dstHelper.SetAttribute("Qubit", StringValue("B0"));
        ApplicationContainer dstApp = dstHelper.Install();
        if (stopBob)
        {
            // Alice measures and sends after 100 ms; the qubit takes 200 ms.
            dstApp.Stop(MilliSeconds(150));
        }
        Time finished = Time::Max();
        dstApp.Get(0)->TraceConnectWithoutContext(
            "Finished",
            Callback<void, Ptr<const QuantumApplication>>(
                [&](Ptr<const QuantumApplication>) { finished = Simulator::Now(); }));
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        if (stopBob)
        {
            NS_TEST_EXPECT_MSG_EQ(finished,
                                  Time::Max(),
                                  "an application that was stopped while it waited does nothing");
            NS_TEST_EXPECT_MSG_EQ(qphyent->IsOwner("Owner1", {"B0"}),
                                  true,
                                  "the qubit arrives all the same");
            NS_TEST_EXPECT_MSG_EQ(qphyent->IsFree({"B0"}, nullptr),
                                  false,
                                  "a qubit whose protocol stopped before the correction stays "
                                  "held");
        }
        else
        {
            NS_TEST_EXPECT_MSG_EQ(finished,
                                  delay,
                                  "Bob corrects when the qubit arrives, not before");
            NS_TEST_EXPECT_MSG_EQ_TOL(
                Distance(qphyent->PeekDensityMatrix("Owner1", {"B0"}), DensityMatrix(TEST_STATE)),
                0,
                TOLERANCE,
                "teleportation works when the outcomes overtake the qubit");
            NS_TEST_EXPECT_MSG_EQ(qphyent->IsFree({"B0"}, nullptr),
                                  true,
                                  "a protocol that has finished holds nothing");
        }
        Simulator::Destroy();
    }

    /**
     * Check what the memories of two nodes list while a qubit is created,
     * sent, received and discarded, and that a quantum device carries no
     * packets of the classical network.
     */
    void CheckMemories()
    {
        TestNetwork network(2, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        network.Link(0, 1)->SetAttribute("Delay", TimeValue(MilliSeconds(10)));
        Ptr<QuantumNode> alice = qphyent->GetQuantumNode("Owner0");
        Ptr<QuantumNode> bob = qphyent->GetQuantumNode("Owner1");
        Ptr<QuantumNetDevice> device = alice->GetDeviceTo("Owner1");
        NS_TEST_EXPECT_MSG_EQ(device->Send(Create<Packet>(10), Address(), 0),
                              false,
                              "a quantum device sends no packet of the classical network");
        NS_TEST_EXPECT_MSG_EQ(device->IsLinkUp(), false, "and reports no link for packets");
        NS_TEST_EXPECT_MSG_EQ(device->GetMtu(), 0, "and has no room for a packet");

        std::vector<std::string> atAliceOnTheWay;
        std::size_t atBobOnTheWay = 1;
        Simulator::Schedule(MilliSeconds(1), [=]() {
            qphyent->GenerateQubitsPure("Owner0", QuantumState::BELL, {"a", "b"});
            device->SendQubit("b");
        });
        Simulator::Schedule(MilliSeconds(6), [&]() {
            atAliceOnTheWay = alice->GetQuantumMemory()->GetQubits();
            atBobOnTheWay = bob->GetQuantumMemory()->GetSize();
        });
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ((atAliceOnTheWay == std::vector<std::string>{"a"}),
                              true,
                              "the sender keeps the qubit it did not send");
        NS_TEST_EXPECT_MSG_EQ(atBobOnTheWay, 0, "a qubit on its way is in no memory");
        NS_TEST_EXPECT_MSG_EQ(bob->GetQuantumMemory()->GetQubit(0), "b", "the qubit has arrived");
        NS_TEST_EXPECT_MSG_EQ(bob->HasQubit("b"), true, "the receiver holds it");
        NS_TEST_EXPECT_MSG_EQ(alice->HasQubit("b"), false, "the sender does not");
        qphyent->PartialTrace({"b"});
        NS_TEST_EXPECT_MSG_EQ(bob->GetQuantumMemory()->GetSize(),
                              0,
                              "a discarded qubit leaves the memory");
        NS_TEST_EXPECT_MSG_EQ(qphyent->IsOwner("Owner1", {"b"}), false, "and has no owner");
        Simulator::Destroy();
    }

    /**
     * Check that a simulation can send a qubit of its own through a device
     * that the Bell pair service uses as well.
     */
    void CheckForeignQubits()
    {
        TestNetwork network(2, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        network.Link(0, 1)->SetAttribute("Delay", TimeValue(MilliSeconds(10)));
        Ptr<QuantumNetDevice> alice = qphyent->GetQuantumNode("Owner0")->GetDeviceTo("Owner1");
        Ptr<QuantumNetDevice> bob = qphyent->GetQuantumNode("Owner1")->GetDeviceTo("Owner0");
        Ptr<DistributeEprProtocol> service =
            network.nodes.Get(0)->GetObject<DistributeEprProtocol>();

        uint32_t nPairs = 0;
        std::vector<std::string> arrived;
        uint32_t nCalls = 0;
        uint32_t packetSize = 0;
        Ptr<Packet> mine = Create<Packet>(3);
        bool copied = false;
        network.nodes.Get(1)->GetObject<DistributeEprProtocol>()->TraceConnectWithoutContext(
            "EprReceived",
            Callback<void, const std::string&, const std::string&, const std::string&>(
                [&](const std::string&, const std::string&, const std::string&) { ++nPairs; }));
        bob->TraceConnectWithoutContext("Rx",
                                        QubitSink([&](const std::string& qubit, Ptr<const Packet>) {
                                            arrived.push_back(qubit);
                                        }));
        // The receive callback of the device belongs to the simulation.
        bob->SetQubitReceiveCallback(QuantumNetDevice::QubitReceiveCallback(
            [&](Ptr<QuantumNetDevice>, const std::string& qubit, Ptr<Packet> packet) {
                ++nCalls;
                if (qubit == "mine")
                {
                    packetSize = packet->GetSize();
                    copied = packet != mine;
                }
            }));
        Simulator::Schedule(MilliSeconds(1), [&]() {
            // A pair of the service, and a qubit of the simulation with a
            // packet that is no message of the module.
            service->DistributeEpr("Owner1", {"a0", "b0"});
            qphyent->GenerateQubitsPure("Owner0", QuantumState::KET_0, {"mine"});
            alice->SendQubit("mine", mine);
        });
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ((arrived == std::vector<std::string>{"b0", "mine"}),
                              true,
                              "both qubits arrive, in the order in which they were sent");
        NS_TEST_EXPECT_MSG_EQ(nPairs,
                              1,
                              "the service reports its own pair, not the qubit of the simulation");
        NS_TEST_EXPECT_MSG_EQ(nCalls, 2, "the service leaves the receive callback alone");
        NS_TEST_EXPECT_MSG_EQ(packetSize, 3, "the packet of the simulation arrives unread");
        NS_TEST_EXPECT_MSG_EQ(copied, true, "the receiver gets a copy of the packet");
        Simulator::Destroy();
    }

    /**
     * Check when a step that waits for qubits runs, and where. A node that
     * creates a pair and sends one half in the same event never holds both.
     * The simulator reaches all qubits of two links when the last one has
     * arrived, also when the links are served one after the other. A step
     * runs on the node of its application, whichever node the qubit arrived
     * at, and steps that become ready together run in the order in which
     * they were scheduled. An application that stops at the moment its qubit
     * appears does not run the step. The Store trace source reports every
     * qubit that enters a memory, and a pair is complete when its first qubit
     * is reported.
     */
    void CheckWaiting()
    {
        const Time delay = MilliSeconds(10);
        TestNetwork network(3, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        network.Link(0, 1)->SetAttribute("Delay", TimeValue(delay));
        network.Link(1, 2)->SetAttribute("Delay", TimeValue(delay));
        const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;
        const std::vector<std::string> all{"a0", "b0", "a1", "b1"};

        // This event is scheduled before the applications exist, so at 200 ms
        // it runs before the event that stops an application at 200 ms.
        Simulator::Schedule(MilliSeconds(200), [=]() {
            qphyent->GenerateQubitsPure("Owner2", QuantumState::KET_0, {"c"});
        });

        bool senderHeldBoth = false;
        uint32_t nRuns = 0;
        Time reached = Time::Max();
        bool reachable = false;
        uint32_t context = Simulator::NO_CONTEXT;
        std::vector<int> order;
        bool stoppedRan = false;
        uint32_t nStored = 0;
        bool pairComplete = false;
        qphyent->TraceConnectWithoutContext(
            "Store",
            Callback<void, const std::string&, const std::string&>(
                [&](const std::string& owner, const std::string& qubit) {
                    ++nStored;
                    if (qubit == "a0")
                    {
                        pairComplete = qphyent->IsOwner(owner, {"a0", "b0"});
                    }
                }));
        // All steps wait from the start, before any qubit exists. The last
        // qubit arrives at node 2; the application that waits for it is on
        // node 0.
        Ptr<WaitingApplication> first = CreateObject<WaitingApplication>();
        network.nodes.Get(0)->AddApplication(first);
        first->Wait("Owner0", {"a0", "b0"}, [&]() { senderHeldBoth = true; });
        first->Wait(simulator, all, [&]() {
            ++nRuns;
            reached = Simulator::Now();
            reachable = qphyent->IsOwner(simulator, all);
            context = Simulator::GetContext();
        });
        first->Wait("Owner1", {"b0"}, [&]() { order.push_back(1); });
        first->Wait("Owner1", {"b0"}, [&]() { order.push_back(2); });
        Ptr<WaitingApplication> stopped = CreateObject<WaitingApplication>();
        network.nodes.Get(2)->AddApplication(stopped);
        stopped->Wait("Owner2", {"c"}, [&]() { stoppedRan = true; });
        stopped->SetStopTime(MilliSeconds(200));
        Simulator::Schedule(MilliSeconds(100),
                            &DistributeEprProtocol::DistributeEpr,
                            network.nodes.Get(0)->GetObject<DistributeEprProtocol>(),
                            "Owner1",
                            std::pair<std::string, std::string>{"a0", "b0"});
        Simulator::Schedule(MilliSeconds(300),
                            &DistributeEprProtocol::DistributeEpr,
                            network.nodes.Get(1)->GetObject<DistributeEprProtocol>(),
                            "Owner2",
                            std::pair<std::string, std::string>{"a1", "b1"});
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ(senderHeldBoth,
                              false,
                              "a node does not hold a qubit that it sends in the same event");
        NS_TEST_EXPECT_MSG_EQ(nRuns, 1, "a step that waits runs once");
        NS_TEST_EXPECT_MSG_EQ(reached,
                              MilliSeconds(300) + delay,
                              "the simulator reaches the qubits when the last one has arrived");
        NS_TEST_EXPECT_MSG_EQ(reachable, true, "and all of them are reachable then");
        NS_TEST_EXPECT_MSG_EQ(context,
                              network.nodes.Get(0)->GetId(),
                              "a step runs on the node of its application");
        NS_TEST_EXPECT_MSG_EQ((order == std::vector<int>{1, 2}),
                              true,
                              "steps that become ready together run in the order of scheduling");
        NS_TEST_EXPECT_MSG_EQ(stoppedRan,
                              false,
                              "an application that stops when its qubit appears does not run "
                              "the step");
        NS_TEST_EXPECT_MSG_EQ(nStored,
                              7,
                              "Store fires for each qubit that is created and for each that "
                              "arrives");
        NS_TEST_EXPECT_MSG_EQ(pairComplete,
                              true,
                              "a pair is complete when its first qubit is reported");
        Simulator::Destroy();
    }

    /**
     * Check that a waiting step takes its qubits. Two applications of a node
     * wait for the same free qubit: the first one gets it, and the second one
     * gets it when the first one has finished.
     */
    void CheckTaking()
    {
        TestNetwork network(2, TestNetwork::Noise::NONE);
        Ptr<QuantumPhyEntity> qphyent = network.qphyent;
        const Time qAppears = MilliSeconds(100);
        const Time rAppears = MilliSeconds(300);
        Simulator::Schedule(qAppears, [=]() {
            qphyent->GenerateQubitsPure("Owner0", QuantumState::KET_0, {"q"});
        });
        Simulator::Schedule(rAppears, [=]() {
            qphyent->GenerateQubitsPure("Owner0", QuantumState::KET_0, {"r"});
        });
        Time firstTook = Time::Max();
        Time secondTook = Time::Max();
        bool freeBefore = false;
        Simulator::Schedule(MilliSeconds(50),
                            [&]() { freeBefore = qphyent->IsFree({"q"}, nullptr); });
        Ptr<WaitingApplication> first = CreateObject<WaitingApplication>();
        network.nodes.Get(0)->AddApplication(first);
        first->Wait("Owner0", {"q"}, [&]() { firstTook = Simulator::Now(); });
        // The first application has finished when its second step has run.
        first->Wait("Owner0", {"q", "r"}, []() {});
        // A sink of Finished is code of the script: the qubit that it creates
        // is not a qubit of the protocol that has finished.
        first->TraceConnectWithoutContext(
            "Finished",
            Callback<void, Ptr<const QuantumApplication>>([=](Ptr<const QuantumApplication>) {
                qphyent->GenerateQubitsPure("Owner0", QuantumState::KET_0, {"s"});
            }));
        Ptr<WaitingApplication> second = CreateObject<WaitingApplication>();
        network.nodes.Get(0)->AddApplication(second);
        second->Wait("Owner0", {"q"}, [&]() { secondTook = Simulator::Now(); });
        Simulator::Stop(Seconds(1));
        Simulator::Run();

        NS_TEST_EXPECT_MSG_EQ(freeBefore,
                              true,
                              "nobody holds a qubit that does not exist yet, whoever waits for it");
        NS_TEST_EXPECT_MSG_EQ(firstTook, qAppears, "the first application takes the free qubit");
        NS_TEST_EXPECT_MSG_EQ(secondTook,
                              rAppears,
                              "the second application gets the qubit when the first one has "
                              "finished, not when the qubit appears");
        NS_TEST_EXPECT_MSG_EQ(qphyent->IsFree({"r"}, nullptr),
                              true,
                              "an application that has finished holds nothing");
        NS_TEST_EXPECT_MSG_EQ(qphyent->IsFree({"s"}, nullptr),
                              true,
                              "nobody holds a qubit that a script creates when a protocol "
                              "finishes");
        Simulator::Destroy();
    }

    void DoRun() override
    {
        CheckDelayAndNoise();
        CheckClassicalLimit(TENSOR_NETWORK);
        CheckClassicalLimit(STABILIZER);
        CheckSlowChannel(false);
        CheckSlowChannel(true);
        CheckMemories();
        CheckForeignQubits();
        CheckWaiting();
        CheckTaking();
    }
};

/**
 * @ingroup quantum-tests
 * Test the backend that contracts with cuTensorNet against the tensor network
 * backend, on the network scenarios of the other test cases. The test case is
 * only run where the backend can be: in a build with cuTensorNet, on a machine
 * with a GPU.
 */
class CuTensorNetBackendTestCase : public TestCase
{
  public:
    CuTensorNetBackendTestCase()
        : TestCase("cuTensorNet backend against the tensor network backend")
    {
    }

  private:
    /**
     * Two users that share nothing and a pair, driven at the backend: the
     * state of independent qubits is the product of their states.
     *
     * @param backend The backend.
     * @return The state of one user's qubit and one qubit of the pair, and
     *         the probability that the other qubit of the pair is measured as 0
     *         after a rotation.
     */
    static std::pair<QuantumTensorData, double> ReadIndependentQubits(Ptr<QuantumBackend> backend)
    {
        const std::string simulator = QuantumPhyEntity::SIMULATOR_OWNER;
        backend->GenerateQubitsPure(simulator, TEST_STATE, {"alone"});
        backend->GenerateQubitsMixed(simulator, MakeWernerState(0.8), {"left", "right"});
        backend->ApplyGate(simulator, QuantumGate::HADAMARD, {}, {"right"});
        backend->ApplyGate(simulator, QuantumGate::PAULI_Y, {}, {"alone"});
        QuantumTensorData state = backend->PeekDensityMatrix(simulator, {"left", "alone"});
        const double probability = backend->Measure(simulator, "right", 0.99).distribution[0];
        return {state, probability};
    }

    void DoRun() override
    {
        // Teleportation of a state that is no stabilizer state, under all noise.
        using Variant = TeleportationTestCase::Variant;
        for (auto variant : {Variant::SAMPLED, Variant::ADAPT, Variant::ADAPT_CHAIN})
        {
            NS_TEST_EXPECT_MSG_LT(
                Distance(TeleportationTestCase::Teleport(variant,
                                                         TestNetwork::Noise::DEFAULT,
                                                         CU_TENSOR_NET),
                         TeleportationTestCase::Teleport(variant,
                                                         TestNetwork::Noise::DEFAULT,
                                                         TENSOR_NETWORK)),
                TOLERANCE,
                "teleportation: the two tensor network backends agree");
        }

        // A star network that shares a GHZ state, and a user that leaves.
        const auto exactStar =
            BackendAgreementTestCase::ShareGhzState(TENSOR_NETWORK, TestNetwork::Noise::DEFAULT);
        const auto star =
            BackendAgreementTestCase::ShareGhzState(CU_TENSOR_NET, TestNetwork::Noise::DEFAULT);
        NS_TEST_EXPECT_MSG_LT(Distance(star.threeUsers, exactStar.threeUsers),
                              TOLERANCE,
                              "star network: the backends agree on the state of three users");
        NS_TEST_EXPECT_MSG_LT(Distance(star.twoUsers, exactStar.twoUsers),
                              TOLERANCE,
                              "star network: the backends agree after a user left");

        // A repeater that purifies its links and then swaps.
        const auto exactRepeater = BackendAgreementTestCase::PurifyThenSwap(TENSOR_NETWORK);
        const auto repeater = BackendAgreementTestCase::PurifyThenSwap(CU_TENSOR_NET);
        NS_TEST_EXPECT_MSG_EQ(repeater.firstLinkKept,
                              exactRepeater.firstLinkKept,
                              "repeater: the same verdict on the first link");
        NS_TEST_EXPECT_MSG_EQ(repeater.lastLinkKept,
                              exactRepeater.lastLinkKept,
                              "repeater: the same verdict on the second link");
        NS_TEST_EXPECT_MSG_LT(Distance(repeater.pair, exactRepeater.pair),
                              TOLERANCE,
                              "repeater: the backends agree on the end-to-end pair");

        // Exact nested distillation, which needs Toffoli gates.
        const auto exactDistillation = DistillationTestCase::RunExact(4, TENSOR_NETWORK);
        const auto distillation = DistillationTestCase::RunExact(4, CU_TENSOR_NET);
        NS_TEST_EXPECT_MSG_EQ(distillation.nFinished, 1, "the distillation finishes");
        NS_TEST_EXPECT_MSG_EQ_TOL(distillation.successProbability,
                                  exactDistillation.successProbability,
                                  TOLERANCE,
                                  "distillation: the backends agree on the success probability");
        NS_TEST_EXPECT_MSG_EQ_TOL(distillation.fidelity,
                                  exactDistillation.fidelity,
                                  TOLERANCE,
                                  "distillation: the backends agree on the fidelity");

        // Qubits of different blocks.
        const auto exactIndependent = ReadIndependentQubits(CreateObject<TensorNetworkBackend>());
        const auto independent = ReadIndependentQubits(CreateObject<CuTensorNetBackend>());
        NS_TEST_EXPECT_MSG_LT(Distance(independent.first, exactIndependent.first),
                              TOLERANCE,
                              "the backends agree on the state of independent qubits");
        NS_TEST_EXPECT_MSG_EQ_TOL(independent.second,
                                  exactIndependent.second,
                                  TOLERANCE,
                                  "the backends agree on a probability");

        // The same with every block kept as a network, as a block that is too
        // large for one tensor is: each query then contracts on the GPU.
        {
            const ScopedDefault noDenseBlocks("ns3::CuTensorNetBackend",
                                              "MaxDenseQubits",
                                              UintegerValue(0));
            for (auto variant : {Variant::SAMPLED, Variant::ADAPT, Variant::ADAPT_CHAIN})
            {
                NS_TEST_EXPECT_MSG_LT(
                    Distance(TeleportationTestCase::Teleport(variant,
                                                             TestNetwork::Noise::DEFAULT,
                                                             CU_TENSOR_NET),
                             TeleportationTestCase::Teleport(variant,
                                                             TestNetwork::Noise::DEFAULT,
                                                             TENSOR_NETWORK)),
                    TOLERANCE,
                    "teleportation: the backends agree when blocks stay networks");
            }
            const auto starNetwork =
                BackendAgreementTestCase::ShareGhzState(CU_TENSOR_NET, TestNetwork::Noise::DEFAULT);
            NS_TEST_EXPECT_MSG_LT(Distance(starNetwork.threeUsers, exactStar.threeUsers),
                                  TOLERANCE,
                                  "star network: the backends agree when blocks stay networks");
            NS_TEST_EXPECT_MSG_LT(Distance(starNetwork.twoUsers, exactStar.twoUsers),
                                  TOLERANCE,
                                  "star network: the same after a user left");
            const auto networkIndependent =
                ReadIndependentQubits(CreateObject<CuTensorNetBackend>());
            NS_TEST_EXPECT_MSG_LT(
                Distance(networkIndependent.first, exactIndependent.first),
                TOLERANCE,
                "independent qubits: the backends agree when blocks stay networks");
            NS_TEST_EXPECT_MSG_EQ_TOL(
                networkIndependent.second,
                exactIndependent.second,
                TOLERANCE,
                "a probability: the backends agree when blocks stay networks");
        }

        // A long repeater chain, driven at the backend: the state stays in
        // small blocks, so the chain is cheap and leaves one tensor.
        const uint32_t nPairs = 300;
        const double fidelity = 0.999;
        Ptr<UniformRandomVariable> random = CreateObject<UniformRandomVariable>();
        random->SetStream(12);
        Ptr<CuTensorNetBackend> backend = CreateObject<CuTensorNetBackend>();
        const auto ends =
            StabilizerBackendTestCase::SwapAlongChain(backend, random, "", nPairs, fidelity);
        NS_TEST_EXPECT_MSG_EQ_TOL(backend->CalculateFidelity(ends),
                                  SwappedFidelity(fidelity, nPairs),
                                  TOLERANCE,
                                  "swapping along 300 pairs matches the closed formula");
        backend->Compact();
        NS_TEST_EXPECT_MSG_EQ(backend->GetNTensors(), 1, "the chain ends as one tensor");
        NS_TEST_EXPECT_MSG_GT(backend->GetNContractions(), 0, "the GPU has contracted");
    }
};

/**
 * @ingroup quantum-tests
 * Test suite of the quantum module.
 */
class QuantumTestSuite : public TestSuite
{
  public:
    QuantumTestSuite()
        : TestSuite("quantum", Type::UNIT)
    {
        AddTestCase(new QuantumBasisTestCase, TestCase::Duration::QUICK);
        AddTestCase(new QuantumStateTestCase, TestCase::Duration::QUICK);
        AddTestCase(new QuantumNoiseTestCase, TestCase::Duration::QUICK);
        AddTestCase(new QuantumOnlyNetworkTestCase, TestCase::Duration::QUICK);
        AddTestCase(new QuantumChannelTestCase, TestCase::Duration::QUICK);
        AddTestCase(new TeleportationTestCase, TestCase::Duration::QUICK);
        AddTestCase(new EntanglementSwappingTestCase(TENSOR_NETWORK), TestCase::Duration::QUICK);
        AddTestCase(new EntanglementSwappingTestCase(STABILIZER), TestCase::Duration::QUICK);
        AddTestCase(new DistillationTestCase, TestCase::Duration::QUICK);
        AddTestCase(new BackendAgreementTestCase, TestCase::Duration::QUICK);
        AddTestCase(new StabilizerBackendTestCase, TestCase::Duration::QUICK);
        if (CuTensorNetBackend::IsAvailable())
        {
            AddTestCase(new EntanglementSwappingTestCase(CU_TENSOR_NET), TestCase::Duration::QUICK);
            AddTestCase(new CuTensorNetBackendTestCase, TestCase::Duration::QUICK);
        }
    }
};

/// The test suite instance.
static QuantumTestSuite g_quantumTestSuite;

} // namespace tests

} // namespace ns3
