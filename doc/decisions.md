# Design decisions

This file records why the module is built the way it is. Each entry says what
was decided, why, and what was rejected. Add an entry when you make a decision
that a later reader could not guess from the code.

## Structure

### 1. A quantum node is an object attached to a normal node

`QuantumNode` derives from `Object` and is aggregated to an `ns3::Node`:
`node->GetObject<QuantumNode>()`, `quantumNode->GetNode()`.

- Why: this is how ns-3 extends a node (`Ipv4`, `MobilityModel` and so on are
  aggregated). Any topology helper can create the nodes, and a node of another
  module can become a quantum node.
- Rejected: `class QuantumNode : public Node`, created by `QuantumPhyEntity`
  (the original design). Scripts then had to take their nodes from the quantum
  module.

### 2. One global quantum state, local interfaces

`QuantumPhyEntity` holds the density matrix of all qubits of the network. A
node acts on it through its owner name, and every operation checks that the
owner holds the qubits.

- Why: entangled qubits on different nodes have no separate states, and an
  exact simulation needs the joint state.
- Rejected: one state per node.

### 3. The state is behind a backend interface

`QuantumBackend` is the interface to the stored quantum state. The entity
`QuantumPhyEntity` is its only user, and scripts and applications talk to the
entity. Only `model/tensor-network-backend.cc` includes ExaTN, and only
`model/cu-tensor-net-backend.cc` includes cuTensorNet. See decisions 18 to 21
and 32 for the backends.

- Why: a backend can be added or replaced without touching the protocols.
  ExaTN headers also define macros and compiler flags that break ns-3
  headers.

### 4. Names, not handles

Qubits, owners, gates and services are named by strings. Owners are looked up
in the `QuantumPhyEntity`.

- Why: names appear in logs and in classical messages, and the protocols of
  the paper are written with them.
- Rejected: the ns-3 `Names` service for owners. It is global to the process,
  so two networks in one program (as in the tests) could not both have an
  "Alice".

## Configuration and results

### 5. Settings are attributes with units

Delays, coherence times and fidelities are attributes of type `Time` or
`double`, with defaults. They replace the `#define` constants.

- Why: a script or the command line can change them without editing the
  library, and a `Time` cannot be read in the wrong unit.

### 6. Applications do not compute results

Every application fires the trace source `Finished`. The script connects to it
and reads what it wants from `QuantumPhyEntity` (a fidelity, a density matrix,
a success probability).

- Why: what counts as the output of a protocol depends on the experiment.
- Rejected: `GetOutput()` on each application, and results printed to the log.

### 7. Examples run until the protocol reports

The report function calls `Simulator::Stop()`. There is no fixed stop time.
If the protocol never reports, the events run out, and the example says that
the protocol did not finish.

- Why: a fixed stop time must be recomputed whenever a delay changes.

## Protocols

### 8. Applications hold socket addresses; helpers resolve names

An application has the attributes `Remote` (address and port of its peer) and
`Local` (address and port it receives on), like `SourceApplication` and
`SinkApplication` of ns-3. A script may set them directly. The helpers are
written in terms of owner names and service names, and turn them into
addresses when they install the application: both ends ask
`QuantumNode::GetServicePort(name)` and get the same port.

- Why: this is the ns-3 convention. The names stay in the helpers, where ns-3
  puts convenience, and no application looks into another node while the
  simulation runs. The result does not depend on the order of the `Install`
  calls.
- Consequence: the nodes need their IP addresses before a quantum application
  is installed, as for `UdpEchoClientHelper`.
- Rejected: a port counter (`AllocPort`, `GetNextPort() - 1`), which made a
  helper guess the port its peer would get. Also rejected, after a first
  attempt: resolving an owner name and a service name at the moment a message
  is sent. That worked, but it is not how ns-3 applications name a peer.
- The attribute `PeerOwner` of today is something else: it names the node for
  the quantum side of a protocol (decision 28). Messages still go to `Remote`.
- Not from ns-3: the port registry itself. In ns-3 the script chooses port
  numbers; here `GetServicePort` chooses them, because one node can run
  several instances of a protocol and each needs its own port.

### 9. Bell pair distribution is one protocol object per node

`DistributeEprProtocol` is aggregated to every node. An application calls
`GetEprProtocol()->DistributeEpr(dstOwner, epr)`.

- Why: this is how ns-3 protocols are reached (`node->GetObject<Ipv4>()`).
- It sends the second qubit through the quantum device that links the node to
  the destination (decision 24), with a packet that names the two qubits. It
  uses no classical network. An earlier version announced the qubit by a UDP
  message on a fixed port; the qubit then "arrived" when the message did.
- Rejected: one pair of applications for every ordered pair of nodes, found
  through a map in `QuantumPhyEntity`. That installed n² applications.

### 10. Classical messages are ns-3 headers

A classical message is a packet with a `QuantumProtocolHeader`, which carries
a list of bits (measurement outcomes, a verdict) and a list of names (qubits,
owners). An application sends and receives them on one UDP socket. The
packet that travels with a qubit carries the same header.

