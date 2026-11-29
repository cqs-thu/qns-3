# Changes

This file lists the changes that users of the quantum module need to know
about, most recent first.

## qns-3-dev: port to ns-3.49 and cleanup

The module now builds against ns-3.49 (C++23) and follows the ns-3 coding
style and object model. User scripts written for the previous version need to
be updated; this section says how.

### Changed behavior

These changes alter simulation results.

- **Qubits travel over quantum channels.** A `QuantumChannel` is now an ns-3
  `Channel` between two `QuantumNetDevice` objects, with a `Delay` and an
  `ErrorModel`. A qubit that is sent arrives after the delay, and on the way
  it belongs to nobody. Before, a channel was a pair of owner names, and a
  Bell pair "arrived" when a message on the classical network said so. A
  script must now link the nodes with `QuantumChannelHelper` before a Bell
  pair can be sent; see "Changes to the API". The timing of every protocol
  changes with this, and so do the results that depend on memory noise.
- **Memory noise is applied when a qubit is used or read.** `Measure` used to
  apply memory noise to every qubit of the network. Now a qubit gets the noise
  for the time it has waited when it is next used by a gate or a measurement,
  when it is sent, and when its state is read with `PeekDensityMatrix` or
  `CalculateFidelity`. The state is the same as before wherever the old code
  applied the noise at all; a measurement no longer costs time in proportion
  to the size of the network; and a result is now the state at the time it is
  read. A pair whose qubits waited after the last gate therefore shows a
  lower fidelity than before.
- **The noise of a memory must add up over time.** Because memory noise is
  applied when a qubit is used or read, the state must not depend on how often
  that happens: waiting for a time s and then for a time t must be the same as
  waiting for s + t. A model declares this with the new function
  `QuantumErrorModel::IsTimeAdditive()`. `TimeDephasingErrorModel` qualifies.
  `DepolarizingErrorModel`, `BitFlipErrorModel` and `GateDephasingErrorModel`
  ignore the waiting time; as `MemoryErrorModel` or `DefaultMemoryErrorModel`
  they made a qubit noisier each time it was looked at, and are now refused
  there with a message. They remain the models of channels and gates.
- **`QuantumPhyEntity::ApplyOperation` keeps the memory noise.** It used to
  mark the qubit as up to date without applying the noise of the time the
  qubit had waited, so that noise was lost.
- **Results are read before `Simulator::Destroy()`.** Reading a qubit applies
  the memory noise up to the current time, and after `Destroy()` there is no
  current time. Such a read used to return the state without the last wait,
  or crash for an owner other than the simulator; it now stops with a message.
- **Applications wait for their qubits.** A step that needs a qubit from
  another node runs when the node holds it, so a classical message may
  overtake the qubit it is about. `DistillationNestedAdaptedApplication` no
  longer has the attribute `EprInterval`: it distributes a pair and goes on
  when the pair has arrived.
- **Memory noise before controlled corrections.** `ApplyControlledOperation`
  now applies memory noise to its qubits before the gate, like `ApplyGate`
  does. Before, the time a target qubit had waited for the classical message
  was dropped, so `TeleportationChainAdaptedApplication` and `TeleportationAdaptedApplication` reported a higher
  fidelity than the sampled `TeleportationSourceApplication`/`TeleportationDestinationApplication` under memory noise.
  The exact and the sampled protocols now agree; a test checks this.
