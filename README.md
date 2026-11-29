# qns-3: a quantum network simulator on ns-3

qns-3 is a module for the [ns-3](https://www.nsnam.org) network simulator
that simulates quantum network protocols together with the classical network
they run on. Qubits live in the memories of ordinary ns-3 nodes, classical
messages travel through the ns-3 protocol stack, and noise follows the
simulated time.

Its distinguishing feature is *control flow adaptation* (CFA). A quantum
network protocol measures qubits, sends the outcomes, and acts on them. A
conventional simulator samples one outcome per run and needs thousands of runs
to estimate a success probability or a fidelity. qns-3 keeps the state of all
qubits as a tensor network and lets a protocol replace "measure, send, act" by
a controlled gate. One run then covers all outcomes and the result is exact.
The method is described in

> Huiping Lin, Ruixuan Deng, Chris Z. Yao, Zhengfeng Ji and Mingsheng Ying,
> "Control Flow Adaptation: An Efficient Simulation Method For Noisy Quantum
> Networks", [arXiv:2412.08956](https://arxiv.org/abs/2412.08956).

qns-3 is developed at the Research Center for Quantum Software, Department of
Computer Science and Technology, Tsinghua University, by Huiping Lin, Ruixuan
Deng, Chris Z. Yao, Zhengfeng Ji and Mingsheng Ying.

## Requirements

- ns-3.49, which needs a C++23 compiler (g++ 11.1 or later, or clang++ 17 or
  later), CMake 3.25 or later and Python 3.10 or later.
- [ExaTN](https://github.com/ORNL-QCI/exatn), the tensor-network library that
  contracts the tensor networks. ExaTN needs a Fortran compiler and a BLAS and
  LAPACK library. MPI is optional and not used by qns-3.

- Optional: [cuQuantum](https://developer.nvidia.com/cuquantum-sdk) of NVIDIA
  with its library cuTensorNet, an NVIDIA GPU and the CUDA toolkit, for the
  backend that contracts on a GPU. See "Backends".

If ExaTN is not found, ns-3 still configures and builds, without this module.

## Installation

The steps below were tested on Ubuntu 22.04 with gcc, g++ and gfortran 11,
the reference BLAS and LAPACK, CMake 3.31 and ExaTN revision `c528f7e`.

### 1. Build ExaTN

```bash
git clone --recursive https://github.com/ORNL-QCI/exatn.git
cmake -S exatn -B exatn/build -G "Unix Makefiles" \
      -DCMAKE_BUILD_TYPE=Release \
      -DBLAS_LIB=ATLAS -DBLAS_PATH=/usr/lib/x86_64-linux-gnu -DWITH_LAPACK=ON \
      -DEXATN_BUILD_TESTS=OFF \
      -DCMAKE_DISABLE_FIND_PACKAGE_MPI=ON \
      -DCMAKE_DISABLE_FIND_PACKAGE_Python=ON
cmake --build exatn/build -j 8
cmake --install exatn/build
```

ExaTN installs to `~/.exatn` by default. Notes:

- `-DBLAS_LIB=ATLAS` means "the system BLAS": ExaTN links `libblas.so` and
  `liblapack.so` from `BLAS_PATH`. For OpenBLAS use `-DBLAS_LIB=OPENBLAS` and
  the directory that holds `libopenblas.so`.
- Use the Makefile generator. With Ninja the build of ExaTN fails.
- ExaTN bundles Boost through a script that downloads a repackaged Boost
  1.64.0. To use an official Boost 1.64.0 archive instead, unpack it and add
  `-DBOOST_SOURCE=/path/to/boost_1_64_0`.
- The last option skips the Python bindings of ExaTN, which qns-3 does not
  use and which do not build with recent Python versions.

### 2. Add qns-3 to ns-3

```bash
cd ns-3.49/contrib
git clone https://github.com/Dengnifer/qns-3-dev.git quantum
cd ..
./ns3 configure --enable-examples --enable-tests
./ns3 build
```

The configuration prints `Processing contrib/quantum` when ExaTN is found and
`Skipping contrib/quantum` otherwise. If ExaTN is not in `~/.exatn`, pass its
location:

```bash
./ns3 configure --enable-examples --enable-tests -- -DExaTN_DIR=/path/to/exatn
```

### 3. Check the installation

```bash
export OMP_NUM_THREADS=1
./test.py -s quantum
./ns3 run "distillation-nested-adapted-example --nPairs=8"
```

The example prints the exact success probability and fidelity of a nested
distillation of eight Bell pairs:

```text
Probability that all rounds succeed: 0.762455
Fidelity of the distilled pair: 0.776007
```

## Performance: set OMP_NUM_THREADS

ExaTN runs every tensor contraction on all cores unless the environment
variable `OMP_NUM_THREADS` says otherwise. The tensors of a network simulation
are tiny, so starting the threads costs far more than the contraction. On a
128-core server the test suite takes 65 s by default and 0.4 s with
`OMP_NUM_THREADS=1`. Set the variable before you run anything.

## Running on a GPU

The module runs on an NVIDIA GPU in two ways: with the backend
`ns3::CuTensorNetBackend`, which uses cuTensorNet (see "Backends"), or with a
GPU build of ExaTN and the two patches in `patches/`. The results are the
same as on the CPU. For the protocols of this module a GPU does not make a
contraction faster, because the tensors are small. `doc/gpu.md` has the steps
and the measurements.

## Examples

Every example takes command-line arguments; run it with `--help` to see them.

| Example | Protocol | Result |
| --- | --- | --- |
| `teleportation-chain-example` | Teleportation along a chain of nodes | Sampled |
| `teleportation-chain-adapted-example` | Teleportation along a chain of nodes | Exact |
| `entanglement-swap-example` | Entanglement swapping along a chain | Sampled |
| `entanglement-swap-adapted-example` | Entanglement swapping along a chain | Exact |
| `entanglement-swap-adapted-local-example` | Entanglement swapping along a long chain | Exact |
| `distillation-nested-example` | Nested entanglement distillation | Sampled |
| `distillation-nested-adapted-example` | Nested entanglement distillation | Exact |

`examples/netsquid-examples` holds the [NetSquid](https://netsquid.org)
scripts that the paper compares against. They are not part of the build, and
they need two files of the NetSquid installation that this repository may not
redistribute; `examples/netsquid-examples/README.md` says which.

## Backends

A backend stores the quantum state. There are three, and a simulation chooses
one.

| | `ns3::TensorNetworkBackend` | `ns3::CuTensorNetBackend` | `ns3::StabilizerBackend` |
| --- | --- | --- | --- |
| Stores | A tensor network, contracted by ExaTN | A tensor network, contracted by cuTensorNet on a GPU | Stabilizer states |
| States | Any | Any | Stabilizer states, and one of them under Pauli errors: basis states, Bell pairs, Werner pairs, GHZ states |
| Gates | Any | Any | Clifford gates: H, S, CNOT, CZ, SWAP, the Pauli gates, and any matrix that is one |
| Noise | Any, exact | Any, exact | Pauli noise (dephasing, depolarizing): exact for small groups of entangled qubits, sampled for large ones |
| Cost grows with | The size of the tensors of the whole network | The size of the tensors of one group of entangled qubits | The size of the groups of entangled qubits |
| Needs | ExaTN | cuQuantum and an NVIDIA GPU | Nothing |
| Use it for | Arbitrary states; exact protocols that need non-Clifford gates | The same, where a GPU is at hand | Long repeater chains and large networks |

The tensor network backend with ExaTN is the default. To choose another one:

```bash
./ns3 run "entanglement-swap-example --nNodes=64 --ns3::QuantumPhyEntity::BackendType=ns3::StabilizerBackend"
```

```cpp
QuantumNetStackHelper stack;
stack.SetBackend("ns3::StabilizerBackend");          // for this network
Config::SetDefault("ns3::QuantumPhyEntity::BackendType",
                   TypeIdValue(StabilizerBackend::GetTypeId()));   // or for every network
```

The two tensor network backends take the same input and give the same
results. `ns3::CuTensorNetBackend` is part of every build but only works when
ns-3 was configured with the location of cuQuantum:

```bash
./ns3 configure --enable-examples --enable-tests -- -DCUTENSORNET_ROOT=/path/to/cuquantum
export CUDA_VISIBLE_DEVICES=0        # the GPU to use
./ns3 run "entanglement-swap-example --nNodes=64 --ns3::QuantumPhyEntity::BackendType=ns3::CuTensorNetBackend"
```

If cuTENSOR or the CUDA toolkit are installed elsewhere, add
`-DCUTENSOR_ROOT=...` and `-DCUDAToolkit_ROOT=...`. Without cuQuantum, choosing
the backend stops the simulation with a message that says what is missing.

When the stabilizer backend is given a state or a gate that it cannot hold,
such as a Toffoli gate, it stops with a message that says so. It never
approximates. Where both backends apply they give the same results: a chain of
64 nodes yields the fidelity 0.253238 on both, in 6.7 s on the tensor network
backend and in 0.2 s on the stabilizer backend. Driven directly, without a
classical network, the stabilizer backend swaps entanglement along a million
Bell pairs in 14 s.

Every example runs on the two tensor network backends.
`entanglement-swap-example`, `entanglement-swap-adapted-example`,
`entanglement-swap-adapted-local-example` and `distillation-nested-example`
also run on the stabilizer backend. The teleportation examples teleport a
state that is not a stabilizer state, and `distillation-nested-adapted-example`
uses Toffoli gates, so these need a tensor network backend.

## Writing a simulation

A simulation script builds a classical ns-3 network, turns its nodes into
quantum nodes, links them with quantum channels, and installs quantum
applications:

```cpp
// What to report when the protocol has finished.
static void
Report(Ptr<QuantumPhyEntity> qphyent, Ptr<const QuantumApplication> app)
{
    const double probability = qphyent->PostSelect("Alice", "Flag", 1); // condition on success
    std::cout << probability << " " << qphyent->CalculateFidelity({"A0", "B0"}) << std::endl;
}

// In main():
NodeContainer nodes;
nodes.Create(2);
// ... install devices, the Internet stack and addresses as in any ns-3 script ...

QuantumNetStackHelper stack;
Ptr<QuantumPhyEntity> qphyent = stack.Install(nodes, {"Alice", "Bob"});

QuantumChannelHelper link;                                  // the quantum channel
link.SetChannelAttribute("Delay", TimeValue(MicroSeconds(100)));
link.SetChannelAttribute("ErrorModel",
                         PointerValue(CreateObjectWithAttributes<DepolarizingErrorModel>(
                             "Fidelity", DoubleValue(0.95))));
link.Install(nodes);
qphyent->GetQuantumNode("Alice")->SetMemoryDephasing(Seconds(20));    // memory noise

DistillationNestedAdaptedHelper helper(qphyent, "Alice", "Bob");
const std::vector<std::string> aliceQubits{"A0", "A1"};
const std::vector<std::string> bobQubits{"B0", "B1"};
helper.SetAttribute("SrcQubits", AttributeContainerValue<StringValue>(aliceQubits));
helper.SetAttribute("DstQubits", AttributeContainerValue<StringValue>(bobQubits));
helper.SetAttribute("FlagQubit", StringValue("Flag"));
ApplicationContainer apps = helper.Install();
DistillationNestedAdaptedHelper(qphyent, "Bob").Install();    // Bob's half of each round
apps.Get(0)->TraceConnectWithoutContext("Finished", MakeBoundCallback(&Report, qphyent));

Simulator::Run();
Simulator::Destroy();
```

The applications run protocols; they do not decide what to measure. Every
application fires the trace source `Finished` when its protocol ends, and the
script reads what it wants from `QuantumPhyEntity` at that moment:
`PeekDensityMatrix`, `CalculateFidelity`, `PostSelect`, `Measure`.

A quantum channel is both things that the name means. It is an ns-3
`Channel` between two `QuantumNetDevice` objects: a qubit that one node sends
arrives at the other after the `Delay`, and belongs to nobody on the way. And
it is a channel of quantum information, a map on the state of the qubit: its
`ErrorModel` gives the noise for the time of flight. Memory noise and gate
noise belong to the node; a qubit gets the memory noise for the time it has
waited when it is next used or read.

To write a new protocol, derive an application from `QuantumApplication` and
operate on qubits through `QuantumPhyEntity`. A classical message is a
`QuantumProtocolHeader`, which carries bits and names; send it with
`SendMessage` and receive it in `HandleMessage`. Schedule the steps of the
protocol with `Schedule`, so that stopping the application cancels them. A
protocol that needs entanglement asks the Bell pair service of its node, as a
transport protocol asks IP, and its peer acts when the qubit has arrived:

```cpp
SendMessage(QuantumProtocolHeader({outcomeZ, outcomeX}));   // two measurement outcomes
DistributeEpr({"A0", "B0"});   // keep A0, send B0 to the peer application
// In the peer application: run when its node has B0
ScheduleWhenOwned(GetOwner(), {"B0"}, &MyApplication::Proceed, this);
```

An application holds the qubits that it creates, receives or takes until it
calls `NotifyFinished`; another protocol of the node that waits for one of
them with `ScheduleWhenOwned` runs then.
`model/teleportation-source-application.cc` is a short example of a sampled
protocol and `model/teleportation-adapted-application.cc` of its exact
counterpart.

To follow what a simulation does, turn on the logs of the state operations:

```bash
NS_LOG="QuantumBackend=info:QuantumPhyEntity=info|logic" ./ns3 run teleportation-chain-adapted-example
```

## Documentation

- `doc/quantum.rst` describes the model, its scope and its limitations, in the
  format of the ns-3 model library.
- `CHANGES.md` lists the changes between versions, including how to update
  scripts written for the version that accompanied the paper.
- `doc/decisions.md` records the design decisions and the reasons for them.
- `doc/gpu.md` explains how to run on a GPU.
- `CONTRIBUTING.md` lists the checks and the rules for a change.
- The headers carry Doxygen comments for every class and method.

To cite qns-3, see `CITATION.cff`.

## Development

```bash
./test.py -s quantum                                # tests
./test.py -e teleportation-chain-adapted-example    # one example as a test
contrib/quantum/utils/check-clang-tidy.sh           # clang-tidy with the checks of ns-3
contrib/quantum/utils/check-doxygen.sh              # Doxygen warnings, as ns-3 finds them
```

Every push runs `.github/workflows/ci.yml`. It builds ExaTN and ns-3 with the
module in a clean Ubuntu 22.04 container, runs the tests and the examples,
also under the sanitizers of GCC and with other random seeds, and checks the
coding style, clang-tidy and Doxygen. `CONTRIBUTING.md` has the full list,
and says what the CI cannot check: the code that needs a GPU.

## License

qns-3 is free software under the GNU General Public License version 2; see
`LICENSE`.