- Why: ns-3 protocols put their data in `Header` subclasses, so that a
  packet can be printed, traced and checked.
- Rejected, after a first version: text with a delimiter between the fields.
  A name could then not contain the delimiter.
- One header for all protocols, as `SeqTsHeader` serves several ns-3
  applications, not one header per protocol: the messages differ only in how
  many bits and names they carry.

### 11. Helpers derive from `ApplicationHelper`

Each protocol has a helper whose constructor sets the attributes that the
roles of the protocol share. Two helpers (`EntanglementSwapAdaptedHelper`,
`EntanglementSwapAdaptedLocalHelper`) set nothing beyond the type. They are
kept: two examples and the tests install through them, and every protocol is
then installed the same way.

## Physics

### 12. A noise model returns an operation for an elapsed time

`QuantumErrorModel::GetOperation(elapsed)` returns a `QuantumOperation`, a
mixture of gates. `QuantumPhyEntity` applies memory noise to a qubit before
every gate, controlled gate and measurement on it, and when its state is read
(decision 27).

- Why: the exact protocols and the sampled protocols then see the same noise.
  Before, the controlled corrections skipped it.

### 13. Random numbers come from ns-3 streams

Measurement outcomes use an ns-3 random variable stream, so `--RngRun` and
`AssignStreams` apply.

## Performance

### 14. The module chooses the contraction order

`Contract()` and every query use the optimizer "auto". It builds three
orders, the order of creation and two greedy orders, counts the
multiplications of each, and gives the cheapest to ExaTN.

- Why: ExaTN's own search took far longer than the contraction itself: 242 s
  for the exact swapping chain of 64 nodes, which now takes 0.3 s. A sampled
  chain of 16 nodes went from more than 580 s to 0.7 s.
- Why three orders: none is best everywhere. The order of creation wins on the
  chain with local flags, one greedy order on distillation, the other on
  swapping and teleportation.
- Rejected: an order chosen by each application ("ascend", or "distill" with
  `Checkpoint()` calls). The application had to know how the engine works, and
  "auto" finds an order at least as cheap in every case measured. "distill"
  and `Checkpoint()` were removed; "ascend" remains as a name because it is
  one of the three candidates.

### 15. The thread count is a hint, not a setting

When `OMP_NUM_THREADS` is not set on a machine with more than four cores, the
module prints one line that recommends `OMP_NUM_THREADS=1`.

- Why: ExaTN reads the variable when the process starts, so the module cannot
  set it. One thread was more than 100 times faster in our runs, because the
  tensors of a network simulation are small.

### 16. ExaTN stays for now

ExaTN has had no commits since 2023, needs Fortran and an old Boost, and
supports NVIDIA GPUs only. It stays because it works: the module passes on
CPU and, with the two patches in `patches/`, on a GPU (`doc/gpu.md`). The GPU
is not faster, because the tensors are far too small.

- Why patches and not a fork of ExaTN: the changes are five lines, and a fork
  would be one more repository to keep.
- cuTensorNet (NVIDIA cuQuantum) is now a second tensor network backend next
  to ExaTN, not a replacement; see decision 32.

## Backends

### 18. Two backends, chosen the ns-3 way

`QuantumBackend` is an abstract `ns3::Object`. `TensorNetworkBackend` takes
any state and gate; `StabilizerBackend` takes Clifford gates and Pauli noise
and scales to large networks. `QuantumPhyEntity` creates the one named by its
attribute `BackendType`, as `TcpL4Protocol` creates the congestion control
named by `SocketType`. `QuantumNetStackHelper::SetBackend(type, attributes...)`
does the same for one network, as `PointToPointHelper::SetQueue` does.

- The public methods of the interface check arguments and log, and call
  private virtual `Do` methods, as `PropagationLossModel::CalcRxPower` calls
  `DoCalcRxPower`. The rule that picks a measurement outcome from a random
  sample is in the base class, so both backends pick the same outcome.
- `Contract(optimizer)` became `Compact()`: "simplify the stored state" means
  something for every backend, a contraction order does not.
- Rejected: a compile-time switch between backends, and a backend that is not
  an `Object`. Neither can be chosen from the command line.

### 19. Our own stabilizer backend, not Stim

Stim is the fastest stabilizer simulator for one large circuit run many
times. A network simulation asks for something else, so the backend is
written for it, in about 1400 lines without a dependency:

- **Blocks.** The state is a list of independent blocks of entangled qubits.
  The cost of an operation is that of its block. Stim keeps one table for all
  qubits, whose size grows with the square of their number. With all qubits
  of a swapping chain alive at once, as the memories of a network are, Stim
  1.16 takes 3.9 s for 1,000 pairs, 106 s for 3,000, and did not finish
  10,000 in ten minutes; this backend takes 0.011 s, 0.04 s and 0.1 s, and
  14 s for a million.
- **Mixed states.** A block may have fewer generators than qubits, so
  discarding a qubit is exact. Stim holds pure states only.
