#! /usr/bin/env python3

# A list of C++ examples to run in order to ensure that they remain
# buildable and runnable over time.  Each tuple in the list contains
#
#     (example_name, do_run, do_valgrind_run).
#
# See test.py for more information.
cpp_examples = [
    ("teleportation-chain-example", "True", "False"),
    # A hop that starts before the previous one has finished waits for its qubit.
    ("teleportation-chain-example --hopInterval=1ms", "True", "False"),
    ("teleportation-chain-adapted-example --nNodes=4", "True", "False"),
    ("entanglement-swap-example", "True", "False"),
    ("entanglement-swap-adapted-example --nNodes=4", "True", "False"),
    ("entanglement-swap-adapted-local-example --nNodes=16", "True", "False"),
    ("distillation-nested-example", "True", "False"),
    ("distillation-nested-adapted-example --nPairs=4", "True", "False"),
    # The same examples on the stabilizer backend, at sizes that the tensor
    # network backend does not reach.
    (
        "entanglement-swap-example --nNodes=32 --ns3::QuantumPhyEntity::BackendType=ns3::StabilizerBackend",
        "True",
        "False",
    ),
    (
        "entanglement-swap-adapted-local-example --nNodes=1024 --ns3::QuantumPhyEntity::BackendType=ns3::StabilizerBackend",
        "True",
        "False",
    ),
    (
        "distillation-nested-example --nPairs=8 --ns3::QuantumPhyEntity::BackendType=ns3::StabilizerBackend",
        "True",
        "False",
    ),
]

# A list of Python examples to run in order to ensure that they remain
# runnable over time.  Each tuple in the list contains
#
#     (example_name, do_run).
#
# See test.py for more information.
python_examples = []