- **Exact distillation follows the timetable of the sampled protocol.**
  `DistillationNestedAdaptedApplication` now runs on both nodes. Alice's
  distributes the pairs and does her half of each round at intervals of
  `StepInterval`, as `DistillationNestedSourceApplication` does, and announces
  each round; Bob's does his half when the announcement and his qubits have
  arrived. Install Bob's with `DistillationNestedAdaptedHelper(qphyent,
  "Bob")`. Before, one application did both halves at once and sent no
  message, so with memory noise it computed another experiment than the
  sampled protocol runs. A test now checks that every successful sampled run
  ends with the exact fidelity, under memory noise. The example
  `distillation-nested-adapted-example --nPairs=8` gives fidelity 0.776007
  where it gave 0.873115; the success probability is the same. The old
  application sent its pairs 5 ms apart: with `--stepInterval=5ms` the
  example gives 0.870527.
- **Exact distillation no longer samples.** `DistillationNestedAdaptedApplication` used to
  measure its flag qubit with a random outcome and report the fidelity of
  whichever branch came up. The script now conditions on success with
  `QuantumPhyEntity::PostSelect`, which returns the exact success probability
  and leaves the state given success.
- **Density matrices are returned row by row.** `PeekDensityMatrix` (formerly
  `PeekDM`) returned the transpose of the density matrix, which differs from
  the matrix itself for states with complex amplitudes. It now uses the same
  layout as the inputs of `GenerateQubitsMixed` and `ApplyGate`.
- **Random numbers come from ns-3.** Measurement outcomes used the C function
  `rand()` without a seed. They now use an ns-3 random variable stream, so
  `RngSeedManager` and `--RngRun` apply; see `QuantumPhyEntity::AssignStreams`.
- **Exact distillation no longer depends on the random stream.** The time
  that `DistillationNestedAdaptApp` allotted to the distribution of one pair
  was fixed at 5 ms, which is less than the random delay of up to 10 ms that
  neighbor discovery (IPv6) or ARP (IPv4) adds to the first message. Whether
  the example ran or aborted therefore depended on the random stream.
- **Gate noise of controlled corrections uses the right gate.** The adapted
  teleportation applications looked up the noise of gates named `QNS_GATE_X`
  and `QNS_GATE_Z`, which do not exist, and therefore ignored the gate noise
  set for the Pauli X and Z gates.

### Bugs fixed

- A step that waits for qubits (`QuantumApplication::ScheduleWhenOwned`) was
  started as soon as its condition held for a moment. A node that creates a
  Bell pair and sends one half in the same event holds both qubits for that
  moment, so a waiting application could act on a qubit that was already
  leaving, and the simulation stopped with "does not own". This happened to
  `EntanglementSwapAdaptedApplication` when the pairs of the chain were
  distributed one after the other. The application now reacts in an event of
  its own node, after the running event has finished, and tests the condition
  right before the step runs.
- `teleportation-chain-example` started every hop at a fixed time. A node can
  only teleport the qubit onward once it holds it and has corrected it. With
  a `hopInterval` shorter than the time a hop takes, a node measured a qubit
  that was not corrected yet, and the example printed a wrong state without
  an error (fidelity 0.29 with `--hopInterval=1ms`). A qubit of a node is now
  in use by one protocol from the moment it enters the memory: the protocol
  that created it, the application that it was sent to, or the application
  whose waiting step took it. The destination of a hop holds its qubit from
  the arrival until it is corrected, and the source of the next hop, on the
  same node, measures when the node has the qubit and nobody else holds it.
  A script wires nothing. An application holds a qubit that is sent to it
  whether or not it has started. A classical message that arrives before an
  application has started is lost, as for every ns-3 application; its
  protocol then does not finish, and nobody uses its qubits.
- Every protocol reports its end on every node, with the trace source
  `Finished` and `IsFinished()`: its qubits are free from then on. For Bob's
  side of the nested distillations, Alice's announcement of a round carries
  one more bit, "this is the last round".
- A classical message that the socket refused to send, for example for want
  of a route, stopped nothing, and the protocol waited forever. The
  simulation now stops with a message.
- A qubit that was discarded while it crossed a channel still "arrived": the
  device fired its `Rx` trace and the Bell pair service reported the pair.
  `PartialTrace` now refuses a qubit that is crossing a channel.
- `PartialTrace` left the discarded qubit in the memory of its owner and in
  the records of the entity, so `QuantumMemory` listed qubits that no longer
  existed and the records grew with every qubit ever created.
- `QuantumPhyEntity::SetErrorModel(model, qubit)` applied the new model to the
  time before the call, and had no effect on a qubit that did not exist yet.
- `DistributeEprProtocol` took the receive callback of every quantum device
  of its node, so a simulation could not receive qubits of its own, and it
  read any packet that came with a qubit as one of its messages. It now
  listens to the `Rx` trace source and marks its packets with a packet tag.
- A quantum channel handed the receiver the packet object of the sender; it
  now hands over a copy, as the channels of ns-3 do.
- The noise of a channel used the `Delay` attribute as it was on arrival
  rather than the time the qubit was on its way.
- `QuantumPhyEntity` created a tensor network backend, and started ExaTN,
  before `QuantumNetStackHelper::SetBackend` replaced it; and setting the
  attribute `BackendType` on an existing entity did nothing. The backend is
  now created when it is first used.
- `TensorNetworkBackend` kept every tensor it had registered with ExaTN until
  the end of the simulation. `Compact()` now releases the tensors that the
  contracted network no longer uses.
- `CuTensorNetBackend` stops with a message when it runs out of labels for
  the legs of its tensors, after about a billion operations, instead of
  overflowing.
- A test of the nested distillation passed only with the default random seed:
  it expected the round to succeed. See "Tests and examples".
- Calls to ExaTN were wrapped in `assert()`, so an optimized or release build
  silently skipped them. Errors are now reported with `NS_ABORT_MSG`.
- `examples/CMakeLists.txt` listed seven examples whose sources do not exist,
  so configuring ns-3 with examples enabled failed.
- The ExaTN path could only be changed by editing `CMakeLists.txt`, and a
  missing ExaTN stopped the configuration of all of ns-3. See "Build".
- `QuantumNetworkSimulator` finalized ExaTN in its destructor and reused the
  tensor names `QNS_EXATN0`, `QNS_EXATN1`, ... in every instance, so a process
  could only ever run one simulation. ExaTN is now started once per process,
  and every engine uses its own names and frees its tensors.
- The copy constructor and the default constructor of
  `QuantumNetworkSimulator` left counters uninitialized.
- Results scheduled with `Simulator::Schedule(..., &QuantumPhyEntity::PeekDM,
  ..., m_output)` were written to a copy of the argument, so `GetOutput()`
  always returned an empty vector. The same held for `CalculateFidelity`.
- A measurement could divide by zero when `rand()` returned `RAND_MAX`.
- Applying the same custom gate name with a different matrix silently reused
  the first matrix. This now aborts.
- `QuantumOperation` on more than two qubits built a tensor of the wrong
  shape, and multi-qubit operations used an inconsistent leg order.
- The contraction orders "ascend" and "distill" kept their state in global
  variables, as did the counter of ancilla qubit names.
- `QuantumPhyEntity` and `QuantumNode` referred to each other and were never
  released.
- The owner `"God"` crashed unless a node with that name was created. It is
  now always available, as `QuantumPhyEntity::SIMULATOR_OWNER`, and needs no
  node.
- Applications read received packets into variable-length arrays and printed
  buffers that were not null-terminated.
- A TAL-SH macro broke ns-3 headers included after the ExaTN headers.
- `CLASSICAL_DELAY` was used both as 0.1 s and, in the examples, as
  `MilliSeconds(0.1)`. The latter converts 0.1 to an integer, so the examples
  ran with a CSMA delay of 0 ms instead of 0.1 ms.
- The log printer for complex numbers called the integer `abs`, so it printed
  every real or imaginary part smaller than 1 as 0. Logged density matrices
  lost their imaginary off-diagonal entries.

### Changes to the API

Setting up a network:

| Before | Now |
| --- | --- |
| `CreateObject<QuantumPhyEntity>(owners)` creates the nodes | Create nodes as usual, then `QuantumNetStackHelper::Install(nodes, owners)` returns the `QuantumPhyEntity` |
| `QuantumNode` is a `Node` | `QuantumNode` is aggregated to a `Node`: `node->GetObject<QuantumNode>()`, `quantumNode->GetNode()` |
| `qphyent->GetNode(owner)` | `qphyent->GetQuantumNode(owner)` |
| `qphyent->SetOwnerAddress(owner, address)` | Not needed: the address of the node is used. `QuantumNode::SetAddress` overrides it |
| `qphyent->SetOwnerRank(owner, rank)` | Removed; it had no effect |
| `QuantumNetStackHelper::Install(nodes)` installs a pair of EPR applications for every ordered pair of nodes | `Install(nodes, owners)` gives every node one `DistributeEprProtocol`; any node can then send a pair to any other |
| `QuantumNode::AllocPort()`, `GetNextPort()` | Removed. `QuantumNode::GetServicePort(name)` gives a service one fixed port |
| The helpers guessed the port of the peer (`GetNextPort()`) | The helper sets `Remote` and `Local`, socket addresses as in `SourceApplication` and `SinkApplication` of ns-3, when it installs the application. The nodes need their IP addresses before `Install()` |
| Bell pair applications on ports from the counter | `DistributeEprProtocol` sends the qubit through the quantum device of the node and uses no port |
| `CreateObject<QuantumChannel>(srcOwner, dstOwner)`, a pair of owner names | `QuantumChannelHelper::Install(a, b)` creates a `QuantumChannel`, which is an ns-3 `Channel`, and a `QuantumNetDevice` on each of the two nodes. `SetChannelAttribute` sets `Delay` and `ErrorModel` |

Noise:

| Before | Now |
| --- | --- |
| `node->SetTimeModel(double)`, `SetDephaseModel(gate, double)` | Take a `Time`, the coherence time: `node->SetMemoryDephasing(Seconds(20))`, `node->SetGateDephasing(gate, time)`. The node holds the models: attributes `MemoryErrorModel` and `GateErrorModel` of `QuantumNode` |
| `channel->SetDepolarModel(fidelity, qphyent)` | The channel holds its model, the attribute `ErrorModel`: `channel->SetErrorModel(model)`, or `QuantumChannelHelper::SetChannelAttribute("ErrorModel", ...)` before `Install` |
| (none) | `BitFlipErrorModel`, attribute `ErrorRate`: the binary symmetric channel |
| `TimeModel(rate)`, `DephaseModel(rate)`, `DepolarModel(fidelity)` | Attributes `CoherenceTime`, `GateDuration`, `Fidelity` |
| `QuantumErrorModel::ApplyErrorModel(qphyent, qubits, moment)` | `QuantumErrorModel::GetOperation(elapsed)` returns the noise; `QuantumPhyEntity` applies it |
| Three overloads of `QuantumPhyEntity::ApplyErrorModel` | Removed; memory, gate and channel noise are applied automatically |
| `default_time_model`, `default_dephase_model`, `default_depolar_model` | Attributes `DefaultMemoryErrorModel`, `DefaultGateErrorModel`, `DefaultChannelErrorModel` of `QuantumPhyEntity` |
| Macro `GATE_DURATION` | Attribute `GateDuration` of `GateDephasingErrorModel` |

Operations on qubits:

| Before | Now |
| --- | --- |
| `PeekDM(owner, qubits, dm)` | `PeekDensityMatrix(owner, qubits)` returns the matrix |
| `CalculateFidelity(epr, fidel)` | `CalculateFidelity(epr)` returns the fidelity |
| `Measure(owner, {qubit})` returns a `std::pair` | `Measure(owner, qubit)` returns a `QuantumMeasurement` |
| `GenerateEPR(channel, epr)` | Removed; use `DistributeEprProtocol::DistributeEpr`, or `GenerateQubitsPure(owner, QuantumState::BELL, qubits)` for a local pair |
| Functions return `bool`, always `true` | Functions return nothing and abort with a message on misuse |
| (none) | `PostSelect(owner, qubit, outcome)` |
| Free function `AllocAncillaQubit()` | `QuantumPhyEntity::AllocAncillaQubit()` |
| `QuantumOperation::getOprs()` and other `get...` | `GetKrausOperators()`, `GetName()`, `GetProbability()`, `GetSize()` |
| `QuantumMemory::ContainQubit`, `QuantumNode::OwnQubit` | `HasQubit` |

Constants and helper functions (`quantum-basis.h`):

| Before | Now |
| --- | --- |
| `q_ket_0`, `q_ket_1`, `q_bell` | `QuantumState::KET_0`, `QuantumState::KET_1`, `QuantumState::BELL` |
| `pauli_I`, `pauli_X`, `pauli_Y`, `pauli_Z`, `hadamard`, `cnot`, `cz`, `swap`, `toffoli`, `qor` (matrices) | `QuantumMatrix::IDENTITY`, `QuantumMatrix::PAULI_X`, ..., `QuantumMatrix::HADAMARD`, `QuantumMatrix::CNOT`, `QuantumMatrix::CZ`, `QuantumMatrix::SWAP`, `QuantumMatrix::TOFFOLI`, `QuantumMatrix::OR` |
| `QNS_GATE_PREFIX + "CNOT"` (gate names) | `QuantumGate::CNOT`, `QuantumGate::PAULI_X`, `QuantumGate::IDENTITY` and so on |
| `"God"` | `QuantumPhyEntity::SIMULATOR_OWNER` |
| `APP_TELEP`, `APP_ENT_SWAP`, ... | `QuantumService::TELEPORTATION`, `QuantumService::ENTANGLEMENT_SWAP`, ... |
| `GetEPRwithFidelity(f)` | `MakeWernerState(f)` |
| `GetPreHalf`, `GetSufHalf`, `Log2` | `GetFirstHalf`, `GetSecondHalf`, `CountQubits` |
| `std::vector<std::complex<double>>` | Alias `QuantumTensorData` |
| Macros `EPS`, `ETERNITY`, `DELIM`, `CLASSICAL_DELAY`, `TELEP_DELAY`, `DIST_EPR_DELAY`, `SETUP_DELAY`, colour codes | Removed. `QUANTUM_EPSILON`; the delays are attributes of the applications and of the quantum channels |
| `operator<<`, `operator*`, `operator+`, `operator==` on standard types | Removed |
| `P0I`, `P1X`, `P1Z`, `pauli_XZ`, `depol` | Removed; they were unused |

Applications and helpers:

| Before | Now |
| --- | --- |
| Every application derives from `Application` | Every application derives from `QuantumApplication`, which provides `SendMessage` and `HandleMessage` |
| Attributes `PeerAddress`, `PeerPort`, `Port`, `DataSize`, `Pnode` | Attributes `Remote`, `Local`, `PeerOwner`, `PacketSize`; the helpers set them |
| Attribute `QChannel` of the applications; helpers constructed from a channel | Attribute `PeerOwner`, the owner name of the other node; helpers take owner names: `TeleportationSourceHelper(qphyent, "Alice", "Bob")` |
| `DistributeEPRSrcProtocol` and `DistributeEPRDstProtocol`, two applications per ordered pair of nodes, and their helpers | `DistributeEprProtocol`, one object aggregated to each node; no helper is needed |
| `qphyent->GetConn2Apps(conn, APP_DIST_EPR).first->GetObject<DistributeEPRSrcProtocol>()->GenerateAndDistributeEPR(epr)` | `node->GetObject<DistributeEprProtocol>()->DistributeEpr(dstOwner, epr)`; inside an application, `GetEprProtocol()` |
| `QuantumPhyEntity::AddConn2Apps`, `GetConn2Apps` | Removed; protocols are found on the node with `GetObject` |
| The arrival of a qubit could not be observed | Trace sources `EprSent` and `EprReceived` of `DistributeEprProtocol` |
| `DistillApp` with attribute `Checker` | `DistillationSourceApplication` (Alice) and `DistillationDestinationApplication` (Bob), `DistillationSourceHelper`, `DistillationDestinationHelper` |
| `DistillNestedApp` with attribute `Checker` | `DistillationNestedSourceApplication`, `DistillationNestedDestinationApplication`, `DistillationNestedSourceHelper`, `DistillationNestedDestinationHelper` |
| `DistillNestedAdaptApp` with attribute `Checker`; `GetWin()` measures | One role, on Alice's node. When it has finished, `PostSelect(owner, flag, 1)` returns the success probability |
| Fixed delays of 0.1 s, 5 ms and 2.1 s in the applications | Attributes `LocalOperationDelay` and `StepInterval` for the steps a node does on its own. A step that needs a qubit from another node is scheduled with `ScheduleWhenOwned` and runs when the qubit has arrived |
| Fidelity 0.95 fixed in `EntSwapAdaptLocalApp` | Attribute `EprFidelity` |
| Results appear in the log only | Every application fires the trace source `Finished`; the script connects to it and reads what it wants from `QuantumPhyEntity`. Trace source `Measure` of `QuantumPhyEntity` |
| `GetOutput()` of the applications, always empty | Removed; see the line above |
| Helpers implement `Install` themselves | Helpers derive from `ApplicationHelper`; `Install()` without argument installs on the node the helper was constructed for |
| `helper.Install(qphyent->GetNode(owner))` | `helper.Install()` or `helper.Install(qphyent->GetQuantumNode(owner))` |
| `quantum-basis-helper.h` | Removed; it was empty |

Other:

- `QuantumNetworkSimulator` is now `TensorNetworkBackend`, one of two
  implementations of the new interface `QuantumBackend`. Scripts do not use a
  backend directly; they use `QuantumPhyEntity`.
- `QuantumChannel` has no constructor from owner names any more; see the
  first table.
- Public headers no longer include ExaTN headers.
- `QuantumPhyEntity::Contract(optimizer)` is now `Compact()`, which means the
  same for every backend: simplify the stored state without changing a
  result. On the tensor network backend it contracts with the order of the
  attribute `Optimizer`, "auto" by default; see Performance below. The order
  "distill" and `Checkpoint()` are removed: "auto" finds a cheaper order by
  itself, so an application no longer has to tell the engine where its
  subcircuits end.

Smaller changes of the interface:

| Before | Now |
| --- | --- |
| `QuantumNode::AddQubit`, `QuantumNode::RemoveQubit` | Removed: only `QuantumPhyEntity` moves qubits, so that a memory cannot list a qubit the node does not hold |
| `Ptr<QuantumMemory> QuantumNode::GetQuantumMemory()` | Returns `Ptr<const QuantumMemory>`: a simulation reads the memory |
| `QuantumMemory(names)`, `QuantumNode()` | Removed; `QuantumPhyEntity::AddNode` creates the node and its memory |
| A noise model implements `GetOperation` and `GetDescription` | It also implements `IsTimeAdditive` |
| `PartialTrace` of any qubit | The qubit must be in a memory, not on a quantum channel |
| `DistillationSourceApplication::IsDone()`, `DistillationDestinationApplication::IsDone()` | `QuantumApplication::IsFinished()`, for every application |
| A script started a protocol that uses the result of another one at a fixed time | A qubit of a node is in use by one protocol, which holds it until it finishes (`QuantumPhyEntity::HoldQubits`, `FreeAllQubits`, `IsFree`, `SetActor`; `QuantumApplication::Hold` for the rare case in which this does not happen by itself). `ScheduleWhenOwned` waits for a qubit that is there and free, and takes it. Acting as an owner on a qubit that another protocol holds stops the simulation |
| An application asked for a pair with `GetEprProtocol()->DistributeEpr(peer, epr)`, and the second qubit arrived for the node | `QuantumApplication::DistributeEpr(epr)` sends it to the peer application, which holds it from its arrival (`DistributeEprProtocol::DistributeEprTo(dstOwner, epr, to)`, `Bind`). The application must be installed on the node when the qubit arrives. `DistributeEprProtocol::DistributeEpr` stays for a script: nobody holds its qubits |
| A script acted as an owner on a qubit while a protocol worked on it | Wait for the `Finished` trace source of the protocol, or read as `QuantumPhyEntity::SIMULATOR_OWNER` |
| `DistillationNestedAdaptedHelper(qphyent, "Alice", "Bob")` installed the whole protocol | It installs Alice's application; `DistillationNestedAdaptedHelper(qphyent, "Bob")` installs Bob's. New attribute `StepInterval` |
| No notice when a qubit enters a memory | Trace source `Store` of `QuantumPhyEntity`: the owner and the name of a qubit that was created or has arrived. Trace source `Free`: a qubit that a protocol has stopped holding |
| `EntanglementSwapAdaptedHelper(qphyent)`, `EntanglementSwapAdaptedLocalHelper(qphyent)` | The constructors are `explicit` |

### ns-3 conventions

The module was audited against the documentation and the source of ns-3.49.
What ns-3 does differently and was changed:

| Before | Now | As in ns-3 |
| --- | --- | --- |
| Classical messages were text with `.` between the fields: `JoinMessage`, `SplitMessage` | `QuantumProtocolHeader`, a `Header` that carries bits and names. `SendMessage(header)`, `HandleMessage(header, from)` | `SeqTsHeader`; "every protocol header ... should derive from the abstract Header base class" |
| An application scheduled its steps with `Simulator::Schedule` and never cancelled them | `QuantumApplication::Schedule`; a step is one function of the application that does all the node does at that moment; stopping the application cancels the steps that have not run | `UdpEchoClient::CancelEvents` |
| `QuantumApplication` had the trace source `Finished` only | Also `Tx` and `Rx` | `SourceApplication`, `SinkApplication` |
| Every application had the attribute `QPhyEntity` | Removed; an application reaches the entity through its node | `Socket::CreateSocket(GetNode(), ...)` |
| No stream assignment in the helper | `QuantumNetStackHelper::AssignStreams(nodes, stream)` | `InternetStackHelper::AssignStreams` |
| Attributes `EPRGoal`, `EPRMeas`, `EPR` | `EprGoal`, `EprMeasured`, `Epr` | "Do not use all capital letters, even for acronyms" |
| A quantum channel was a pair of owner names; a qubit "arrived" with a classical message; the entity stored the noise of every node and channel | `QuantumChannel` is a `Channel` with `Delay` and `ErrorModel`; `QuantumNetDevice` is a `NetDevice` with `SendQubit` and the traces `Tx` and `Rx`; `QuantumChannelHelper`; the node and the channel hold their noise models | `PointToPointChannel`, `PointToPointHelper`; `NonCommunicatingNetDevice`; `ReceiveErrorModel` of a device |
| Applications held a channel | Applications name their peer (`PeerOwner`); the node finds the device | An ns-3 application names a remote address, not a channel |
| Constants with the prefix `QNS_`; the owner "God" | Constants in the class or struct they belong to: `QuantumGate::CNOT`, `QuantumPhyEntity::SIMULATOR_OWNER` | No project prefix inside the namespace `ns3` |
| Lists of qubit names given as `PointerValue(CreateObject<QuantumMemory>(names))` | `AttributeContainerValue<StringValue>(names)` for `SrcQubits`, `DstQubits`, `QubitsFormer`, `QubitsLatter` | `AttributeContainerValue` |
| The owner of a node and the name of a qubit could not be read as attributes | Read-only attributes `Owner`, `Name` | `Node`, attribute `SystemId` |
| `CheckValid`, `CheckOwned`, `GetWin` | `IsValid`, `IsOwner`, `IsSuccessful` | "prefix the name with is or has" |
| `std::getenv` | `EnvironmentVariable::Get` | `core/model/environment-variable.h` |
| `doc/quantum.rst` in an older outline | The outline of `utils/create-module.py`, with the `Traces` subsection | `doc/contributing/source/models.rst` |

Messages changed their size by a few bytes, so results that depend on the
timing of messages moved in the fifth or sixth digit.

Names. ns-3 asks for no abbreviations, one class per file named after the
class, and the suffix of the base class. The application classes, their
helpers and files, and the noise models were renamed accordingly:

| Before | Now |
| --- | --- |
| `TelepSrcApp`, `TelepDstApp` in `telep-app.h` | `TeleportationSourceApplication`, `TeleportationDestinationApplication`, each in a file of its own |
| `TelepAdaptApp`, `TelepLinAdaptApp` | `TeleportationAdaptedApplication`, `TeleportationChainAdaptedApplication` |
| `EntSwapSrcApp`, `EntSwapDstApp` | `EntanglementSwapSourceApplication`, `EntanglementSwapDestinationApplication` |
| `EntSwapAdaptApp`, `EntSwapAdaptLocalApp` | `EntanglementSwapAdaptedApplication`, `EntanglementSwapAdaptedLocalApplication` |
| `DistillSrcApp`, `DistillDstApp` | `DistillationSourceApplication`, `DistillationDestinationApplication` |
| `DistillNestedSrcApp`, `DistillNestedDstApp`, `DistillNestedAdaptApp` | `DistillationNestedSourceApplication`, `DistillationNestedDestinationApplication`, `DistillationNestedAdaptedApplication` |
| Helpers `TelepSrcHelper`, `EntSwapAdaptHelper`, `DistillNestedAdaptHelper` and so on | The same rule: `TeleportationSourceHelper`, `EntanglementSwapAdaptedHelper`, `DistillationNestedAdaptedHelper` |
| Files `telep-*.h`, `ent-swap-*.h`, `distill-*.h` | `teleportation-*.h`, `entanglement-swap-*.h`, `distillation-*.h` |
| `TimeModel`, `DephaseModel`, `DepolarModel` | `TimeDephasingErrorModel`, `GateDephasingErrorModel`, `DepolarizingErrorModel` |
| Attributes `DefaultTimeModel`, `DefaultDephaseModel`, `DefaultDepolarModel` | `DefaultMemoryErrorModel`, `DefaultGateErrorModel`, `DefaultChannelErrorModel` |
| `SetTimeModel`, `SetDephaseModel`, `SetDepolarModel` | `QuantumNode::SetMemoryDephasing`, `QuantumNode::SetGateDephasing`, `QuantumChannel::SetErrorModel` |
| Examples `telep-lin-example`, `telep-lin-adapt-example` | `teleportation-chain-example`, `teleportation-chain-adapted-example` |
| Examples `ent-swap-example`, `ent-swap-adapt-example`, `ent-swap-adapt-local-example` | `entanglement-swap-example`, `entanglement-swap-adapted-example`, `entanglement-swap-adapted-local-example` |
| Examples `distill-nested-example`, `distill-nested-adapt-example` | `distillation-nested-example`, `distillation-nested-adapted-example` |

The type names used on the command line change with the classes, for example
`--ns3::TeleportationAdaptedApplication::LocalOperationDelay=20ms`, and so do
the names of the log components.

### Backends

- **A backend interface.** `QuantumBackend` is an `ns3::Object` with the
  operations on the quantum state. `QuantumPhyEntity` creates the backend
  named by its new attribute `BackendType`;
  `QuantumNetStackHelper::SetBackend(type, attributes...)` chooses one for a
  network, with attributes. The public methods of the interface check and
  log; a backend implements the private `Do` methods.
- **A stabilizer backend**, `ns3::StabilizerBackend`, next to the tensor
  network backend. It takes Clifford gates, stabilizer states and Pauli noise.
  It keeps the state as independent blocks of entangled qubits, so its cost
  does not grow with the size of the network; it discards qubits exactly; and
  it applies Pauli noise exactly to a block with at most `MaxExactGenerators`
  generators, 12 by default, and samples it for a larger block. It has no
  external dependency. See `doc/quantum.rst`.
- **A second tensor network backend**, `ns3::CuTensorNetBackend`, which
  contracts with cuTensorNet of NVIDIA cuQuantum on a GPU. It takes the same
  states, gates and noise as `ns3::TensorNetworkBackend`, which still uses
  ExaTN; a simulation chooses with `BackendType`. It keeps the network in
  blocks of entangled qubits, contracts only the block that a query asks
  about, keeps a block of at most `MaxDenseQubits` qubits as one tensor, and
  gives cuTensorNet a contraction order that the module finds itself. It is
  compiled into every build and works when ns-3 is configured with
  `-DCUTENSORNET_ROOT=/path/to/cuquantum` and a GPU is visible; otherwise
  choosing it stops with a message. See `doc/gpu.md` for the steps and the
  measurements.
- Where both backends apply they give the same results. Times on one core:

  | Run | Tensor network | Stabilizer |
  | --- | --- | --- |
  | `entanglement-swap-example --nNodes=16` (sampled protocol) | 0.3 s | 0.05 s |
  | `entanglement-swap-example --nNodes=64` (sampled protocol) | 6.7 s | 0.2 s |
  | `entanglement-swap-adapted-local-example --nNodes=1024` | 2.1 s | 0.4 s |
  | Swapping along 128 pairs, backend driven directly | 35 s | 0.002 s |
  | Swapping along 1,000,000 pairs, backend driven directly | not feasible | 14 s |

- `QuantumMemory::HasQubit` no longer searches a list.

### Performance

- **The module now chooses the contraction order itself.** ExaTN's own search
  for an order ("greed") took far longer than the contraction: 242 s of a
  242 s run for the exact swapping chain of 64 nodes. The new order "auto"
  builds three orders (the order of creation and two greedy orders), counts
  the multiplications of each, and hands the cheapest to ExaTN. It is the
  default of `Contract()` and of every query (`Measure`, `PostSelect`,
  `PeekDensityMatrix`, `CalculateFidelity`), and all applications use it.
  Results are unchanged. Times on one core:

  | Run | Before | Now |
  | --- | --- | --- |
  | `entanglement-swap-adapted-example --nNodes=16` | 3.7 s | 0.09 s |
  | `entanglement-swap-adapted-example --nNodes=64` | 242 s | 0.2 s |
  | `entanglement-swap-example --nNodes=16` (sampled) | more than 580 s | 0.3 s |
  | `teleportation-chain-example --nNodes=16` (sampled) | more than 60 s | 0.5 s |
  | `distillation-nested-example --nPairs=16` (sampled) | more than 60 s | 0.4 s |
  | `distillation-nested-adapted-example --nPairs=512` | 2.4 s | 2.4 s |
  | `entanglement-swap-adapted-local-example --nNodes=1024` | 2.2 s | 2.3 s |

- **A measurement no longer touches every qubit.** `Measure` applied memory
  noise to every qubit of the network; it now applies it to the measured
  qubit only (see "Changed behavior"). The sampled swapping chain of 64 nodes
  on the tensor network backend takes 6.7 s instead of 89 s, with the same
  result. The "Now" column above includes this.

- ExaTN runs every contraction on all cores unless `OMP_NUM_THREADS` is set.
  For the tiny tensors of a network simulation this is far slower than one
  thread: on a 128-core machine the test suite takes 65 s by default and 0.4 s
  with `OMP_NUM_THREADS=1`. The thread count can only be set from the
  environment, so the module prints a one-line hint when the variable is not
  set on a machine with more than four cores.

### ExaTN and GPU

- **Two patches for ExaTN**, in `patches/`. One fixes a crash when a program
  that uses a GPU build of ExaTN exits. The other adds the environment
  variables `TALSH_GFLOP_THRESH_GPU` and `TALSH_GPU_BUFFER_MB`; without them
  ExaTN sends only contractions above 4 billion multiplications to the GPU,
  which no network simulation reaches, and reserves 90 % of the memory of
  every GPU.
- **The module runs on a GPU**, unchanged, with ExaTN built for CUDA; see
  `doc/gpu.md`. On an RTX 4090 the test suite and the examples give the same
  results as on the CPU. They are slower, by a factor of 2 to 6 for the large
  examples, because the tensors are small.
- The module prints a reminder when it runs on a GPU build of ExaTN and
  `CUDA_VISIBLE_DEVICES` is not set, because ExaTN then reserves memory on
  every GPU of the machine.

### Build

- The compiler flags that the ExaTN package file adds are applied to
  `model/tensor-network-backend.cc` only. Applied to the whole module, they
  disabled the precompiled headers of ns-3.
- ExaTN is found through the CMake variable or environment variable
  `ExaTN_DIR`, default `$HOME/.exatn`. If ExaTN is not found, the module is
  skipped with a message and the rest of ns-3 builds.
- cuTensorNet is optional and found through `CUTENSORNET_ROOT`, with
  `CUTENSOR_ROOT` and `CUDAToolkit_ROOT` if cuTENSOR and CUDA are elsewhere.
- The module depends on the `internet` module only; the examples also use
  `csma`.

### Tests and examples

- The test suite `quantum` replaces the empty template: `./test.py -s quantum`.
- The examples take command-line arguments instead of `#define N`, print their
  results, and are listed in `test/examples-to-run.py`.