- **Names.** Qubits are created and discarded by name during a simulation.
- What Stim does better: when the same circuit is rewritten to reuse four
  qubits, Stim runs a million swaps in 7.7 s, as fast as this backend; one
  very large entangled block, such as a big error-correcting code, is faster
  in Stim; and Stim can draw thousands of samples of one circuit at once.
- Rejected: wrapping Stim. It would add a dependency and keep none of the
  three properties above.

### 20. Pauli noise is exact in small blocks and sampled in large ones

A Pauli error flips the signs of the generators it anticommutes with, and
nothing else. A block with r generators therefore stores the probability of
each of its 2^r sign patterns, and Pauli noise mixes them. This is the exact
density matrix: one run gives the exact fidelity, where a sampling simulator
needs many runs. Beyond `MaxExactGenerators` a block draws one pattern and
continues as a sample.

- Why: exact results are the point of this simulator, and the groups of
  entangled qubits of a network are small, so the table is small.
- The tests rely on it: both backends must agree to 1e-9 on network
  protocols with noise, which is a much stronger check than a statistical
  one.

### 21. A backend refuses what it cannot hold

The stabilizer backend recognizes gates and states from their matrices. A
matrix that is a Clifford gate is accepted, whatever its name; a Toffoli gate
or a state that is not a stabilizer state stops the simulation with a message
that names the tensor network backend.

- Why: a silent approximation would give wrong numbers that look right.

## ns-3 conventions

### 23. The design is checked against ns-3 itself

The module was compared with the documentation and the source of ns-3.49,
point by point; `CHANGES.md` lists what was changed and the ns-3 class or
sentence it follows. Three rules came out of it:

- An application schedules the steps of its protocol with
  `QuantumApplication::Schedule`, and stopping it cancels the steps that have
  not run, as `UdpEchoClient::CancelEvents` does.
- An application reaches the quantum state through its node, as it reaches a
  socket, not through an attribute that every application repeats.
- A value given to a constructor is also a read-only attribute, as the
  `SystemId` of `Node` is. A list of names is an `AttributeContainerValue`.

Names follow the ns-3 coding style, which asks for no abbreviations, one
class per file named after it, and the suffix of the base class:

- An application is `<Protocol><Role>Application` in
  `<protocol>-<role>-application.h`: `TeleportationSourceApplication`, where
  the paper's code had `TelepSrcApp` in `telep-app.h`. "Telep", "EntSwap" and
  "Distill" became "Teleportation", "EntanglementSwap" and "Distillation";
  "Src" and "Dst" became "Source" and "Destination"; "Adapt" became "Adapted";
  "Lin" became "Chain". `CHANGES.md` has the full table.
- A noise model is `<Mechanism>ErrorModel`, as `RateErrorModel` is in ns-3:
  `TimeDephasingErrorModel`, `GateDephasingErrorModel`,
  `DepolarizingErrorModel`. The entity names its defaults by role, because any
  model can be plugged in: `DefaultMemoryErrorModel`, `DefaultGateErrorModel`,
  `DefaultChannelErrorModel`.

Kept on purpose although ns-3 does it differently:

- The two warnings of the tensor network backend go to `std::cerr`, not to
  `NS_LOG_WARN`: logging is compiled out of optimized builds, where the
  warnings matter most (decision 15).
- `ExaTN_DIR` names the location of ExaTN. That is the name CMake itself
  uses for a library that ships a package file; `NS3_WITH_...` is for
  libraries that do not.

## Tests

### 17. Tests compare with formulas, and exact with sampled

Each protocol is checked against a closed formula (Werner-state swapping, the
Bell-diagonal distillation recurrence), and its exact variant against its
sampled variant.

### 22. Tests are network scenarios

A test is a network protocol with nodes, channels, noise and timing:
teleportation, a repeater chain, purification, a star network. The two
backends are compared on such scenarios, not on random circuits.

- Why: this is a network simulator. A random circuit says little about what
  a user runs, and a failing one is hard to read.

## Physical layer

### 24. A quantum channel is an ns-3 channel and a quantum channel

"Channel" means two things. In ns-3 it is the medium between net devices. In
quantum information it is a completely positive trace-preserving map.
`QuantumChannel` is both: it derives from `ns3::Channel` and links two
`QuantumNetDevice` objects; a qubit sent into it arrives after the attribute
`Delay`, and on arrival it has undergone the map that the attribute
`ErrorModel` gives for the time of flight.

- Why do it at all: before, a channel was a pair of owner names. A Bell pair
  "arrived" when a classical message said so, the delay of a link was an
  attribute of an application (`EprInterval`), and the noise of a link was
  stored in the entity. A link now owns its delay and its noise, as in ns-3,
  and this was the largest part of the module that did not follow ns-3.
- Why one class for both meanings: the two fit. The ns-3 channel decides when
  the qubit arrives; the map says in what state. A user who knows either
  meaning finds what they expect.
- The classical case is a special case: for qubits in the computational
  basis, a channel with `BitFlipErrorModel` is a binary symmetric channel,
  which is what `RateErrorModel` is for bits, and dephasing does nothing. A
  test checks this on both backends.
