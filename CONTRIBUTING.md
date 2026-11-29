# Contributing to qns-3

qns-3 is a module of ns-3, so the
[contributing guide of ns-3](https://www.nsnam.org/docs/contributing/html/index.html)
applies: its coding style, its advice on commits, and its policy on AI tools.
This file adds what is specific to this module: the checks to run, and the
rules that the tests and the documentation follow.

## Checks

Run these in the ns-3 directory, with the module in `contrib/quantum`, and
with `OMP_NUM_THREADS=1`. The CI runs the same commands on every push
(`.github/workflows/ci.yml`).

| Check | Command |
| --- | --- |
| Tests | `./test.py -s quantum` and `./test.py -s quantum-refusal` |
| Examples | `./test.py -e "<line of test/examples-to-run.py>"` for each line |
| Tests with other random seeds | `NS_GLOBAL_VALUE="RngRun=7" ./ns3 run "test-runner --suite=quantum"` |
| Coding style | `python3 utils/check-style-clang-format.py contrib/quantum/model contrib/quantum/helper contrib/quantum/test contrib/quantum/doc contrib/quantum/utils contrib/quantum/examples/*.cc` |
| clang-tidy | `contrib/quantum/utils/check-clang-tidy.sh` |
| Doxygen | `contrib/quantum/utils/check-doxygen.sh` |
| Memory errors and undefined behavior | configure with `--enable-sanitizers`, then the tests and the examples again |

Two checks are not in the CI and are run by hand:

- **The code that needs a GPU.** The machines of the CI have no GPU and no
  cuQuantum, so the CI neither compiles nor runs the code of
  `CuTensorNetBackend` that calls cuTensorNet, and it does not test ExaTN
  built for a GPU. After a change to `model/cu-tensor-net-backend.cc`, to the
  backend interface, or to the scenarios of the test suite, run the tests on a
  machine with a GPU, in a build with cuTensorNet (`doc/gpu.md`):
  `CUDA_VISIBLE_DEVICES=<idle card> ./test.py -s quantum`. The suite then has
  two more test cases.
- **Coverage.** `utils/coverage.py` reports which lines the tests run; its
  first lines say how to build for it. Look at it after adding a feature:
  a function that no test calls is listed there.

## Rules for a change

- **One change per commit, and every commit builds and passes the tests.**
  Keep a change that only renames or moves code apart from a change of
  behavior; ns-3 calls this "refactor or die" in its best practices.
- **A change of behavior comes with a test that fails without it.** For a bug,
  first write the test that shows the bug.
- **A test is a network scenario.** Nodes, channels, noise and timing, as in
  the existing test cases; not a random circuit.
- **A test holds for every random seed.** Do not assert an outcome that is
  random. If a protocol can fail, check each run for whichever outcome it had,
  and check how often it succeeds against the exact probability; see
  `DistillationTestCase::CountSuccesses`.
- **Expected values come from a formula in the test**, not from the output of
  an earlier run.
- **A test leaves no trace**: `Simulator::Destroy()` at the end of each
  scenario, and attribute defaults put back (`ScopedDefault` in the tests).
- **A user mistake stops the simulation with a message that says what to do**
  (`NS_ABORT_MSG`). `NS_ASSERT` is for conditions that only a bug of the
  module can violate; it is compiled out of optimized builds. A new stop gets
  a test: add the mistake to `examples/quantum-refusal-example.cc` and a
  `.reflog` file with the message to `test/`; the suite `quantum-refusal`
  runs the program and compares, as ns-3 does for its own fatal errors
  (`ExampleAsTestCase`). That suite is only built when the examples are, and
  it must run in the ns-3 directory with `NS_LOG` unset.
- **One mistake, one check.** Before adding a check, a default or a second
  way to reach something, look for the code that already handles the case.
  Do not handle a state that no caller can produce, and do not repair a
  mistake silently: refuse it.
- **A step of a protocol is one event, and it starts from what it depends
  on.** A step is a function of the application that does all the node does
  at that moment; do not split it into several events for the same time. A
  step that needs a qubit is scheduled with `ScheduleWhenOwned`, a step that
  needs a message starts in `HandleMessage`. A protocol holds the qubits
  that it creates, receives or takes until it reports its end with
  `NotifyFinished`, so that the next protocol waits for them: give every
  protocol an end, on both nodes. A fixed time
  starts a step only if the step depends on nothing outside the node. Write
  down, for each step, what it depends on; `doc/decisions.md` has the table.
- **Every class, function and member has a Doxygen comment**, and
  `check-doxygen.sh` reports nothing.
- **A change of the public interface is listed in `CHANGES.md`**, with the old
  and the new spelling, and a design decision in `doc/decisions.md`, with the
  reason and what was rejected.
- **A number in the documentation comes with the command that produced it.**

## AI tools

The AI tool policy of ns-3 (`doc/contributing/source/ai-policy.rst` in the
ns-3 sources) asks for a human in the loop: a person reads and reviews
generated code before asking others to review it, can answer questions about
it, and labels it. The commits of this repository that were written with an
assistant say so in a trailer of the commit message.