- `examples/netsquid-examples` no longer contains `repeater_chain.py` and
  `entanglenodes.py`. They are modified files of the NetSquid package, which
  has its own licence; `examples/netsquid-examples/README.md` says how to get
  them.
- A GitHub Actions workflow builds ExaTN and ns-3 with the module and runs the
  test suite, the examples and the ns-3 style check on every push. It also
  runs the tests with ten other random seeds, runs clang-tidy and Doxygen, and
  builds a second time with the sanitizers of GCC (address, leak, undefined
  behavior) to run the tests and the examples under them.
- The checks are scripts of the module, so that a developer runs what the CI
  runs: `utils/check-clang-tidy.sh`, `utils/check-doxygen.sh`, and
  `utils/coverage.py` for the line coverage of the tests. `CONTRIBUTING.md`
  lists them, with the rules for tests and changes.
- The tests hold for every random seed. The sampled distillation is run many
  times: each run is checked for the verdict it had, and the number of
  successes is compared with the exact probability.
- New tests: one round of distillation with `DistillationSourceApplication`
  and `DistillationDestinationApplication`, which no test or example ran; what
  the memories of the nodes list; a qubit and a packet that a simulation
  sends itself; steps that wait for qubits, on which node they run and in
  which order; a chain of teleportations in which each hop starts when the
  hop before it has finished; an application on a node without a classical
  network; reading a qubit without changing it; `SetErrorModel`; sampled and
  exact nested distillation under memory noise; a chain whose first
  destination starts after its qubit has arrived; a qubit that an
  application holds before it knows its name; two applications that wait for
  the same qubit.
- Eight mistakes of a script and the messages they stop with are tested by
  running `quantum-refusal-example`, as ns-3 tests its own fatal errors. They
  are a suite of their own, `quantum-refusal`, which is built when the
  examples are.
- `CITATION.cff` says how to cite the module.