- What does not carry over from ns-3: a qubit cannot be copied, so a quantum
  channel has two ends and never broadcasts; and the state of the qubit stays
  in `QuantumPhyEntity`, because it may be entangled with qubits elsewhere.
  The channel moves the right to act on the qubit.
- A qubit in flight is in no memory. Nobody can act on it or read it, not even
  the simulator's own owner. A step that needs it waits (decision 28).
- Not modeled: loss of a qubit, a channel between more than two devices, and
  the source of pairs (a node creates a pair in no time).

### 25. A quantum device is a `NetDevice` that carries no packets

`QuantumNetDevice` derives from `NetDevice`, so `Node::AddDevice`,
`NetDeviceContainer`, `Channel::GetDevice` and traces work as for any device.
Its `Send` returns false, it has no address, and it is not a link of the
classical network.

- Why: ns-3 does the same for a device that is not a network interface:
  `NonCommunicatingNetDevice` of the spectrum module (a microwave oven, a
  wave-form generator) implements the interface with stubs.
- `QuantumChannelHelper::Install(a, b)` creates the channel and the two
  devices, as `PointToPointHelper` does.
- Rejected: a quantum device that is no `NetDevice`. The node could then not
  list it, and helpers and traces would need their own containers.

### 26. The object that causes the noise holds the model

A `QuantumNode` holds its memory noise model and its gate noise models
(attributes `MemoryErrorModel`, `GateErrorModel`); a `QuantumChannel` holds
its `ErrorModel`. `QuantumPhyEntity` holds only the three defaults.

- Why: in ns-3 the device holds its `ReceiveErrorModel` and the channel its
  loss model. Before, the entity kept maps from owner and channel to model.

### 27. Memory noise is applied when a qubit is used or read

A qubit gets the memory noise for the time it has waited when it is next
used: by a gate, by a measurement, when it is sent, or when a script reads its
state (`PeekDensityMatrix`, `CalculateFidelity`).

- Before: `Measure` applied memory noise to every qubit of the network, so
  one measurement cost time in proportion to the size of the network, and a
  qubit that was never measured near, or read at the end, missed noise.
- Why this is correct: memory noise acts on single qubits, and noise on one
  qubit commutes with any operation on other qubits. Applying it late gives
  the same state as applying it at every step.
- Why noise at reading: a result should be the state at the time it is read.
  A pair that waited for a second has dephased for a second, whether or not a
  gate touched it in between.
- Consequence: results that are read some time after the last gate are lower
  than before. `entanglement-swap-adapted-example` with 8 nodes now prints
  what the closed formula gives for its timing.
- Rejected: updating all qubits at every event (the cost again grows with the
  network), and a separate "flush" call that scripts would have to remember.

### 28. Applications name their peer and act when qubits arrive

An application has the attribute `PeerOwner`, the owner name of the node it
works with. It asks the Bell pair service for a pair with that node, and the
node finds the device that leads there (`QuantumNode::GetDeviceTo`). A step
that needs a qubit from elsewhere is scheduled with
`QuantumApplication::ScheduleWhenOwned(owner, qubits, ...)` and runs when the
owner holds the qubits.

- Why: an ns-3 application names a peer, not a channel; the layers below find
  the way. Before, every application had a `QuantumChannel` attribute and
  read both owner names from it.
- Why wait for arrival: a classical message can overtake the qubit it is
  about. Before, `DistillationNestedAdaptedApplication` waited a fixed
  `EprInterval` and aborted when that was too short. The attribute is gone;
  the channel sets the pace.
- Helpers take owner names: `TeleportationSourceHelper(qphyent, "Alice",
  "Bob")`.

### 33. A step that waits for qubits is an event of its application

`QuantumPhyEntity` fires the trace source `Store` when a qubit enters a
memory. A `QuantumApplication` that has waiting steps then schedules one
check on its own node, with `Simulator::ScheduleWithContext`. The check tests
each condition right before it runs the step. The ready steps of one
application run in that one event, in the order in which they were
scheduled; between applications, the order is that of their check events.

- First version: the condition was tested inside the event that changed the
  ownership, and the step was scheduled at once. A node that creates a pair
  and sends one half in the same event holds both qubits in between, so an
  application could be started for a qubit that was already leaving.
- Second version: `QuantumPhyEntity::WhenOwned` kept the waiting steps of all
  applications and ran them from one event of the entity. A step then ran in
  the context of whichever node had caused the check, the physical layer ran
  code of the applications, and it needed cancel flags and a reference count
  to forget the steps of applications that had stopped.
- Why an event of the application: in ns-3 the events of a node run in the
  context of that node, and a lower layer tells an upper layer that something
  happened; the upper layer decides what to do.
- As in ns-3: a channel delivers to a node with `ScheduleWithContext`
  (`SimpleChannel::Send`); `PointToPointNetDevice` keeps the callbacks for a
  link change in a `TracedCallback`.

### 34. A memory model must add up over time

`QuantumErrorModel::IsTimeAdditive()` says whether waiting for s and then for
t gives the noise of waiting for s + t. `QuantumPhyEntity` refuses any other
model as the noise of a memory.

- Why: decision 27 applies memory noise whenever a qubit is used or read. The
  result is independent of how often that happens only for such a model. A
  model that ignores the duration (`DepolarizingErrorModel`,
  `BitFlipErrorModel`) added one full error at every reading.
- Why a pure virtual function: whoever writes a noise model must answer the
  question, and the compiler asks it.
- Rejected: leaving it to the documentation. The mistake changes results
  without any sign.

### 35. One record per qubit, kept by the entity

`QuantumPhyEntity` has one record per qubit: its owner (none while it crosses
a channel), the time up to which it has its memory noise, and its memory
model. The `QuantumMemory` of a node lists the same qubits for a simulation
to read; only the entity changes it.

- Before: three maps with the same key, the memories, and a set of qubits in
  flight. `PartialTrace` updated none of them.
- Why read-only for a simulation: `QuantumNode::AddQubit` let a script put any
  qubit into the memory of any node, past the ownership check that keeps
  operations local.

### 36. The backend is created at first use

`QuantumPhyEntity::GetBackend()` creates the backend that `BackendType` names
when it is first needed.

- Before: the constructor created it, and `QuantumNetStackHelper::SetBackend`
  replaced it. A simulation on the stabilizer backend still started ExaTN,
  which on a GPU build reserves memory on every visible card.
- `BackendType` can now also be set on an existing entity, until the backend
  exists; after that it stops with a message.

### 37. The Bell pair service shares the quantum device

`DistributeEprProtocol` listens to the `Rx` trace source of the devices and
puts a packet tag on its packets. It learns of the devices from
`Node::RegisterDeviceAdditionListener`, which reports the devices a node has
and those it gets later.

- Before: it set the receive callback of the device, which has one slot, and
  read every packet as its own message.
- Why a trace sink: a trace source takes any number of sinks, so the receive
  callback stays free for the simulation.
- Why a tag: `SimpleNetDevice` of ns-3 also marks its packets with a tag of
  its own (`SimpleTag` in `simple-net-device.cc`).
- The tag also carries the port of the application that the qubit is for
  (decision 44).
- Not done: a protocol number for `QuantumNetDevice::SendQubit`, as
  `NetDevice::Send` has. It would be the full ns-3 answer once more than one
  protocol sends qubits.

## A second tensor network backend

### 32. cuTensorNet is added next to ExaTN, and a simulation chooses

`CuTensorNetBackend` takes the same states, gates and noise as
`TensorNetworkBackend` and contracts with cuTensorNet on a GPU. ExaTN is not
replaced. A simulation chooses between the two as between any backends, with
`--ns3::QuantumPhyEntity::BackendType=ns3::CuTensorNetBackend` or
`QuantumNetStackHelper::SetBackend`.

- Why a backend and not an option of `TensorNetworkBackend`: `BackendType` is
  how a simulation already chooses how the state is stored, and the examples
  need no change to use it.
- The class is part of every build. cuQuantum is optional at configuration
  (`-DCUTENSORNET_ROOT=...`); in a build without it, choosing the backend
  stops with a message that says what to do. A build without a GPU therefore
  still compiles the bookkeeping of the backend, and its tests are skipped
  where no GPU is visible (`CuTensorNetBackend::IsAvailable`).
- The module chooses the contraction order, as in decision 14, and hands it to
  cuTensorNet. Measured with cuTensorNet 2.6 on an RTX 4090, a chain of 41
  small tensors: 22 ms per contraction with cuTensorNet's own search, of which
  the search is 18 ms, and 3 ms with our greedy order. cuTensorNet's search
  is made for networks whose contraction takes seconds.
- The network is kept in blocks, one per group of qubits that may be
  entangled, and a query contracts its block only. A block of at most
  `MaxDenseQubits` qubits is replaced by the tensor that the contraction gave.
  Without this, every measurement would contract the whole history of the
  network again, and each contraction costs a GPU call. This needs normalized
  states: a block that a query does not touch is assumed to have trace one.
- The network is our own structure (tensors with mode labels), which is what
  cuTensorNet takes. `TensorNetworkBackend` keeps the network inside ExaTN's
  classes and was left as it is: it is verified, and two independent
  implementations that agree to 1e-9 on every network scenario check each
  other.
- What the GPU gives: nothing for the protocols of this module, whose tensors
  are tiny; starting CUDA costs most of a second. The sampled chain of 64
  nodes is eight times faster than on the ExaTN backend, but because of the
  blocks, not because of the GPU.
- Rejected: replacing ExaTN (the user asked for a choice, and cuTensorNet
  runs on NVIDIA GPUs only); cuTensorNet's own path search (see above); a CPU
  fallback inside this backend (the ExaTN backend is the CPU engine).

## Names

### 29. Constants live in the class or struct they belong to

`QuantumGate::CNOT`, `QuantumMatrix::PAULI_X`, `QuantumState::BELL`,
`QuantumService::TELEPORTATION`, `QuantumPhyEntity::SIMULATOR_OWNER`.

- Why: ns-3 uses no project prefix inside its namespace and puts a constant
  into the class that uses it. Before, the constants were `QNS_GATE_PREFIX +
  "CNOT"`-style globals, and the owner that may touch every qubit was named
  "God". "Simulator" says what it is: the simulator itself, not a party of
  the protocol.

### 30. Example programs are named after the classes they show

`teleportation-chain-example`, `entanglement-swap-adapted-example`,
`distillation-nested-adapted-example`, and so on: no abbreviations, as for the
classes (decision 23).

### 31. NetSquid files are not redistributed

`examples/netsquid-examples` keeps the two scripts written for the paper. The
two files that were modified copies of NetSquid's own examples are removed;
its `README.md` says where to get them.

- Why: they are under the NetSquid end user licence, which a GPL repository
  cannot pass on. They are still in the history of the repository; rewriting
  the history is a separate decision.

## Engineering

### 38. A test holds for every random seed

A test never expects a random outcome. Where a protocol can fail, each run is
checked for the outcome it had, and the number of successes over many runs is
compared with the exact probability, with five standard deviations allowed.
The CI runs the suite with ten other values of `RngRun`.

- Before: the sampled nested distillation was run once and expected to
  succeed. It did with the default seed, and failed with 4 of 40 others.
- Why not fix the seed in the test: the test would pass, and would still not
  check the branch that the seed does not take.

### 39. The checks are scripts of the module, and the CI runs them

`utils/check-clang-tidy.sh` and `utils/check-doxygen.sh` are what a developer
runs and what `.github/workflows/ci.yml` runs. The CI also builds with the
sanitizers of GCC and runs the tests and the examples under them.

- Why: a check that is run by hand is run when someone remembers. The
  Doxygen comments of this module were written for three rounds without
  Doxygen ever reading them.
- Doxygen is run on the whole ns-3 tree, as `doc/doxygen.warnings.report.sh`
  of ns-3 does, without HTML output. A run on the module alone reports the
  functions inherited from ns-3 as undocumented, because it cannot see where
  they are documented.
- What the CI cannot check: the code that needs a GPU. `CONTRIBUTING.md` says
  how to check it by hand.
- Rejected: a coverage threshold in the CI. `utils/coverage.py` reports the
  coverage; a number to reach invites tests written for the number.

## Event flow

### 40. One step of a protocol is one event

A step is a function of the application that does everything the node does
at that moment: for example the two gates and the two measurements of a Bell
measurement, and the message with the outcomes.

- Before: a step was a list of events for the same time, one per gate
  (`ScheduleNow(&QuantumPhyEntity::ApplyGate, ...)`), up to six per repeater.
  The gates ran in the right order only because ns-3 runs events of the same
  time in the order in which they were scheduled, and an event of another
  node could run between two gates of one operation.
- As in ns-3: an application schedules a function of its own for each thing
  it does, as `UdpClient` schedules `UdpClient::Send`.
- An application still schedules a function of another object for a later
  time, as a channel schedules the `Receive` function of a device.

### 41. A step starts from what it depends on

| Step | Depends on | Started by |
| --- | --- | --- |
| Bell measurement of a sender or a repeater | its own two qubits | a time of its own, or `ScheduleWhenOwned` when one of the two comes from a neighbor |
| Correction at a receiver | the outcomes and the qubit | the message, then `ScheduleWhenOwned` |
| Bob's half of a distillation round | Alice's outcome and his two qubits; the rounds that the round builds on | the message, then `ScheduleWhenOwned`; one round at a time, in the order of the messages |
| Next hop of a chain of teleportations | the corrected qubit of the hop before it | `ScheduleWhenOwned`: the node has the qubit and the protocol that corrects it has finished (decision 44) |
| Reading a result | the end of the protocol | the `Finished` trace source |

- A fixed time starts a step only where the step depends on nothing outside
  the node: `LocalOperationDelay`, `StepInterval`.
- Before: `teleportation-chain-example` started hop i at i times
  `hopInterval`. With an interval shorter than a hop, a node measured a qubit
  that was not corrected yet and the result was wrong without an error.
- `QuantumApplication::IsFinished()` replaces the `IsDone()` of the two
  distillation applications.

### 42. A check stays where a mistake of the user arrives; a fallback goes

Removed, because another check or ns-3 already covers the case:

- the search for devices at every `DistributeEpr` call (decision 37);
- the stop time of one hour in the examples (decision 7);
- the reserved prefix `ancilla#`: the backend refuses a name that exists,
  and `AllocAncillaQubit` says which names a script must not use;
- a qubit that is discarded on its way and then does not arrive:
  `PartialTrace` refuses it, as every other operation does;
- the default noise models filled in after construction: they are the
  initial values of the attributes, as `OnOffApplication` does for `OnTime`.
  A default that a script sets to null is refused where it is needed, in the
  one function that picks between the model of a node or a channel and the
  default;
- the same check in two places: for a quantum node, in three functions of
  `QuantumApplication`; for the far end of a channel, in the device and in
  the channel; for an open socket, in the application and in the messenger;
- `QuantumMessenger` with two sockets: the application has one socket;
- `QuantumMemory::RemoveQubit` that returned false for a missing qubit; the
  number of names in a packet of the Bell pair service; the reset of the
  plan of `DistillationNestedAdaptedApplication` at each start.

Kept, because nothing else catches the mistake: the checks of ownership, of
names and sizes that a script passes in, of messages that arrive from the
network, of the noise model of a memory, of a result that is read after
`Simulator::Destroy()`, and of counters that would overflow without a sign.

Added, because the mistake had no check at all: a classical message that the
socket refuses to send (no route, or addresses of different kinds) stopped
nothing, and the protocol waited forever.

A stop is tested the way ns-3 tests its own fatal errors, for example in
`command-line-test-suite.cc`: an `ExampleAsTestCase` runs a program that makes
the mistake, here `quantum-refusal-example`, and compares what it prints with
a `.reflog` file. These tests are a suite of their own, `quantum-refusal`,
which the build includes only when the examples are built, as ns-3 does with
its own suites of this kind.

### 44. A qubit of a node is in use by one protocol, from its first moment

A qubit that is in the memory of a node is not always ready: Bob's qubit of a
teleportation arrives before the outcomes that correct it. So every qubit of
a node is in use by one protocol, which holds it, and it gets its holder in
the event in which it enters the memory:

| How the qubit reaches the protocol | Who makes the protocol its holder |
| --- | --- |
| The protocol creates it | The entity, for the protocol that is acting (`QuantumPhyEntity::SetActor`) |
| It is sent to the protocol: `QuantumApplication::DistributeEpr` sends the second qubit of a pair to the peer application | The Bell pair service of the node at which it arrives (`DistributeEprProtocol::DistributeEprTo`, `Bind`) |
| A waiting step of the protocol takes a free qubit | `QuantumApplication::ScheduleWhenOwned`, when the step runs |

A protocol holds its qubits until it finishes (`NotifyFinished`), sends them
away or discards them. `ScheduleWhenOwned` runs a step when the node has the
qubits and no other protocol holds them. A protocol writes no code for any
of this.

- Why on the qubit: what the next protocol depends on is the qubit, and the
  node knows the state of its own qubits. Nothing crosses the network without
  a message, and a script names only qubits.
- Why from the first moment, and why a pair is sent to an application: this
  is what the stacks that run on hardware do. In the link layer protocol of
  Dahlberg et al. (SIGCOMM 2019) the memory manager allocates a qubit to a
  request, and the reply carries a "Purpose ID: port/application ID", "used
  for forwarding OK messages to the appropriate application". In QNodeOS
  (Delle Donne et al., Nature 2025) "qubits are only visible to the process
  that allocates them", and a qubit passes on by a transfer of ownership.
  QuISP allocates a pair to a rule set when it is stored, and SeQUeNCe marks
  a memory as occupied by a protocol. The port in the packet that travels
  with a qubit is our Purpose ID.
- An application is bound to its address when ns-3 initializes it
  (`Application::DoInitialize`): at the start of the simulation, or right
  after it is added to a node while the simulation runs. That is before it
  starts, so it holds a qubit that arrives before its start time. Its socket
  opens at the start, as in every ns-3 application, so a classical message
  that arrives earlier is lost; the protocol then does not finish, and the
  qubit stays in use.
- Rejected, after a first version: `QuantumApplication::Hold` called by a
  protocol when it starts, for qubits whose names it knows. A qubit was then
  free unless somebody had said otherwise. That left two holes: a qubit that
  arrived before the application had started could be taken by another
  protocol, and an application that learns the names of its qubits from a
  message could not hold them at all.
- Rejected before that: an attribute `StartAfter` that named the application
  to wait for. A script had to wire two applications together, and nothing
  kept it from naming an application on another node, which would have told
  a node that a far protocol had finished without any message.
- Rejected before that: installing the applications of a hop from the
  `Finished` trace source of the hop before it; every script had to write the
  dependency again.
- Mistakes are refused. An operation of an owner on a qubit that another
  protocol holds stops the simulation; for this the entity must know which
  protocol is acting, and `QuantumApplication` tells it around each step. A
  qubit that arrives for an application that its node does not have stops
  the simulation, and so do two applications of a node that receive for the
  same service. Operations of the simulator owner and `PartialTrace` are not
  checked, so a script can always read a result as the simulator owner.
- A protocol that stops before it has finished leaves its qubits held for
  good: the correction will never come, and the next protocol must not use
  the qubit. Nothing is needed for this, because only finishing frees.
- So a protocol must have an end on every node, or the qubits that it leaves
  stay in use. The sending side of a teleportation and a repeater finish
  when they have sent their outcomes. For Bob's side of the nested
  distillations, Alice's announcement of a round carries one more bit, "this
  is the last round".
- The sinks of the `Finished` trace source are code of the simulation
  script, so no protocol is acting while they run: a qubit that a script
  creates there belongs to nobody.
- A hold names the qubit and the protocol, not the node: a qubit is at one
  node at a time.
- Nobody holds a qubit that a script creates or distributes itself
  (`DistributeEprProtocol::DistributeEpr`), and the first application that
  waits for it takes it. `entanglement-swap-example` distributes the pairs
  of the chain this way; the qubit of the last node is not ready before it
  is corrected, so the script sends that one to the application there
  (`DistributeEprTo`).
- An exact variant that acts for its peer has no application on the peer node
  to send a qubit to. It holds the qubit there itself, right after it has
  sent it (`QuantumApplication::Hold`, in `TeleportationAdaptedApplication`).
- Removed: the stop of a teleportation source whose qubit was neither on the
  node nor held there. A qubit that is still on its way to another protocol
  of the node looks the same, so the check would stop a correct simulation.
  A wrong name now waits, and the examples report that the protocol did not
  finish.
- Not done, although the real stacks do it: a qubit of a protocol that failed
  is discarded and the other end is told (the EXPIRE message of the link
  layer and of QNP); that needs a cutoff time. A qubit that arrives before
  its application exists is kept until a program asks for it (QNodeOS); here
  the application must be installed by then. The Bell state of a pair is
  delivered as data instead of being corrected (QNP, QNodeOS); the protocols
  here correct.

### 43. The exact nested distillation has the timetable of the sampled one

`DistillationNestedAdaptedApplication` runs on both nodes, as
`TeleportationChainAdaptedApplication` runs on every node of a chain. Alice's
application does her steps at intervals of `StepInterval` and announces each
round with a message; Bob's does his half of a round when the message and his
two qubits have arrived, one round at a time, and replies.

- Before: one application on Alice's node distributed the pairs one after
  the other, each when the one before it had arrived, and did both halves of
  a round at once. With memory noise that is another experiment than the one
  the sampled applications run.
- Why: an exact variant is there to give what the sampled protocol gives on
  average, and with memory noise that depends on when each gate is applied.
- A test compares the two under memory noise: the same finishing time, and
  the exact fidelity in every sampled run in which all rounds succeed.
- Limit: the messages of the two protocols differ by a few bytes. On a link
  with a finite data rate Bob's steps are then some microseconds apart,
  unless both are given the same `PacketSize`.

## Open questions

- Classical messages are UDP datagrams and are not sent again. While the IP
  stack resolves the address of a neighbor it keeps only a few packets (three
  for ARP in ns-3), so a burst of messages at the start loses some, and the
  protocol never finishes; the examples then say so. `--stepInterval=0ms`
  with eight pairs does this.
- Bob's rounds of the nested distillation follow the order in which Alice's
  messages arrive. A network that reorders messages would need a round
  number in the message.
- A step that `ScheduleWhenOwned` runs for another owner, as the exact
  variants do, runs on the node of the application, not on the node that
  holds the qubit.

- The module is skipped when ExaTN is missing, although the stabilizer
  backend does not need it. Building without ExaTN, with the stabilizer
  backend only, would spare new users the hardest step of the installation.
- The nested distillation does not twirl, so its second level lowers the
  fidelity (0.9, then 0.926, then 0.872).
- A quantum channel never loses a qubit, and `PartialTrace` refuses a qubit
  that is on its way. Loss needs a decision on what the protocols do when a
  qubit does not arrive.
- `TensorNetworkBackend` contracts the network of all qubits at every query.
  The blocks and the label-based network of `CuTensorNetBackend` (decision
  32) would serve it as well; ExaTN would then only compute, and a built-in
  CPU contraction could make ExaTN optional.
- The CI has no GPU, so it neither compiles nor runs the part of
  `CuTensorNetBackend` that calls cuTensorNet. A runner on a machine with a
  GPU would close the gap. So would the previous point: with the network and
  its blocks in one place and the contraction behind a small interface, all
  but the call to the library would run in the CI.
- The exact variants keep a measurement outcome in a qubit, which stays in a
  noisy memory until it is used. They agree with the sampled protocols for
  dephasing memories and equal gate noise, which the defaults are;
  `QuantumPhyEntity::ApplyControlledOperation` says so. A memory model that
  flips or depolarizes would need the control qubit to be exempt from it.
- `EntanglementSwapAdaptedApplication` rotates all repeaters when the whole
  chain is ready. A repeater of the sampled protocol rotates when its own two
  qubits are there. With memory noise and links that are ready at different
  times the two give different results.
- Two receiving applications for the same service on one node ask for the
  same port, and the second one is refused before it starts.
- An application that is given the name of a qubit that never appears waits
  and does not finish. A node cannot know that a qubit will come; the real
  stacks use a timeout.
- A protocol that stops early keeps its qubits, and the receiving application
  must be installed before its qubit arrives (decision 44, "not done").
- The module has no version number and no release notes of its own; the
  changes since the version of the paper break its interface.
